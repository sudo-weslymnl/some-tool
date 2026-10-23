#pragma once

#include <functional>
#include <string>
#include <vector>

namespace Core {
    // Returns a process exit code, -1 if it could not be started, or -2 if cancelled.
    int RunProcessCapture(const std::vector<std::string>& args,
                          const std::function<void(const std::string&)>& onLine = {},
                          int taskId = -1,
                          const std::function<bool()>& shouldCancel = {});
}
