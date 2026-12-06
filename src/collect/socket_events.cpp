#include "collect/socket_events.h"

#include "collect/net_reader.h"
#include "collect/scanner.h"

#include <arpa/inet.h>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/sock_diag.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace tcpview {

namespace {

const unsigned int kGroups[] = {SKNLGRP_INET_TCP_DESTROY, SKNLGRP_INET_UDP_DESTROY, SKNLGRP_INET6_TCP_DESTROY,
                                SKNLGRP_INET6_UDP_DESTROY};

bool protocolOfGroup(unsigned int group, Protocol &protocol)
{
    switch (group) {
    case SKNLGRP_INET_TCP_DESTROY: protocol = Protocol::Tcp; return true;
    case SKNLGRP_INET_UDP_DESTROY: protocol = Protocol::Udp; return true;
    case SKNLGRP_INET6_TCP_DESTROY: protocol = Protocol::Tcp6; return true;
    case SKNLGRP_INET6_UDP_DESTROY: protocol = Protocol::Udp6; return true;
    default: return false;
    }
}

enum class ReadResult { Message, Empty, Lost, Failed };

ReadResult readOne(int fd, std::vector<char> &buffer, DestroyedSocket &event, bool &valid)
{
    valid = false;
    struct sockaddr_nl from;
    struct iovec io = {buffer.data(), buffer.size()};
    char control[CMSG_SPACE(sizeof(struct nl_pktinfo))];
    struct msghdr message;
    std::memset(&message, 0, sizeof(message));
    message.msg_name = &from;
    message.msg_namelen = sizeof(from);
    message.msg_iov = &io;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof(control);
    ssize_t received = ::recvmsg(fd, &message, MSG_DONTWAIT);
    if (received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return ReadResult::Empty;
        if (errno == EINTR)
            return ReadResult::Message;
        if (errno == ENOBUFS)
            return ReadResult::Lost;
        return ReadResult::Failed;
    }
    unsigned int group = 0;
    for (struct cmsghdr *header = CMSG_FIRSTHDR(&message); header; header = CMSG_NXTHDR(&message, header)) {
        if (header->cmsg_level == SOL_NETLINK && header->cmsg_type == NETLINK_PKTINFO) {
            struct nl_pktinfo info;
            std::memcpy(&info, CMSG_DATA(header), sizeof(info));
            group = info.group;
        }
    }
    Protocol protocol = Protocol::Tcp;
    size_t length = static_cast<size_t>(received);
    if (!protocolOfGroup(group, protocol) || length < NLMSG_LENGTH(sizeof(struct inet_diag_msg)))
        return ReadResult::Message;
    const auto *header = reinterpret_cast<const struct nlmsghdr *>(buffer.data());
    if (header->nlmsg_type != SOCK_DIAG_BY_FAMILY || header->nlmsg_len > length)
        return ReadResult::Message;
    const auto *msg = reinterpret_cast<const struct inet_diag_msg *>(NLMSG_DATA(header));
    bool ipv6 = msg->idiag_family == AF_INET6;
    event.monotonic = monotonicSeconds();
    event.socket = InetSocket();
    event.socket.protocol = protocol;
    event.socket.localAddress = formatAddress(msg->id.idiag_src, ipv6);
    event.socket.remoteAddress = formatAddress(msg->id.idiag_dst, ipv6);
    event.socket.localPort = ntohs(msg->id.idiag_sport);
    event.socket.remotePort = ntohs(msg->id.idiag_dport);
    event.socket.state = msg->idiag_state;
    valid = !event.socket.localAddress.empty() && !event.socket.remoteAddress.empty();
    return ReadResult::Message;
}

}

SocketEventMonitor::~SocketEventMonitor()
{
    close();
}

void SocketEventMonitor::close()
{
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_pending.clear();
}

bool SocketEventMonitor::open(std::string &error)
{
    close();
    m_buffer.resize(8192);
    m_fd = ::socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_SOCK_DIAG);
    if (m_fd < 0) {
        error = std::string("netlink socket: ") + std::strerror(errno);
        return false;
    }
    struct sockaddr_nl local;
    std::memset(&local, 0, sizeof(local));
    local.nl_family = AF_NETLINK;
    if (::bind(m_fd, reinterpret_cast<struct sockaddr *>(&local), sizeof(local)) != 0) {
        error = std::string("netlink bind: ") + std::strerror(errno);
        close();
        return false;
    }
    for (unsigned int group : kGroups) {
        if (::setsockopt(m_fd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &group, sizeof(group)) != 0) {
            error = std::string("netlink group: ") + std::strerror(errno);
            close();
            return false;
        }
    }
    int on = 1;
    ::setsockopt(m_fd, SOL_NETLINK, NETLINK_PKTINFO, &on, sizeof(on));
    int size = 8 * 1024 * 1024;
    if (::setsockopt(m_fd, SOL_SOCKET, SO_RCVBUFFORCE, &size, sizeof(size)) != 0)
        ::setsockopt(m_fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size));
    if (!selfCheck(error)) {
        close();
        return false;
    }
    return true;
}

bool SocketEventMonitor::selfCheck(std::string &error)
{
    int probe = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (probe < 0) {
        error = std::string("probe socket: ") + std::strerror(errno);
        return false;
    }
    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t length = sizeof(addr);
    if (::bind(probe, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0 ||
        ::getsockname(probe, reinterpret_cast<struct sockaddr *>(&addr), &length) != 0) {
        error = std::string("probe bind: ") + std::strerror(errno);
        ::close(probe);
        return false;
    }
    int port = ntohs(addr.sin_port);
    ::close(probe);

    double deadline = monotonicSeconds() + 0.5;
    while (true) {
        double left = deadline - monotonicSeconds();
        if (left <= 0)
            break;
        struct pollfd item = {m_fd, POLLIN, 0};
        int ready = ::poll(&item, 1, static_cast<int>(left * 1000) + 1);
        if (ready < 0 && errno != EINTR)
            break;
        while (true) {
            DestroyedSocket event;
            bool valid = false;
            ReadResult result = readOne(m_fd, m_buffer, event, valid);
            if (result == ReadResult::Empty || result == ReadResult::Failed)
                break;
            if (!valid)
                continue;
            if (event.socket.protocol == Protocol::Udp && event.socket.localPort == port &&
                event.socket.localAddress == "127.0.0.1")
                return true;
            if (event.socket.localPort != 0)
                m_pending.push_back(std::move(event));
        }
    }
    error = "events not delivered";
    return false;
}

void SocketEventMonitor::drain(std::vector<DestroyedSocket> &out, size_t limit, bool &lost)
{
    for (auto &event : m_pending) {
        if (out.size() < limit)
            out.push_back(std::move(event));
        else
            lost = true;
    }
    m_pending.clear();
    if (m_fd < 0)
        return;
    while (true) {
        DestroyedSocket event;
        bool valid = false;
        ReadResult result = readOne(m_fd, m_buffer, event, valid);
        if (result == ReadResult::Empty)
            return;
        if (result == ReadResult::Failed) {
            lost = true;
            return;
        }
        if (result == ReadResult::Lost) {
            lost = true;
            continue;
        }
        if (!valid || event.socket.localPort == 0)
            continue;
        if (out.size() < limit)
            out.push_back(std::move(event));
        else
            lost = true;
    }
}

}
