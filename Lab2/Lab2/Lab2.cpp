#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <mutex>
#include <atomic>

const int N = 2000000000;
int num_threads = 256;
std::mutex mtx;

void printArray(const std::vector<int>& data, int size) {
    for (int i = 0; i < size; i++) {
        std::cout << data[i] << " ";
    }
    std::cout << "\n";
}

void solveSequential(const std::vector<int>& data, long long& sum, int& min_val) {
    sum = 0;
    min_val = RAND_MAX;

    for (int i = 0; i < N; i++) {
        if (data[i] % 11 == 0) {
            sum += data[i];
            if (data[i] < min_val) {
                min_val = data[i];
            }
        }
    }
}

void mutexWorker(const std::vector<int>& data, int start, int end, long long& total_sum, int& min_value) {
    for (int i = start; i < end; i++) {
        if (data[i] % 11 == 0) {
            mtx.lock();
            total_sum += data[i];
            if (data[i] < min_value) {
                min_value = data[i];
            }
            mtx.unlock();
        }
    }
}

void solveMutex(const std::vector<int>& data, long long& sum, int& min_val) {
    sum = 0;
    min_val = RAND_MAX;
    std::vector<std::thread> threads;

    int chunk_size = N / num_threads;

    for (int i = 0; i < num_threads; ++i) {
        int start = i * chunk_size;
        int end = (i == num_threads - 1) ? N : (i + 1) * chunk_size;

        threads.emplace_back(mutexWorker, std::ref(data), start, end, std::ref(sum), std::ref(min_val));
    }

    for (int i = 0; i < num_threads; i++) {
        threads[i].join();
    }
}

void atomicWorker(const std::vector<int>& data, int start, int end, std::atomic<long long>& atomic_sum, std::atomic<int>& atomic_min) {
    for (int i = start; i < end; ++i) {
        if (data[i] % 11 == 0) {

            long long expected_sum = atomic_sum.load();
            long long desired_sum;
            do {
                desired_sum = expected_sum + data[i];
            } while (!atomic_sum.compare_exchange_weak(expected_sum, desired_sum));

            int current_min = atomic_min.load();
            do {
                if (data[i] >= current_min) break;
            } while (!atomic_min.compare_exchange_weak(current_min, data[i]));
        }
    }
}

void solveAtomic(const std::vector<int>& data, std::atomic<long long>& sum, std::atomic<int>& min_val) {
    sum = 0;
    min_val = RAND_MAX;
    std::vector<std::thread> threads;
    int chunk_size = N / num_threads;

    for (int i = 0; i < num_threads; ++i) {
        int start = i * chunk_size;
        int end = (i == num_threads - 1) ? N : (i + 1) * chunk_size;

        threads.emplace_back(atomicWorker, std::ref(data), start, end, std::ref(sum), std::ref(min_val));
    }

    for (int i = 0; i < num_threads; i++) {
        threads[i].join();
    }
}


int main() {
    std::vector<int> data(N);
    srand(time(NULL));
    long long total_sum = 0;
    int min_value = RAND_MAX;
    std::atomic<long long> atomic_sum(0);
    std::atomic<int> atomic_min(RAND_MAX);

    std::cout << "Generating " << N << " elements\n";
    for (int i = 0; i < N; ++i) {
        data[i] = rand() % 200 + 1;
    }


    /*std::cout << "Running Sequential\n";

    auto start0 = std::chrono::high_resolution_clock::now();
    solveSequential(data, total_sum, min_value);
    auto end0 = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> elapsed0 = end0 - start0;

    std::cout << "--- Sequential Results ---\n";
    std::cout << "Sum: " << total_sum << std::endl;
    std::cout << "Min: " << min_value << std::endl;
    std::cout << "Time: " << elapsed0.count() << " ms\n";*/


    std::cout << "\nRunning Mutex\n";
    auto start1 = std::chrono::high_resolution_clock::now();
    solveMutex(data, total_sum, min_value);
    auto end1 = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> elapsed1 = end1 - start1;

    std::cout << "--- Mutex Results" << "(" << num_threads << " threads, " << N << " elements) ---\n";
    std::cout << "Sum: " << total_sum << std::endl;
    std::cout << "Min: " << min_value << std::endl;
    std::cout << "Time: " << elapsed1.count() << " ms\n";


    std::cout << "\nRunning Atomic\n";
    auto start2 = std::chrono::high_resolution_clock::now();
    solveAtomic(data, atomic_sum, atomic_min);
    auto end2 = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> elapsed2 = end2 - start2;

    std::cout << "--- Atomic Results" << "(" << num_threads << " threads, " << N << " elements) ---\n";
    std::cout << "Sum: " << atomic_sum << std::endl;
    std::cout << "Min: " << atomic_min << std::endl;
    std::cout << "Time: " << elapsed2.count() << " ms\n";

    return 0;
}