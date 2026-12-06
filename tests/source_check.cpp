#include "collect/net_reader.h"
#include "collect/sock_diag.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace tcpview;

namespace {

const Protocol kProtocols[] = {Protocol::Tcp, Protocol::Udp, Protocol::Tcp6, Protocol::Udp6};

std::vector<int> g_fds;

int keep(int fd)
{
    if (fd >= 0)
        g_fds.push_back(fd);
    return fd;
}

int bindSocket(int family, int type, const char *address, bool v6only)
{
    int fd = keep(::socket(family, type | SOCK_CLOEXEC, 0));
    if (fd < 0)
        return -1;
    if (family == AF_INET6) {
        int flag = v6only ? 1 : 0;
        ::setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &flag, sizeof(flag));
        struct sockaddr_in6 addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin6_family = AF_INET6;
        ::inet_pton(AF_INET6, address, &addr.sin6_addr);
        if (::bind(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0)
            return -1;
    } else {
        struct sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        ::inet_pton(AF_INET, address, &addr.sin_addr);
        if (::bind(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0)
            return -1;
    }
    return fd;
}

void connectTo(int fd, int listener)
{
    struct sockaddr_storage addr;
    socklen_t length = sizeof(addr);
    if (::getsockname(listener, reinterpret_cast<struct sockaddr *>(&addr), &length) == 0)
        ::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), length);
}

void openSockets()
{
    int listen4 = bindSocket(AF_INET, SOCK_STREAM, "127.0.0.1", false);
    if (listen4 >= 0 && ::listen(listen4, 8) == 0) {
        int client = keep(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
        connectTo(client, listen4);
        keep(::accept4(listen4, nullptr, nullptr, SOCK_CLOEXEC));
    }
    int dual = bindSocket(AF_INET6, SOCK_STREAM, "::", false);
    if (dual >= 0 && ::listen(dual, 8) == 0) {
        struct sockaddr_in6 addr;
        socklen_t length = sizeof(addr);
        ::getsockname(dual, reinterpret_cast<struct sockaddr *>(&addr), &length);
        struct sockaddr_in target;
        std::memset(&target, 0, sizeof(target));
        target.sin_family = AF_INET;
        target.sin_port = addr.sin6_port;
        ::inet_pton(AF_INET, "127.0.0.1", &target.sin_addr);
        int client = keep(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
        ::connect(client, reinterpret_cast<struct sockaddr *>(&target), sizeof(target));
        keep(::accept4(dual, nullptr, nullptr, SOCK_CLOEXEC));
    }
    int listen6 = bindSocket(AF_INET6, SOCK_STREAM, "::1", true);
    if (listen6 >= 0)
        ::listen(listen6, 8);
    int udp4 = bindSocket(AF_INET, SOCK_DGRAM, "127.0.0.1", false);
    int udp4peer = bindSocket(AF_INET, SOCK_DGRAM, "127.0.0.1", false);
    if (udp4 >= 0 && udp4peer >= 0)
        connectTo(udp4peer, udp4);
    bindSocket(AF_INET6, SOCK_DGRAM, "::", false);
}

uint64_t inodeOf(int fd)
{
    struct stat info;
    if (::fstat(fd, &info) != 0)
        return 0;
    return info.st_ino;
}

std::map<std::string, InetSocket> byKey(const std::vector<InetSocket> &sockets)
{
    std::map<std::string, InetSocket> result;
    for (const auto &socket : sockets)
        result[socket.key()] = socket;
    return result;
}

bool same(const InetSocket &a, const InetSocket &b)
{
    return a.state == b.state && a.inode == b.inode && a.uid == b.uid;
}

std::string describe(const InetSocket &socket)
{
    char text[96];
    std::snprintf(text, sizeof(text), " state %u inode %llu uid %u", socket.state,
                  static_cast<unsigned long long>(socket.inode), socket.uid);
    return socket.key() + text;
}

double millisecondsPer(int rounds, const std::function<size_t()> &read, size_t &count)
{
    auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < rounds; ++i)
        count = read();
    std::chrono::duration<double, std::milli> spent = std::chrono::steady_clock::now() - started;
    return spent.count() / rounds;
}

std::vector<InetSocket> readProc()
{
    std::vector<InetSocket> result;
    for (Protocol protocol : kProtocols)
        readInetFile(protocol, result);
    return result;
}

bool compareOnce(SockDiag &diag, std::vector<std::string> &problems)
{
    problems.clear();
    auto before = byKey(readProc());
    std::vector<InetSocket> dumped;
    for (Protocol protocol : kProtocols)
        diag.dump(protocol, dumped);
    auto after = byKey(readProc());
    auto netlink = byKey(dumped);

    for (const auto &entry : before) {
        auto later = after.find(entry.first);
        if (later == after.end() || !same(entry.second, later->second))
            continue;
        auto found = netlink.find(entry.first);
        if (found == netlink.end())
            problems.push_back("missing in netlink: " + describe(entry.second));
        else if (!same(entry.second, found->second))
            problems.push_back("differs: proc" + describe(entry.second) + " netlink" + describe(found->second));
    }
    for (const auto &entry : netlink) {
        if (!before.count(entry.first) && !after.count(entry.first))
            problems.push_back("missing in proc: " + describe(entry.second));
    }

    std::set<uint64_t> inodes;
    for (const auto &entry : netlink)
        inodes.insert(entry.second.inode);
    for (int fd : g_fds) {
        uint64_t inode = inodeOf(fd);
        if (inode != 0 && !inodes.count(inode))
            problems.push_back("own socket not in netlink dump: inode " + std::to_string(inode));
    }
    return problems.empty();
}

}

int main()
{
    SockDiag diag;
    std::vector<InetSocket> probe;
    if (!diag.dump(Protocol::Tcp, probe)) {
        std::printf("SKIP: netlink sock_diag is not available\n");
        return 77;
    }
    openSockets();

    std::vector<std::string> problems;
    for (int attempt = 1; attempt <= 5; ++attempt) {
        if (compareOnce(diag, problems)) {
            std::printf("OK: netlink dump and /proc/net agree (%zu own sockets, attempt %d)\n", g_fds.size(), attempt);
            size_t procCount = 0;
            size_t diagCount = 0;
            double proc = millisecondsPer(10, [] { return readProc().size(); }, procCount);
            double netlink = millisecondsPer(10, [&diag] {
                std::vector<InetSocket> sockets;
                for (Protocol protocol : kProtocols)
                    diag.dump(protocol, sockets);
                return sockets.size();
            }, diagCount);
            std::printf("listing: /proc/net %.2f ms (%zu sockets), netlink %.2f ms (%zu sockets)\n", proc, procCount,
                        netlink, diagCount);
            return 0;
        }
        ::usleep(100000);
    }
    for (const auto &problem : problems)
        std::printf("%s\n", problem.c_str());
    std::printf("FAIL: %zu differences\n", problems.size());
    return 1;
}
