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


uint32_t N = 10000;
uint32_t NUM_THREADS = 4;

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

void sendMatrixData(SOCKET connSocket, uint32_t N, uint32_t numThreads, const std::vector<long long>& matrix) {
    uint32_t matrixByteSize = N * N * sizeof(long long);
    uint32_t totalPayloadSize = sizeof(uint32_t) * 2 + matrixByteSize;

    std::vector<char> buffer(totalPayloadSize);
    size_t offset = 0;

    uint32_t netN = htonl(N);
    uint32_t netThreads = htonl(numThreads);
    memcpy(buffer.data() + offset, &netN, sizeof(uint32_t)); offset += sizeof(uint32_t);
    memcpy(buffer.data() + offset, &netThreads, sizeof(uint32_t)); offset += sizeof(uint32_t);

    for (long long val : matrix) {
        long long netVal = htonll(val);
        memcpy(buffer.data() + offset, &netVal, sizeof(long long));
        offset += sizeof(long long);
    }

    PacketHeader header;
    header.tag = CMD_SEND_DATA;
    header.length = htonl(totalPayloadSize);
    send(connSocket, (char*)&header, sizeof(header), 0);
    send(connSocket, buffer.data(), (int)buffer.size(), 0);
    std::cout << "[CLIENT] Sent " << totalPayloadSize << " bytes of data and config." << std::endl;
}

std::vector<long long> generateRandomMatrix(uint32_t n) {
    std::vector<long long> matrix(n * n);
    for (uint32_t i = 0; i < n * n; ++i) {
        matrix[i] = (rand() % 201) - 100;
    }
    return matrix;
}

int main() {
    srand(time(NULL));
    WSADATA wsa;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed!" << std::endl;
        return 1;
    }

    SOCKET connSocket = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(8080);
    inet_pton(AF_INET, "127.0.0.1", &serverAddr.sin_addr);

    if (connect(connSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "Connection error!" << std::endl;
        return 1;
    }

    std::cout << "Connected to the server!" << std::endl;

    PacketHeader header;
    header.tag = CMD_HELLO;
    header.length = 0;
    send(connSocket, (char*)&header, sizeof(header), 0);

    int bytesReceived = recv(connSocket, (char*)&header, sizeof(header), 0);
    if (bytesReceived > 0 && header.tag == RES_WELCOME) {
        std::cout << "[SERVER] RES_WELCOME. Handshake was successful" << std::endl;
    }

    std::vector<long long> testMatrix = generateRandomMatrix(N);

    std::cout << "[CLIENT] Sending matrix..." << std::endl;
    auto send_start = std::chrono::high_resolution_clock::now();
    sendMatrixData(connSocket, N, NUM_THREADS, testMatrix);

    if (recvAll(connSocket, (char*)&header, sizeof(header))) {
        if (header.tag == RES_DATA_RECEIVED) {
            auto send_end = std::chrono::high_resolution_clock::now();
            auto send_duration = std::chrono::duration_cast<std::chrono::milliseconds>(send_end - send_start);
            std::cout << "[SERVER] RES_DATA_RECEIVED. Transfer to server took: " << send_duration.count() << " ms" << std::endl;
        }
    }

    header.tag = CMD_START;
    header.length = 0;
    send(connSocket, (char*)&header, sizeof(header), 0);

    if (recvAll(connSocket, (char*)&header, sizeof(header))) {
        if (header.tag == RES_STARTED) {
            std::cout << "[SERVER] RES_STARTED. Processing has been started." << std::endl;
        }
    }

    std::cin.ignore((std::numeric_limits<std::streamsize>::max)(), '\n');
    while (true) {
        std::cout << "\nPress ENTER to check status..." << std::endl;
        std::cin.get();

        header.tag = CMD_GET_STATUS;
        header.length = 0;
        send(connSocket, (char*)&header, sizeof(header), 0);

        if (!recvAll(connSocket, (char*)&header, sizeof(header))) {
            std::cerr << "Connection lost while waiting for status." << std::endl;
            break;
        }

        if (header.tag == RES_IN_PROGRESS) {
            std::cout << "[SERVER] RES_IN_PROGRESS. Still working..." << std::endl;
        }
        else if (header.tag == RES_RESULT) {
            auto recv_start = std::chrono::high_resolution_clock::now();
            //std::cout << "[SERVER] RES_RESULT. Data was received successfully!" << std::endl;

            uint32_t payloadSize = ntohl(header.length);
            std::vector<long long> resultMatrix(N * N);

            if (recvAll(connSocket, (char*)resultMatrix.data(), payloadSize)) {
                auto recv_end = std::chrono::high_resolution_clock::now();
                auto recv_duration = std::chrono::duration_cast<std::chrono::milliseconds>(recv_end - recv_start);
                std::cout << "[SERVER] RES_RESULT. Transfer from server took: " << recv_duration.count() << " ms" << std::endl;
                if (N <= 10) {
                    for (uint32_t i = 0; i < N; ++i) {
                        for (uint32_t j = 0; j < N; ++j) {
                            long long val = ntohll(resultMatrix[i * N + j]);
                            std::cout << val << "\t";
                        }
                        std::cout << std::endl;
                    }
                }
            }
            break;
        }
        else if (header.tag == RES_ERROR) {
            std::cerr << "[SERVER] RES_ERROR. Something went wrong." << std::endl;
            break;
        }
    }


    closesocket(connSocket);
    WSACleanup();

    system("pause"); 
    return 0;
}