#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <winsock2.h>
#include <ws2tcpip.h>


#pragma comment(lib, "ws2_32.lib")

const uint8_t CMD_HELLO = 0x01;
const uint8_t CMD_SEND_DATA = 0x02;
const uint8_t CMD_START = 0x03;
const uint8_t CMD_GET_STATUS = 0x04;

const uint8_t RES_WELCOME = 0x81;
const uint8_t RES_DATA_RECEIVED = 0x82;
const uint8_t RES_STARTED = 0x83;
const uint8_t RES_IN_PROGRESS = 0x84;
const uint8_t RES_RESULT = 0x85;
const uint8_t RES_ERROR = 0xFF;

#pragma pack(push, 1)
struct PacketHeader {
    uint8_t tag;
    uint32_t length;
};
#pragma pack(pop)

bool recvAll(SOCKET sock, char* buffer, int size) {
    int totalReceived = 0;
    while (totalReceived < size) {
        int received = recv(sock, buffer + totalReceived, size - totalReceived, 0);
        if (received <= 0) {

            return false;
        }
        totalReceived += received;
    }
    return true;
}

void solveParallel(std::vector<long long>& matrix, int N, int numThreads) {
    std::vector<std::thread> workers;
    int colsPerThread = N / numThreads;
    int remainingCols = N % numThreads;

    int startCol = 0;
    for (int i = 0; i < numThreads; i++) {
        int endCol = startCol + colsPerThread + (i < remainingCols ? 1 : 0);

        workers.push_back(std::thread([&matrix, N, startCol, endCol]() {
            for (int j = startCol; j < endCol; ++j) {
                long long sum = 0;
                for (int i = 0; i < N; ++i) {
                    sum += matrix[i * N + j];
                }
                matrix[j * N + j] = sum;
            }
            }));

        startCol = endCol;
    }

    for (auto& t : workers) t.join();
}

void clientHandler(SOCKET clientSocket) {
    int clientId = (int)clientSocket;
    std::cout << "[SERVER] client " << clientId << " connected" << std::endl;

    uint32_t N = 0, numThreads = 0;
    std::vector<long long> matrix;
    std::atomic<bool> isProcessing(false);
    std::atomic<bool> isReady(false);

    while (true) {
        PacketHeader header;
        if (!recvAll(clientSocket, (char*)&header, sizeof(header))) {
            std::cout << "[SERVER] client " << clientId << " disconnected" << std::endl;
            break;
        }

        uint32_t payloadSize = ntohl(header.length);

        if (header.tag == CMD_HELLO) {
            std::cout << "[CLIENT " << clientId << "] HELLO" << std::endl;
            header.tag = RES_WELCOME;
            header.length = 0;
            send(clientSocket, (char*)&header, sizeof(header), 0);
        }
        else if (header.tag == CMD_SEND_DATA) {
            std::cout << "[CLIENT " << clientId << "] SEND_DATA" << std::endl;

            if (isProcessing) {
                header.tag = RES_ERROR;
                header.length = 0;
                send(clientSocket, (char*)&header, sizeof(header), 0);
                continue;
            }

            std::vector<char> payload(payloadSize);
            if (!recvAll(clientSocket, payload.data(), payloadSize)) break;

            size_t offset = 0;
            memcpy(&N, payload.data() + offset, sizeof(uint32_t));
            N = ntohl(N);
            offset += sizeof(uint32_t);

            memcpy(&numThreads, payload.data() + offset, sizeof(uint32_t));
            numThreads = ntohl(numThreads);
            offset += sizeof(uint32_t);

            int matrixElems = N * N;
            matrix.assign(matrixElems, 0);
            for (int i = 0; i < matrixElems; i++) {
                long long val;
                memcpy(&val, payload.data() + offset, sizeof(long long));
                matrix[i] = ntohll(val);
                offset += sizeof(long long);
            }

            std::cout << "[SERVER] Received matrix " << N << "x" << N << " and config" << std::endl;

            //ДЛЯ ПЕРЕГЛЯДУ ВМІСТУ МАТРИЦІ
            /*if (matrixElems > 0) {
                std::cout << "[SERVER] Received matrix content:" << std::endl;
                for (int i = 0; i < N; ++i) {
                    for (int j = 0; j < N; ++j) {
                        std::cout << matrix[i * N + j] << "\t";
                    }
                    std::cout << std::endl;
                }
            }*/

            isReady = false;
            header.tag = RES_DATA_RECEIVED;
            header.length = 0;
            send(clientSocket, (char*)&header, sizeof(header), 0);
        }

        else if (header.tag == CMD_START) {
            std::cout << "[CLIENT " << clientId << "] START" << std::endl;

            if (matrix.empty()) {
                std::cout << "[SERVER] Error: No data to process for client " << clientId << std::endl;
                header.tag = RES_ERROR;
            }
            else if (isProcessing) {
                std::cout << "[SERVER] Already processing for client " << clientId << std::endl;
                header.tag = RES_STARTED;
            }
            else {
                isProcessing = true;
                isReady = false;

                std::thread([&isProcessing, &isReady, &matrix, N, numThreads, clientId]() {
                    std::cout << "[THREAD] Task Processing Thread started for client " << clientId << std::endl;

                    std::this_thread::sleep_for(std::chrono::seconds(5)); /////TEST SLEEP
                    auto start_time = std::chrono::high_resolution_clock::now();
                    solveParallel(matrix, N, numThreads);
                    auto end_time = std::chrono::high_resolution_clock::now();
                    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);

                    isProcessing = false;
                    isReady = true;
                    std::cout << "[THREAD] Task completed for client " << clientId <<". Execution time : " << duration.count() << " ms" << std::endl;
                    }).detach();

                header.tag = RES_STARTED; 
            }

            header.length = 0;
            send(clientSocket, (char*)&header, sizeof(header), 0);
        }
        else if (header.tag == CMD_GET_STATUS) {
            std::cout << "[CLIENT " << clientId << "] GET_STATUS" << std::endl;

            if (isReady) {
                std::cout << "[SERVER] Sending result to client " << clientId << std::endl;

                uint32_t matrixElems = N * N;
                uint32_t payloadSize = matrixElems * sizeof(long long);
                std::vector<long long> netMatrix(matrixElems);
                for (uint32_t i = 0; i < matrixElems; ++i) {
                    netMatrix[i] = htonll(matrix[i]);
                }

                header.tag = RES_RESULT;
                header.length = htonl(payloadSize);
                send(clientSocket, (char*)&header, sizeof(header), 0);
                send(clientSocket, (char*)netMatrix.data(), payloadSize, 0);
                isReady = false;
            }
            else if (isProcessing) {
                header.tag = RES_IN_PROGRESS;
                header.length = 0;
                send(clientSocket, (char*)&header, sizeof(header), 0);
            }
            else {
                header.tag = RES_ERROR;
                header.length = 0;
                send(clientSocket, (char*)&header, sizeof(header), 0);
            }
        }
    }
    closesocket(clientSocket);
}

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed!" << std::endl;
        return 1;
    }

    SOCKET listenSocket = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(8080);

    bind(listenSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr));
    listen(listenSocket, SOMAXCONN);

    std::cout << "Listening port 8080..." << std::endl;

    while (true) {
        SOCKET clientSocket = accept(listenSocket, NULL, NULL);
        if (clientSocket != INVALID_SOCKET) {
            std::thread(clientHandler, clientSocket).detach();
        }
    }

    closesocket(listenSocket);
    WSACleanup();
    return 0;
}