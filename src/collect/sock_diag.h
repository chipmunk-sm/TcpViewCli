#pragma once

#include "collect/types.h"

#include <vector>

namespace tcpview {

class SockDiag {
public:
    SockDiag();
    ~SockDiag();
    SockDiag(const SockDiag &) = delete;
    SockDiag &operator=(const SockDiag &) = delete;

    bool dump(Protocol protocol, std::vector<InetSocket> &out);

private:
    bool open();
    void close();

    int m_fd = -1;
    unsigned int m_sequence = 0;
    std::vector<char> m_buffer;
};

class InetLister {
public:
    std::vector<InetSocket> list();
    bool netlinkUsed() const { return m_netlinkUsed; }

private:
    SockDiag m_diag;
    bool m_disabled[4] = {false, false, false, false};
    bool m_netlinkUsed = false;
};

}
