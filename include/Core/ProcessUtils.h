#pragma once

#include <functional>
#include <string>
#include <vector>

namespace Core {

    int RunProcessCapture(const std::vector<std::string>& args,
                          const std::function<void(const std::string&)>& onLine = {},
                          int taskId = -1,
                          const std::function<bool()>& shouldCancel = {});
}
