#include "collect/types.h"

namespace tcpview {

const char *protocolName(Protocol protocol)
{
    switch (protocol) {
    case Protocol::Tcp: return "tcp";
    case Protocol::Udp: return "udp";
    case Protocol::Tcp6: return "tcp6";
    case Protocol::Udp6: return "udp6";
    case Protocol::Raw: return "raw";
    case Protocol::Raw6: return "raw6";
    }
    return "?";
}

bool isIpv6(Protocol protocol)
{
    return protocol == Protocol::Tcp6 || protocol == Protocol::Udp6 || protocol == Protocol::Raw6;
}

bool isTcp(Protocol protocol)
{
    return protocol == Protocol::Tcp || protocol == Protocol::Tcp6;
}

const char *stateName(unsigned int state)
{
    switch (state) {
    case StateEmpty: return "";
    case StateEstablished: return "established";
    case StateSynSent: return "syn_sent";
    case StateSynRecv: return "syn_recv";
    case StateFinWait1: return "fin_wait1";
    case StateFinWait2: return "fin_wait2";
    case StateTimeWait: return "time_wait";
    case StateClose: return "unconnected";
    case StateCloseWait: return "close_wait";
    case StateLastAck: return "last_ack";
    case StateListen: return "listen";
    case StateClosing: return "closing";
    case StateClosed: return "closed";
    case StateRemoved: return "removed";
    default: return "unknown";
    }
}

const char *stateKey(unsigned int state)
{
    if (state == StateEmpty)
        return "empty";
    return stateName(state);
}

const std::vector<unsigned int> &allStates()
{
    static const std::vector<unsigned int> states = {
        StateEmpty,    StateEstablished, StateSynSent, StateSynRecv, StateFinWait1,
        StateFinWait2, StateTimeWait,    StateClose,   StateCloseWait, StateLastAck,
        StateListen,   StateClosing,     StateClosed,  StateRemoved,
    };
    return states;
}

std::string InetSocket::key() const
{
    return std::string(protocolName(protocol)) + "|" + localAddress + "|" + std::to_string(localPort) + "|" +
           remoteAddress + "|" + std::to_string(remotePort);
}

const char *unixTypeName(int type)
{
    switch (type) {
    case 1: return "stream";
    case 2: return "dgram";
    case 5: return "seqpacket";
    default: return "unix";
    }
}

const char *fileKindName(FileKind kind)
{
    switch (kind) {
    case FileKind::File: return "file";
    case FileKind::Socket: return "socket";
    case FileKind::Pipe: return "pipe";
    case FileKind::Device: return "device";
    case FileKind::AnonInode: return "anon";
    case FileKind::Memfd: return "memfd";
    case FileKind::Deleted: return "deleted";
    case FileKind::Other: return "other";
    }
    return "other";
}

std::string Process::label() const
{
    if (!cmdline.empty())
        return cmdline;
    return "[" + name + "]";
}

const Process *Snapshot::process(int pid) const
{
    auto it = processes.find(pid);
    return it == processes.end() ? nullptr : &it->second;
}

int Snapshot::ownerOf(uint64_t inode) const
{
    auto it = socketOwners.find(inode);
    if (it == socketOwners.end() || it->second.empty())
        return 0;
    return it->second.front();
}

}
