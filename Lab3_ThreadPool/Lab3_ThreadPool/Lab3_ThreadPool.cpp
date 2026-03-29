#include <iostream>
#include <functional>
#include <thread>
#include <chrono>
#include <vector>
#include <list>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <random>
#include <iomanip>
#include <algorithm>


struct Task {
    using Clock = std::chrono::steady_clock;
    using TimePoint = std::chrono::time_point<Clock>;

    unsigned int id;
    std::function<void()> work;
    std::chrono::milliseconds duration;
    TimePoint created_at;

    Task(unsigned int id, std::function<void()> work, int delay_sec)
        : id(id),
        work(std::move(work)),
        duration(std::chrono::seconds(delay_sec)),
        created_at(Clock::now()) {
    }
};

template <typename T>
class SafeQueue {
private:
    std::list<T> m_container;
    mutable std::mutex m_mutex;
    bool m_is_priority;

public:
    SafeQueue(bool is_priority = false) : m_is_priority(is_priority) {}

    void push(T item) {
        std::lock_guard<std::mutex> lock(m_mutex);
            if (m_is_priority) {
                auto it = std::find_if(m_container.begin(), m_container.end(),
                    [&item](const T& existing) {
                        return item.duration < existing.duration;
                    });
                m_container.insert(it, std::move(item));
            }
            else {
                m_container.push_back(std::move(item));
            }
    }

    bool pop(T& item) {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (m_container.empty()) {
            return false;
        }

        item = std::move(m_container.front());
        m_container.pop_front();
        return true;
    }

    std::list<T> extract_timed_out() {
        std::unique_lock<std::mutex> lock(m_mutex);
        std::list<T> timed_out_tasks;
        auto now = std::chrono::steady_clock::now();

        auto it = m_container.begin();
        while (it != m_container.end()) {
            //Закидаєм в timed_out_tasks ті таски, які сидять в черзі більше, ніж (2 * час виконання цієї таски) 
            auto wait_time = std::chrono::duration_cast<std::chrono::milliseconds>(now - it->created_at);
            if (wait_time >= (it->duration * 2)) {
                timed_out_tasks.push_back(std::move(*it));
                it = m_container.erase(it);
            }
            else {
                ++it;
            }
        }
        return timed_out_tasks;
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_container.empty();
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_container.size();
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_container.clear();
    }
};

class ThreadPool {
private:
    SafeQueue<Task> m_queue1;
    SafeQueue<Task> m_queue2;
    std::vector<std::thread> m_workers;
    mutable std::mutex m_pool_mutex;
    mutable std::mutex m_cout_mutex;
    std::condition_variable m_cv1;
    std::condition_variable m_cv2;

    std::atomic<int> m_tasks_total{ 0 };
    std::atomic<int> m_tasks_finished{ 0 };
    std::atomic<int> m_tasks_migrated{ 0 };
    std::atomic<long long> m_total_wait_time_ns{ 0 };
    std::atomic<long long> m_total_work_time_ns{ 0 };

    bool m_initialized;
    bool m_terminated;
    bool m_paused;
    bool m_wait_on_exit;

    void worker_routine(int queue_id) {
        while (true) {
            Task task(0, nullptr, 0);
            bool task_acquired = false;
            {
                std::unique_lock<std::mutex> lock(m_pool_mutex);
                std::condition_variable& current_cv = (queue_id == 1) ? m_cv1 : m_cv2;

                current_cv.wait(lock, [this, queue_id] {
                    bool has_tasks = (queue_id == 1) ? !m_queue1.empty() : !m_queue2.empty();
                    return m_terminated || (!m_paused && has_tasks);
                    });

                if (m_terminated) {
                    bool both_empty = m_queue1.empty() && m_queue2.empty();
                    if (!m_wait_on_exit || both_empty) {
                        return;
                    }

                    bool my_queue_empty = (queue_id == 1) ? m_queue1.empty() : m_queue2.empty();
                    if (my_queue_empty) {
                        current_cv.wait_for(lock, std::chrono::milliseconds(10));
                        continue;
                    }
                }

                if (queue_id == 1 && !m_paused) {
                    auto migrated_tasks = m_queue1.extract_timed_out();
                    for (auto& t : migrated_tasks) {
                        {
                            std::lock_guard<std::mutex> lock(m_cout_mutex);
                            std::cout << "[Audit] Task #" << t.id << " migrated from Q1 to Q2 (waited too long)\n";
                        }
                        m_queue2.push(std::move(t));
                        m_tasks_migrated++;
                        m_cv2.notify_one();
                    }
                }
                if (queue_id == 1) {
                    task_acquired = m_queue1.pop(task);
                }
                else {
                    task_acquired = m_queue2.pop(task);
                }
            }
            if (task_acquired) {
                auto now = std::chrono::steady_clock::now();
                auto wait_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(now - task.created_at);
                m_total_wait_time_ns += wait_duration.count();

                {
                    std::lock_guard<std::mutex> lock(m_cout_mutex);
                    std::cout << "[Worker Q" << queue_id << "] Started Task #" << task.id << "\n";
                }

                auto work_start = std::chrono::steady_clock::now();
                task.work();
                auto work_end = std::chrono::steady_clock::now();
                auto work_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(work_end - work_start);
                m_total_work_time_ns += work_duration.count();
                m_tasks_finished++;

                {
                    std::lock_guard<std::mutex> lock(m_cout_mutex);
                    std::cout << "[Worker Q" << queue_id << "] Finished Task #" << task.id << "\n";
                }
            }
        }
    }


public:
    ThreadPool()
        : m_queue1(true), //черга з пріоритетами 
        m_queue2(false), // звичайна FIFO черга
        m_initialized(false),
        m_terminated(false),
        m_paused(false),
        m_wait_on_exit(true) {}

    void initialize() {
        std::unique_lock<std::mutex> lock(m_pool_mutex);
        if (m_initialized || m_terminated) return;

        for (int i = 0; i < 3; ++i) {
            m_workers.emplace_back(&ThreadPool::worker_routine, this, 1);
        }

        m_workers.emplace_back(&ThreadPool::worker_routine, this, 2);

        m_initialized = true;
    }

    void add_task(Task task) {
        {
            std::unique_lock<std::mutex> lock(m_pool_mutex);
            if (m_terminated) return;
            m_tasks_total++;
        }
        m_queue1.push(std::move(task));
        m_cv1.notify_one();
    }

    void set_pause(bool paused) {
        {
            std::unique_lock<std::mutex> lock(m_pool_mutex);
            m_paused = paused;
        }
        if (!paused) {
            m_cv1.notify_all();
            m_cv2.notify_all();
        }
    }

    void terminate(bool wait_for_tasks) {
        {
            std::unique_lock<std::mutex> lock(m_pool_mutex);
            if (m_terminated) return;

            m_terminated = true;
            m_wait_on_exit = wait_for_tasks;

            if (!wait_for_tasks) {
                m_queue1.clear();
                m_queue2.clear();
            }
        }

        m_cv1.notify_all();
        m_cv2.notify_all();

        for (std::thread& worker : m_workers) {
            if (worker.joinable()) worker.join();
        }
        m_workers.clear();
        m_initialized = false;
        {
            std::lock_guard<std::mutex> lock(m_cout_mutex);
            std::cout << "[Pool] Terminated " << (wait_for_tasks ? "gracefully" : "instantly") << "\n";
        }
    }

    size_t get_q1_size() const { return m_queue1.size(); }
    size_t get_q2_size() const { return m_queue2.size(); }

    void print_stats() const {
        std::lock_guard<std::mutex> lock(m_pool_mutex);

        int finished = m_tasks_finished.load();
        if (finished == 0) {
            std::cout << "No tasks were completed.\n";
            return;
        }

        double avg_wait = (m_total_wait_time_ns.load() / (double)finished) / 1'000'000.0;
        double avg_work = (m_total_work_time_ns.load() / (double)finished) / 1'000'000.0;

        std::cout << "\n========== THREAD POOL STATISTICS ==========\n";
        std::cout << "Tasks Generated: " << m_tasks_total.load() << "\n";
        std::cout << "Tasks Finished:  " << finished << "\n";
        std::cout << "Tasks Migrated:  " << m_tasks_migrated.load() << "\n";
        std::cout << "Avg Wait Time:   " << avg_wait << " ms\n";
        std::cout << "Avg Work Time:   " << avg_work << " ms\n";
        std::cout << "============================================\n";
    }
};

//ГЕНЕРАТОР ЗАДАЧ
void producer_routine(ThreadPool& pool, int producer_id, std::atomic<bool>& stop_signal) {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist_duration(5, 10);
    std::uniform_int_distribution<> dist_sleep(1, 3);

    int task_counter = 0;
    while (!stop_signal.load()) {
        int duration = dist_duration(gen);
        unsigned int task_id = producer_id * 1000 + (++task_counter);

        Task t(task_id, [task_id, duration]() {
            std::this_thread::sleep_for(std::chrono::seconds(duration));
            }, duration);

        pool.add_task(std::move(t));
        std::this_thread::sleep_for(std::chrono::seconds(dist_sleep(gen)));
    }
}

int main() {
    ThreadPool pool;
    pool.initialize();

    std::atomic<bool> stop_producers{ false };
    std::vector<std::thread> producers;

    for (int i = 1; i <= 3; ++i) {
        producers.emplace_back(producer_routine, std::ref(pool), i, std::ref(stop_producers));
    }

    double q1_avg_sum = 0, q2_avg_sum = 0;
    int measurements = 0;

    std::cout << ">>> STARTING TEST (25 seconds of generating) <<<\n";
    for (int sec = 1; sec <= 25; ++sec) {
        std::this_thread::sleep_for(std::chrono::seconds(1));

        q1_avg_sum += pool.get_q1_size();
        q2_avg_sum += pool.get_q2_size();
        measurements++;

        if (sec == 10) {
            std::cout << "\n>>> PAUSING POOL FOR 5 SECONDS <<<\n";
            pool.set_pause(true);
        }
        if (sec == 15) {
            std::cout << "\n>>> RESUMING POOL <<<\n";
            pool.set_pause(false);
        }

        if (sec % 5 == 0) {
            std::cout << "[Monitor] Sec: " << sec << " | Q1 size: " << pool.get_q1_size()
                << " | Q2 size: " << pool.get_q2_size() << "\n";
        }
    }

    stop_producers = true;
    for (auto& p : producers) p.join();
    std::cout << "\n>>> GENERATORS STOPPED. <<<\n";

    //========Якщо terminate(false), то комент цієї частини============
    /*std::cout << ">>> DRAINING QUEUES... <<<\n";
    while (pool.get_q1_size() > 0 || pool.get_q2_size() > 0) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        q1_avg_sum += pool.get_q1_size();
        q2_avg_sum += pool.get_q2_size();
        measurements++;

        if (measurements % 5 == 0) {
            std::cout << "[Monitor] Q1: " << pool.get_q1_size()
                << " | Q2: " << pool.get_q2_size() << "\n";
        }
    }*/
    //==================================================================
    std::cout << "\n>>> CALLING POOL TERMINATE... <<<\n";
    pool.terminate(false); //false - instant || true - graceful


    pool.print_stats();
    std::cout << "Avg Q1 Length: " << std::fixed << std::setprecision(2) << q1_avg_sum / measurements << "\n";
    std::cout << "Avg Q2 Length: " << std::fixed << std::setprecision(2) << q2_avg_sum / measurements << "\n";
    std::cout << ">>> TEST COMPLETED <<<\n";

    return 0;
}