#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

struct DownloadTask {
    int id = 0;
    std::string name;
    // Queued, Running, Cancelling, Completed, Failed, or Cancelled.
    std::string status;
    int progress = -1; // 0-100, -1 means that progress is not available.
    std::string progressInfo; // Latest human-readable progress line (speed/ETA/size when the tool provides it).
    std::string log;   // Bounded output log, latest 20 lines.
};

class TaskManager {
public:
    static TaskManager& getInstance();

    void enqueueTask(const std::string& taskName, std::function<void(int taskId)> task);
    std::vector<DownloadTask> getTasks() const;
    void updateTaskStatus(int taskId, const std::string& status);
    void setTaskProgress(int taskId, int percent);
    void setTaskProgressInfo(int taskId, const std::string& line);
    void appendTaskLog(int taskId, const std::string& line);

    bool cancelTask(int taskId);
    bool retryTask(int taskId);
    bool removeTask(int taskId);
    size_t clearFinishedTasks();
    void cancelAll();

    int getWorkerLimit() const;
    void setWorkerLimit(int limit);
    bool isCancellationRequested(int taskId) const;

private:
    TaskManager();
    ~TaskManager();
    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    using TaskAction = std::function<void(int)>;
    using QueuedTask = std::pair<int, TaskAction>;

    void startWorkers(size_t count);
    void workerLoop();
    static bool isFinishedStatus(const std::string& status);

    mutable std::mutex queueMutex;
    mutable std::mutex tasksMutex;
    std::condition_variable cv;
    std::queue<QueuedTask> tasks;
    std::vector<std::thread> workers;
    std::vector<DownloadTask> taskList;
    std::unordered_map<int, TaskAction> taskActions;
    std::unordered_set<int> cancellationRequested;
    bool stop = false;
    int nextId = 1;
    int workerLimit = 2;
    int activeWorkers = 0; // guarded by queueMutex
};
