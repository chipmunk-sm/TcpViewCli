#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace tcpview {

bool runCapture(const std::vector<std::string> &argv, int timeoutMs, std::string &output, std::string &error,
                const std::atomic<bool> *cancel = nullptr);

}
