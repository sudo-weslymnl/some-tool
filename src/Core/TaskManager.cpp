#include "Core/TaskManager.h"
#include "Core/Localization.h"
#include "Core/Settings.h"
#include "Core/TrayIcon.h"

#include <algorithm>
#include <exception>

namespace {
    constexpr int kMaximumWorkers = 4;
    constexpr size_t kMaximumLogLines = 20;
}

TaskManager& TaskManager::getInstance() {
    static TaskManager instance;
    return instance;
}

TaskManager::TaskManager() {
    workerLimit = std::clamp(Settings::getInstance().threadLimit, 1, kMaximumWorkers);
    startWorkers(kMaximumWorkers);
}

void TaskManager::startWorkers(size_t count) {
    workers.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        workers.emplace_back([this] { workerLoop(); });
    }
}

TaskManager::~TaskManager() {
    cancelAll();
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        stop = true;
    }
    cv.notify_all();
    for (std::thread& worker : workers) {
        if (worker.joinable()) worker.join();
    }
}

bool TaskManager::isFinishedStatus(const std::string& status) {
    return status == "Completed" || status == "Failed" || status == "Cancelled";
}

void TaskManager::workerLoop() {
    for (;;) {
        QueuedTask item;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            cv.wait(lock, [this] {
                return stop || (!tasks.empty() && activeWorkers < workerLimit);
            });

            if (stop && tasks.empty()) return;
            if (tasks.empty()) continue;
            // During shutdown cancellation requests are issued first. Keep the concurrency
            // limit respected in normal operation, while allowing shutdown to drain safely.
            if (!stop && activeWorkers >= workerLimit) continue;

            item = std::move(tasks.front());
            tasks.pop();
            ++activeWorkers;
        }

        updateTaskStatus(item.first, "Running");
        try {
            if (isCancellationRequested(item.first)) {
                updateTaskStatus(item.first, "Cancelled");
            } else {
                item.second(item.first);
                const std::vector<DownloadTask> snapshot = getTasks();
                for (const auto& task : snapshot) {
                    if (task.id != item.first) continue;
                    if (task.status == "Running" || task.status == "Cancelling") {
                        updateTaskStatus(item.first,
                            isCancellationRequested(item.first) ? "Cancelled" : "Completed");
                    }
                    break;
                }
            }
        } catch (const std::exception& ex) {
            appendTaskLog(item.first, std::string("Exception: ") + ex.what());
            updateTaskStatus(item.first, "Failed");
        } catch (...) {
            appendTaskLog(item.first, "An unknown error occurred while executing the task.");
            updateTaskStatus(item.first, "Failed");
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex);
            cancellationRequested.erase(item.first);
            if (activeWorkers > 0) --activeWorkers;
        }
        cv.notify_all();
    }
}

void TaskManager::enqueueTask(const std::string& taskName, std::function<void(int taskId)> task) {
    if (!task) return;

    std::lock_guard<std::mutex> queueLock(queueMutex);
    if (stop) return;

    const int currentId = nextId++;
    {
        std::lock_guard<std::mutex> taskLock(tasksMutex);
        taskList.push_back({currentId, taskName, "Queued", -1, "", ""});
        taskActions[currentId] = task;
    }
    tasks.emplace(currentId, std::move(task));
    cv.notify_one();
}

std::vector<DownloadTask> TaskManager::getTasks() const {
    std::lock_guard<std::mutex> lock(tasksMutex);
    return taskList;
}

void TaskManager::updateTaskStatus(int taskId, const std::string& status) {
    std::string taskName;
    bool notify = false;
    {
        std::lock_guard<std::mutex> lock(tasksMutex);
        for (auto& task : taskList) {
            if (task.id != taskId) continue;
            task.status = status;
            if (status == "Completed") task.progress = 100;
            taskName = task.name;
            notify = status == "Completed" || status == "Failed" || status == "Cancelled";
            break;
        }
    }
    if (notify) {
        const char* title = status == "Completed" ? "Task completed" :
            (status == "Failed" ? "Task failed" : "Task cancelled");
        TrayIcon::ShowNotification(Localization::L(title), Localization::Text(taskName));
    }
}

void TaskManager::setTaskProgress(int taskId, int percent) {
    std::lock_guard<std::mutex> lock(tasksMutex);
    for (auto& task : taskList) {
        if (task.id == taskId) {
            task.progress = (percent < 0) ? -1 : std::clamp(percent, 0, 100);
            break;
        }
    }
}

void TaskManager::setTaskProgressInfo(int taskId, const std::string& line) {
    std::lock_guard<std::mutex> lock(tasksMutex);
    for (auto& task : taskList) {
        if (task.id == taskId) {
            task.progressInfo = line;
            break;
        }
    }
}

void TaskManager::appendTaskLog(int taskId, const std::string& line) {
    std::lock_guard<std::mutex> lock(tasksMutex);
    for (auto& task : taskList) {
        if (task.id != taskId) continue;
        if (!task.log.empty()) task.log.push_back('\n');
        task.log += line;
        while (static_cast<size_t>(std::count(task.log.begin(), task.log.end(), '\n')) + 1 > kMaximumLogLines) {
            const size_t firstNewline = task.log.find('\n');
            if (firstNewline == std::string::npos) break;
            task.log.erase(0, firstNewline + 1);
        }
        break;
    }
}

bool TaskManager::cancelTask(int taskId) {
    bool removedFromQueue = false;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        std::queue<QueuedTask> kept;
        while (!tasks.empty()) {
            QueuedTask item = std::move(tasks.front());
            tasks.pop();
            if (item.first == taskId) {
                removedFromQueue = true;
            } else {
                kept.push(std::move(item));
            }
        }
        tasks.swap(kept);
        if (!removedFromQueue) cancellationRequested.insert(taskId);
    }

    bool found = false;
    std::string currentStatus;
    {
        std::lock_guard<std::mutex> lock(tasksMutex);
        for (const auto& task : taskList) {
            if (task.id == taskId) {
                found = true;
                currentStatus = task.status;
                break;
            }
        }
    }
    if (!found || isFinishedStatus(currentStatus)) {
        std::lock_guard<std::mutex> lock(queueMutex);
        cancellationRequested.erase(taskId);
        return false;
    }

    if (removedFromQueue) {
        appendTaskLog(taskId, "The task was cancelled before it started.");
        updateTaskStatus(taskId, "Cancelled");
    } else if (currentStatus == "Queued" || currentStatus == "Running" || currentStatus == "Cancelling") {
        updateTaskStatus(taskId, "Cancelling");
        appendTaskLog(taskId, "Cancellation requested; stopping the process.");
    } else {
        std::lock_guard<std::mutex> lock(queueMutex);
        cancellationRequested.erase(taskId);
        return false;
    }
    cv.notify_all();
    return true;
}

bool TaskManager::retryTask(int taskId) {
    std::lock_guard<std::mutex> queueLock(queueMutex);
    if (stop) return false;

    std::lock_guard<std::mutex> taskLock(tasksMutex);
    auto it = std::find_if(taskList.begin(), taskList.end(),
        [taskId](const DownloadTask& task) { return task.id == taskId; });
    const auto actionIt = taskActions.find(taskId);
    if (it == taskList.end() || actionIt == taskActions.end()) return false;
    if (it->status != "Failed" && it->status != "Cancelled") return false;

    it->status = "Queued";
    it->progress = -1;
    it->progressInfo.clear();
    if (!it->log.empty()) it->log += "\n";
    it->log += "Retry added to the queue.";
    cancellationRequested.erase(taskId);
    tasks.emplace(taskId, actionIt->second);
    cv.notify_one();
    return true;
}

bool TaskManager::removeTask(int taskId) {
    std::lock_guard<std::mutex> lock(tasksMutex);
    auto it = std::find_if(taskList.begin(), taskList.end(),
        [taskId](const DownloadTask& task) { return task.id == taskId; });
    if (it == taskList.end() || !isFinishedStatus(it->status)) return false;
    taskActions.erase(taskId);
    taskList.erase(it);
    return true;
}

size_t TaskManager::clearFinishedTasks() {
    std::lock_guard<std::mutex> lock(tasksMutex);
    const size_t previous = taskList.size();
    for (auto it = taskList.begin(); it != taskList.end();) {
        if (isFinishedStatus(it->status)) {
            taskActions.erase(it->id);
            it = taskList.erase(it);
        } else {
            ++it;
        }
    }
    return previous - taskList.size();
}

void TaskManager::cancelAll() {
    const auto snapshot = getTasks();
    for (const auto& task : snapshot) {
        if (task.status == "Queued" || task.status == "Running" || task.status == "Cancelling")
            cancelTask(task.id);
    }
}

int TaskManager::getWorkerLimit() const {
    std::lock_guard<std::mutex> lock(queueMutex);
    return workerLimit;
}

void TaskManager::setWorkerLimit(int limit) {
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        workerLimit = std::clamp(limit, 1, kMaximumWorkers);
    }
    cv.notify_all();
}

bool TaskManager::isCancellationRequested(int taskId) const {
    std::lock_guard<std::mutex> lock(queueMutex);
    return cancellationRequested.find(taskId) != cancellationRequested.end();
}
