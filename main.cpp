#include <algorithm>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <chrono>

#include "picosha2.h"


struct Task
{
    std::vector<std::string> words;
    bool stop = false;
};

class TaskQueue
{
public:
    explicit TaskQueue(size_t size = 10) : m_size(size) {}
    void push(Task task)
    {
        std::unique_lock lock(m_mutex);
        m_cvPush.wait(lock, [this] { return m_queue.size() < m_size; });
        m_queue.push(std::move(task));
        m_cvPop.notify_one();
    }

    void pop(Task& task)
    {
        std::unique_lock lock(m_mutex);
        m_cvPop.wait(lock, [this] { return !m_queue.empty(); });
        task = std::move(m_queue.front());
        m_queue.pop();
        m_cvPush.notify_one();
    }

private:
    std::queue<Task> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_cvPush;
    std::condition_variable m_cvPop;
    size_t m_size;
};

int main(int argc, char* argv[])
{
    if (argc < 3) {
        std::cerr << "Usage: app <input_file> <output_file>\n";
        return 1;
    }

    std::ifstream input(argv[1]);
    if (!input) {
        std::cerr << "Cannot open input file\n";
        return 1;
    }

    auto start_time = std::chrono::high_resolution_clock::now();

    unsigned workersCount = std::max(1u, std::thread::hardware_concurrency() - 1);

    TaskQueue queue(workersCount * 2);
    std::vector<std::unordered_map<std::string, int>> workerResults(workersCount);
    std::vector<std::thread> workers;

    // workers
    for (unsigned i = 0; i < workersCount; ++i) {
        workers.emplace_back([&queue, &workerResults, i]() {
            std::vector<unsigned char> hash(picosha2::k_digest_size);
            std::string buffer;
            buffer.reserve(128);

            while (true) {
                Task task;
                queue.pop(task);
                if (task.stop) 
                    break;
                for (size_t j = 1; j < task.words.size(); ++j) {
                    buffer.clear();
                    buffer += task.words[j - 1];
                    buffer += task.words[j];
                    picosha2::hash256( buffer.begin(), buffer.end(), hash.begin(), hash.end() );
                    if ((hash.back() & 0x0F) <= 7)
                        workerResults[i][task.words[j]]++;
                }
            }
        });
    }

    // file input
    constexpr size_t CHUNK = 10000;
    std::string previousWord;

    while (true) {
        Task task;
        task.words.reserve(CHUNK + 1);
        if (!previousWord.empty())
            task.words.push_back(previousWord);
        std::string word;
        while (task.words.size() < CHUNK && input >> word)
            task.words.push_back(word);
        if (task.words.size() <= 1)
            break;
        previousWord = task.words.back();
        queue.push(std::move(task));
    }

    // stop tasks
    for (unsigned i = 0; i < workersCount; ++i) {
        queue.push(Task{ {}, true });
    }
    for (auto& t : workers)
        t.join();

    // merge & sort & output
    std::unordered_map<std::string, int> result;
    for (const auto& res : workerResults) {
        for (const auto& [word, count] : res)
            result[word] += count;
    }
    std::vector<std::pair<std::string, int>> sortedResult(result.begin(), result.end());
    std::sort( sortedResult.begin(), sortedResult.end(),
        [](const auto& a, const auto& b) {
            if (a.second != b.second)
                return a.second > b.second;
            return a.first < b.first;
        }
    );
    std::ofstream output(argv[2]);
    for (const auto& [word, count] : sortedResult)
       output << word << ": " << count << '\n';

    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
    std::cout << "Duration: " << duration.count() << " ms" << std::endl;
}