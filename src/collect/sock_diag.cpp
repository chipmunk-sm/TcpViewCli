#include "collect/sock_diag.h"

#include "collect/net_reader.h"

#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/sock_diag.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace tcpview {

namespace {

struct DiagRequest {
    struct nlmsghdr header;
    struct inet_diag_req_v2 body;
};

bool diagTarget(Protocol protocol, uint8_t &family, uint8_t &transport)
{
    switch (protocol) {
    case Protocol::Tcp: family = AF_INET; transport = IPPROTO_TCP; return true;
    case Protocol::Udp: family = AF_INET; transport = IPPROTO_UDP; return true;
    case Protocol::Tcp6: family = AF_INET6; transport = IPPROTO_TCP; return true;
    case Protocol::Udp6: family = AF_INET6; transport = IPPROTO_UDP; return true;
    case Protocol::Raw:
    case Protocol::Raw6: break;
    }
    return false;
}

void fillSocket(const struct inet_diag_msg &msg, Protocol protocol, InetSocket &socket)
{
    bool ipv6 = msg.idiag_family == AF_INET6;
    socket.protocol = protocol;
    socket.localAddress = formatAddress(msg.id.idiag_src, ipv6);
    socket.remoteAddress = formatAddress(msg.id.idiag_dst, ipv6);
    socket.localPort = ntohs(msg.id.idiag_sport);
    socket.remotePort = ntohs(msg.id.idiag_dport);
    socket.state = msg.idiag_state;
    socket.uid = msg.idiag_uid;
    socket.inode = msg.idiag_inode;
    socket.rxQueue = msg.idiag_rqueue;
    socket.txQueue = msg.idiag_state == StateListen ? 0 : msg.idiag_wqueue;
}

}

SockDiag::SockDiag()
    : m_buffer(65536)
{
}

SockDiag::~SockDiag()
{
    close();
}

bool SockDiag::open()
{
    if (m_fd >= 0)
        return true;
    m_fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_SOCK_DIAG);
    return m_fd >= 0;
}

void SockDiag::close()
{
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

bool SockDiag::dump(Protocol protocol, std::vector<InetSocket> &out)
{
    uint8_t family = 0;
    uint8_t transport = 0;
    if (!diagTarget(protocol, family, transport) || !open())
        return false;

    DiagRequest request;
    std::memset(&request, 0, sizeof(request));
    request.header.nlmsg_len = sizeof(request);
    request.header.nlmsg_type = SOCK_DIAG_BY_FAMILY;
    request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    request.header.nlmsg_seq = ++m_sequence;
    request.body.sdiag_family = family;
    request.body.sdiag_protocol = transport;
    request.body.idiag_states = ~0u;

    struct sockaddr_nl kernel;
    std::memset(&kernel, 0, sizeof(kernel));
    kernel.nl_family = AF_NETLINK;
    if (::sendto(m_fd, &request, sizeof(request), 0, reinterpret_cast<struct sockaddr *>(&kernel), sizeof(kernel)) < 0) {
        close();
        return false;
    }

    std::vector<InetSocket> sockets;
    while (true) {
        ssize_t received = ::recv(m_fd, m_buffer.data(), m_buffer.size(), 0);
        if (received < 0 && errno == EINTR)
            continue;
        if (received <= 0) {
            close();
            return false;
        }
        size_t left = static_cast<size_t>(received);
        const char *cursor = m_buffer.data();
        while (left >= sizeof(struct nlmsghdr)) {
            const auto *header = reinterpret_cast<const struct nlmsghdr *>(cursor);
            size_t length = header->nlmsg_len;
            if (length < sizeof(struct nlmsghdr) || length > left) {
                close();
                return false;
            }
            if (header->nlmsg_seq == m_sequence) {
                if (header->nlmsg_type == NLMSG_DONE) {
                    out.insert(out.end(), std::make_move_iterator(sockets.begin()), std::make_move_iterator(sockets.end()));
                    return true;
                }
                if (header->nlmsg_type == NLMSG_ERROR) {
                    close();
                    return false;
                }
                if (header->nlmsg_type == SOCK_DIAG_BY_FAMILY && length >= NLMSG_LENGTH(sizeof(struct inet_diag_msg))) {
                    InetSocket socket;
                    fillSocket(*reinterpret_cast<const struct inet_diag_msg *>(NLMSG_DATA(header)), protocol, socket);
                    if (!socket.localAddress.empty() && !socket.remoteAddress.empty())
                        sockets.push_back(std::move(socket));
                }
            }
            size_t step = NLMSG_ALIGN(length);
            if (step >= left)
                break;
            cursor += step;
            left -= step;
        }
    }
}

std::vector<InetSocket> InetLister::list()
{
    static const Protocol kOrder[] = {Protocol::Tcp, Protocol::Udp, Protocol::Tcp6, Protocol::Udp6};
    std::vector<InetSocket> result;
    m_netlinkUsed = false;
    for (size_t i = 0; i < 4; ++i) {
        if (!m_disabled[i]) {
            if (m_diag.dump(kOrder[i], result)) {
                m_netlinkUsed = true;
                continue;
            }
            m_disabled[i] = true;
        }
        readInetFile(kOrder[i], result);
    }
    readInetFile(Protocol::Raw, result);
    readInetFile(Protocol::Raw6, result);
    return result;
}

}
