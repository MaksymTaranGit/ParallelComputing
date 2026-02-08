#include <iostream>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <vector>

const int threads_num = 256;
const int N = 30000;

void fillMatrix(std::vector<std::vector<long long>>& matrix) {
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            matrix[i][j] = rand() % 201;
        }
    }
}

void printMatrix(std::vector<std::vector<long long>>& matrix) {
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            std::cout << matrix[i][j] << " ";
        }
        std::cout << "\n";
    }
}

void solveSequential(std::vector<std::vector<long long>>& matrix) {
    long long sum = 0;
    for (int j = 0; j < N; j++) {
        sum = 0;
        for (int i = 0; i < N; i++) {
            sum += matrix[i][j];
        }
        matrix[j][j] = sum;
    }
}

void solveParallel(std::vector<std::vector<long long>>& matrix, int startCol, int endCol) {
    long long sum = 0;
    for (int j = startCol; j < endCol; j++) {
        sum = 0;
        for (int i = 0; i < N; i++) {
            sum += matrix[i][j];
        }
        matrix[j][j] = sum;
    }
}

int main()
{
    srand(time(NULL));
    std::vector<std::vector<long long>> matrix1(N, std::vector<long long>(N));


    //=================SEQUENTIAL ALGORITHM======================
    //solveSequential(matrix1); //Warm-up
    //fillMatrix(matrix1);
    ///*std::cout << "First Matrix after generating: \n";
    //printMatrix(matrix1);*/

    //auto startSeq = std::chrono::high_resolution_clock::now();
    //solveSequential(matrix1);
    //auto endSeq = std::chrono::high_resolution_clock::now();
    //std::chrono::duration<double, std::milli> durationSeq = endSeq - startSeq;

    ///*std::cout << "\nFirst Matrix after calculations: \n";
    //printMatrix(matrix1);*/

    //std::cout << "\nTime: " << durationSeq.count() << " ms" << std::endl;
    //long long checkSum = 0;
    //for (int i = 0; i < N; i++) { //to avoid compiler optimizations
    //    checkSum += matrix1[i][i];
    //}
    //std::cout << "Control Sum: " << checkSum;
    //=============================================================

    //===================PARALLEL ALGORITHM========================
    std::thread threads[threads_num];

    fillMatrix(matrix1);

    /*std::cout << "Matrix after generating: \n";
    printMatrix(matrix1);*/

    for (int i = 0; i < threads_num; i++) { //Warm-up
        int startCol = i * (N / threads_num);
        int endCol = (i == threads_num - 1) ? N : (i + 1) * (N / threads_num);
        threads[i] = std::thread(solveParallel, std::ref(matrix1), startCol, endCol);
    }
    for (int i = 0; i < threads_num; i++) threads[i].join();
    fillMatrix(matrix1);
    
    auto t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < threads_num; i++) {
        int startCol = i * (N / threads_num);
        int endCol = (i == threads_num - 1) ? N : (i + 1) * (N / threads_num);
        threads[i] = std::thread(solveParallel, std::ref(matrix1), startCol, endCol);
    }
    auto t1 = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < threads_num; i++) threads[i].join();
    auto t2 = std::chrono::high_resolution_clock::now();

    std::chrono::duration<double, std::milli> creationTime = t1 - t0;
    std::chrono::duration<double, std::milli> calculationTime = t2 - t1;
    std::chrono::duration<double, std::milli> totalParallelTime = t2 - t0;

    std::cout << "Parallel Algorithm Results (" << threads_num << " threads, " << N << " dimensions)\n";
    std::cout << "Creation Time: " << creationTime.count() << " ms\n";
    std::cout << "Calculation Time: " << calculationTime.count() << " ms\n";
    std::cout << "Total Time: " << totalParallelTime.count() << " ms\n";

    long long checkSumPar = 0;
    for (int i = 0; i < N; i++) checkSumPar += matrix1[i][i];
    std::cout << "\nControl Sum (Par): " << checkSumPar << std::endl;

    /*std::cout << "\nMatrix after calculations: \n";
    printMatrix(matrix1);*/


    return 0;
}

