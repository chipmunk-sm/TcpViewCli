#include "collect/snapshot_codec.h"

#include "collect/scanner.h"

#include <cstdlib>
#include <vector>

namespace tcpview {

namespace {

void appendField(std::string &out, const std::string &value)
{
    out.push_back('\t');
    for (char c : value) {
        if (c == '\\')
            out += "\\\\";
        else if (c == '\t')
            out += "\\t";
        else if (c == '\n')
            out += "\\n";
        else
            out.push_back(c);
    }
}

template <typename T>
void appendNumber(std::string &out, T value)
{
    out.push_back('\t');
    out += std::to_string(value);
}

std::vector<std::string> splitFields(const std::string &line)
{
    std::vector<std::string> fields;
    std::string current;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\t') {
            fields.push_back(std::move(current));
            current.clear();
        } else if (c == '\\' && i + 1 < line.size()) {
            char next = line[++i];
            current.push_back(next == 't' ? '\t' : next == 'n' ? '\n' : next);
        } else {
            current.push_back(c);
        }
    }
    fields.push_back(std::move(current));
    return fields;
}

long long toInt(const std::string &text)
{
    return std::strtoll(text.c_str(), nullptr, 10);
}

unsigned long long toUnsigned(const std::string &text)
{
    return std::strtoull(text.c_str(), nullptr, 10);
}

}

std::string encodeSnapshot(const Snapshot &snapshot)
{
    std::string out;
    out.reserve(1 << 16);
    const auto &sys = snapshot.system;
    out += "S";
    appendNumber(out, static_cast<long long>(snapshot.time));
    appendNumber(out, snapshot.privileged ? 1 : 0);
    for (double load : sys.load)
        appendField(out, std::to_string(load));
    appendField(out, std::to_string(sys.uptimeSec));
    appendNumber(out, sys.memTotalBytes);
    appendNumber(out, sys.memAvailableBytes);
    appendNumber(out, sys.ticksPerSecond);
    appendNumber(out, static_cast<long long>(sys.bootTime));
    appendField(out, sys.hostname);
    out.push_back('\n');

    for (const auto &s : snapshot.sockets) {
        out += "N";
        appendNumber(out, static_cast<int>(s.protocol));
        appendField(out, s.localAddress);
        appendNumber(out, s.localPort);
        appendField(out, s.remoteAddress);
        appendNumber(out, s.remotePort);
        appendNumber(out, s.state);
        appendNumber(out, s.uid);
        appendNumber(out, s.inode);
        appendNumber(out, s.txQueue);
        appendNumber(out, s.rxQueue);
        out.push_back('\n');
    }
    for (const auto &item : snapshot.unixSockets) {
        out += "U";
        appendNumber(out, item.second.inode);
        appendNumber(out, item.second.type);
        appendNumber(out, item.second.state);
        appendField(out, item.second.path);
        out.push_back('\n');
    }
    for (const auto &item : snapshot.processes) {
        const Process &p = item.second;
        out += "P";
        appendNumber(out, p.pid);
        appendNumber(out, p.ppid);
        appendNumber(out, p.uid);
        appendField(out, std::string(1, p.state));
        appendNumber(out, p.nice);
        appendNumber(out, p.threads);
        appendNumber(out, p.rssBytes);
        appendNumber(out, p.startTicks);
        appendNumber(out, p.cpuTicks);
        appendNumber(out, p.kernelThread ? 1 : 0);
        appendNumber(out, p.filesKnown ? 1 : 0);
        appendField(out, p.name);
        appendField(out, p.cmdline);
        out.push_back('\n');
        for (const auto &f : p.files) {
            out += "F";
            appendNumber(out, f.fd);
            appendNumber(out, static_cast<int>(f.kind));
            appendNumber(out, f.inode);
            appendField(out, f.target);
            out.push_back('\n');
        }
    }
    out += "E\n";
    return out;
}

void SnapshotDecoder::reset()
{
    m_pending.clear();
    m_building = Snapshot();
    m_currentProcess = nullptr;
    m_ready.reset();
}

void SnapshotDecoder::feed(const char *data, size_t size)
{
    m_pending.append(data, size);
    size_t start = 0;
    size_t pos;
    while ((pos = m_pending.find('\n', start)) != std::string::npos) {
        parseLine(m_pending.substr(start, pos - start));
        start = pos + 1;
    }
    m_pending.erase(0, start);
}

bool SnapshotDecoder::take(Snapshot &snapshot)
{
    if (!m_ready)
        return false;
    snapshot = std::move(*m_ready);
    m_ready.reset();
    return true;
}

void SnapshotDecoder::parseLine(const std::string &line)
{
    if (line.empty())
        return;
    char type = line[0];
    if (type == 'E') {
        linkSocketOwners(m_building);
        m_building.monotonic = monotonicSeconds();
        m_ready.reset(new Snapshot(std::move(m_building)));
        m_building = Snapshot();
        m_currentProcess = nullptr;
        return;
    }
    auto f = splitFields(line);
    if (type == 'S' && f.size() >= 12) {
        m_building.time = static_cast<std::time_t>(toInt(f[1]));
        m_building.privileged = toInt(f[2]) != 0;
        for (int i = 0; i < 3; ++i)
            m_building.system.load[i] = std::strtod(f[static_cast<size_t>(3 + i)].c_str(), nullptr);
        m_building.system.uptimeSec = std::strtod(f[6].c_str(), nullptr);
        m_building.system.memTotalBytes = toUnsigned(f[7]);
        m_building.system.memAvailableBytes = toUnsigned(f[8]);
        m_building.system.ticksPerSecond = static_cast<long>(toInt(f[9]));
        m_building.system.bootTime = static_cast<std::time_t>(toInt(f[10]));
        m_building.system.hostname = f[11];
    } else if (type == 'N' && f.size() >= 11) {
        InetSocket s;
        int protocol = static_cast<int>(toInt(f[1]));
        if (protocol < 0 || protocol > static_cast<int>(Protocol::Raw6))
            return;
        s.protocol = static_cast<Protocol>(protocol);
        s.localAddress = f[2];
        s.localPort = static_cast<int>(toInt(f[3]));
        s.remoteAddress = f[4];
        s.remotePort = static_cast<int>(toInt(f[5]));
        s.state = static_cast<unsigned int>(toUnsigned(f[6]));
        s.uid = static_cast<unsigned int>(toUnsigned(f[7]));
        s.inode = toUnsigned(f[8]);
        s.txQueue = toUnsigned(f[9]);
        s.rxQueue = toUnsigned(f[10]);
        m_building.sockets.push_back(std::move(s));
    } else if (type == 'U' && f.size() >= 5) {
        UnixSocket u;
        u.inode = toUnsigned(f[1]);
        u.type = static_cast<int>(toInt(f[2]));
        u.state = static_cast<int>(toInt(f[3]));
        u.path = f[4];
        m_building.unixSockets.emplace(u.inode, std::move(u));
    } else if (type == 'P' && f.size() >= 14) {
        Process p;
        p.pid = static_cast<int>(toInt(f[1]));
        p.ppid = static_cast<int>(toInt(f[2]));
        p.uid = static_cast<unsigned int>(toUnsigned(f[3]));
        p.state = f[4].empty() ? '?' : f[4][0];
        p.nice = static_cast<int>(toInt(f[5]));
        p.threads = static_cast<int>(toInt(f[6]));
        p.rssBytes = toUnsigned(f[7]);
        p.startTicks = toUnsigned(f[8]);
        p.cpuTicks = toUnsigned(f[9]);
        p.kernelThread = toInt(f[10]) != 0;
        p.filesKnown = toInt(f[11]) != 0;
        p.name = f[12];
        p.cmdline = f[13];
        int pid = p.pid;
        m_currentProcess = &(m_building.processes[pid] = std::move(p));
    } else if (type == 'F' && f.size() >= 5 && m_currentProcess) {
        OpenFile file;
        file.fd = static_cast<int>(toInt(f[1]));
        int kind = static_cast<int>(toInt(f[2]));
        if (kind < 0 || kind > static_cast<int>(FileKind::Other))
            kind = static_cast<int>(FileKind::Other);
        file.kind = static_cast<FileKind>(kind);
        file.inode = toUnsigned(f[3]);
        file.target = f[4];
        m_currentProcess->files.push_back(std::move(file));
    }
}

}
