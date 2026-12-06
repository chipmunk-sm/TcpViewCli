#pragma once

#include <cstdint>
#include <ctime>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace tcpview {

enum class Protocol : int {
    Tcp,
    Udp,
    Tcp6,
    Udp6,
    Raw,
    Raw6
};

enum TcpState : unsigned int {
    StateEmpty = 0,
    StateEstablished,
    StateSynSent,
    StateSynRecv,
    StateFinWait1,
    StateFinWait2,
    StateTimeWait,
    StateClose,
    StateCloseWait,
    StateLastAck,
    StateListen,
    StateClosing,
    StateClosed,
    StateRemoved = 0xfc
};

const char *protocolName(Protocol protocol);
bool isIpv6(Protocol protocol);
bool isTcp(Protocol protocol);
const char *stateName(unsigned int state);
const char *stateKey(unsigned int state);
const std::vector<unsigned int> &allStates();

struct InetSocket {
    Protocol protocol = Protocol::Tcp;
    std::string localAddress;
    std::string remoteAddress;
    int localPort = 0;
    int remotePort = 0;
    unsigned int state = StateEmpty;
    unsigned int uid = 0;
    uint64_t inode = 0;
    uint64_t txQueue = 0;
    uint64_t rxQueue = 0;

    std::string key() const;
};

struct UnixSocket {
    uint64_t inode = 0;
    int type = 0;
    int state = 0;
    std::string path;
};

const char *unixTypeName(int type);

enum class FileKind : int {
    File,
    Socket,
    Pipe,
    Device,
    AnonInode,
    Memfd,
    Deleted,
    Other
};

const char *fileKindName(FileKind kind);

struct OpenFile {
    int fd = -1;
    FileKind kind = FileKind::Other;
    uint64_t inode = 0;
    std::string target;
};

struct Process {
    int pid = 0;
    int ppid = 0;
    unsigned int uid = 0;
    char state = '?';
    int nice = 0;
    int threads = 0;
    uint64_t rssBytes = 0;
    uint64_t startTicks = 0;
    uint64_t cpuTicks = 0;
    bool kernelThread = false;
    std::string name;
    std::string cmdline;
    bool filesKnown = false;
    std::vector<OpenFile> files;

    std::string label() const;
};

struct SystemInfo {
    double load[3] = {0, 0, 0};
    double uptimeSec = 0;
    uint64_t memTotalBytes = 0;
    uint64_t memAvailableBytes = 0;
    long ticksPerSecond = 100;
    std::time_t bootTime = 0;
    std::string hostname;
};

struct Snapshot {
    std::time_t time = 0;
    double monotonic = 0;
    bool privileged = false;
    SystemInfo system;
    std::vector<InetSocket> sockets;
    std::unordered_map<uint64_t, UnixSocket> unixSockets;
    std::map<int, Process> processes;
    std::unordered_map<uint64_t, std::vector<int>> socketOwners;

    const Process *process(int pid) const;
    int ownerOf(uint64_t inode) const;
};

struct DestroyedSocket {
    InetSocket socket;
    double monotonic = 0;
};

struct NetSample {
    std::time_t time = 0;
    double monotonic = 0;
    std::vector<InetSocket> sockets;
    std::vector<DestroyedSocket> destroyed;
    bool eventsLost = false;
    bool gap = false;
};

}
