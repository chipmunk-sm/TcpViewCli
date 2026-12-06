#pragma once

#include "collect/types.h"

#include <string>
#include <vector>

namespace tcpview {

class SocketEventMonitor {
public:
    SocketEventMonitor() = default;
    ~SocketEventMonitor();
    SocketEventMonitor(const SocketEventMonitor &) = delete;
    SocketEventMonitor &operator=(const SocketEventMonitor &) = delete;

    bool open(std::string &error);
    void close();
    bool isOpen() const { return m_fd >= 0; }
    int fd() const { return m_fd; }
    void drain(std::vector<DestroyedSocket> &out, size_t limit, bool &lost);

private:
    bool selfCheck(std::string &error);

    int m_fd = -1;
    std::vector<char> m_buffer;
    std::vector<DestroyedSocket> m_pending;
};

}
