#include "model/files_view.h"

#include "collect/fd_reader.h"
#include "enrich/users.h"

#include <unordered_map>

namespace tcpview {

namespace {

std::string inetText(const InetSocket &s)
{
    std::string text = std::string(protocolName(s.protocol)) + " " + s.localAddress + ":" + std::to_string(s.localPort);
    if (s.state != StateListen && s.remotePort != 0)
        text += " -> " + s.remoteAddress + ":" + std::to_string(s.remotePort);
    if (isTcp(s.protocol))
        text += " " + std::string(stateName(s.state));
    return text;
}

}

FilesView::FilesView(ViewContext &context)
    : DataView(context)
{
    m_columns = {
        {"pid", "PID", ColumnType::Number, 8, true, true},
        {"process", "Process", ColumnType::Text, 16, true, false},
        {"user", "User", ColumnType::Text, 12, true, false},
        {"fd", "FD", ColumnType::Number, 6, true, true},
        {"type", "Type", ColumnType::Text, 8, true, false},
        {"inode", "Inode", ColumnType::Number, 12, false, true},
        {"info", "Info", ColumnType::Text, 48, true, false},
        {"target", "Target", ColumnType::Text, 0, true, false},
    };
    m_toggles = {
        {L'a', "all", "All", true},
    };
}

void FilesView::setScope(int pid)
{
    m_scopePid = pid;
    setToggle("all", pid == 0);
}

bool FilesView::scoped() const
{
    return m_scopePid != 0 && !toggleValue("all");
}

void FilesView::buildRows(const Snapshot &snapshot)
{
    std::unordered_map<uint64_t, const InetSocket *> inet;
    for (const auto &socket : snapshot.sockets) {
        if (socket.inode != 0)
            inet[socket.inode] = &socket;
    }
    std::unordered_map<uint64_t, std::vector<int>> pipes;
    for (const auto &item : snapshot.processes) {
        for (const auto &file : item.second.files) {
            if (file.kind == FileKind::Pipe && file.inode != 0) {
                auto &list = pipes[file.inode];
                if (list.empty() || list.back() != item.first)
                    list.push_back(item.first);
            }
        }
    }

    bool onlyScope = scoped();
    m_rows.clear();
    m_processes = 0;
    m_unknown = 0;
    m_scopeMissing = onlyScope && snapshot.processes.count(m_scopePid) == 0;
    for (const auto &item : snapshot.processes) {
        const Process &p = item.second;
        if (onlyScope && p.pid != m_scopePid)
            continue;
        if (!p.filesKnown) {
            if (!p.kernelThread)
                ++m_unknown;
            continue;
        }
        if (p.files.empty())
            continue;
        ++m_processes;
        const std::string &user = m_context.users.name(p.uid);
        for (const auto &file : p.files) {
            Row row;
            row.id = (static_cast<uint64_t>(p.pid) << 32) | static_cast<uint32_t>(file.fd);
            row.parent = static_cast<uint64_t>(p.pid);
            row.style = std::string("file_") + fileKindName(file.kind);
            row.cells.resize(ColCount);
            row.cells[ColPid] = Cell::numberOf(p.pid);
            row.cells[ColProcess] = Cell::textOf(p.name);
            row.cells[ColUser] = Cell::textOf(user);
            row.cells[ColFd] = Cell::numberOf(file.fd);
            row.cells[ColType] = Cell::textOf(fileKindName(file.kind));
            row.cells[ColInode] = file.inode ? Cell::numberOf(static_cast<int64_t>(file.inode)) : Cell();
            row.cells[ColTarget] = Cell::textOf(file.target);
            std::string info;
            if (file.kind == FileKind::Socket) {
                auto it = inet.find(file.inode);
                if (it != inet.end()) {
                    info = inetText(*it->second);
                } else {
                    auto unixSocket = snapshot.unixSockets.find(file.inode);
                    if (unixSocket != snapshot.unixSockets.end()) {
                        info = std::string("unix ") + unixTypeName(unixSocket->second.type);
                        if (!unixSocket->second.path.empty())
                            info += " " + unixSocket->second.path;
                    }
                }
            } else if (file.kind == FileKind::Pipe) {
                auto it = pipes.find(file.inode);
                if (it != pipes.end()) {
                    for (int other : it->second) {
                        if (other == p.pid)
                            continue;
                        const Process *peer = snapshot.process(other);
                        info += (info.empty() ? "peer " : ", ") + std::to_string(other) + (peer ? " " + peer->name : "");
                    }
                }
            }
            row.cells[ColInfo] = Cell::textOf(info);
            m_rows.push_back(std::move(row));
        }
    }
}

int FilesView::pidOf(const Row &row) const
{
    return static_cast<int>(row.id >> 32);
}

std::string FilesView::summary() const
{
    std::string text;
    if (scoped()) {
        const Process *p = m_snapshot ? m_snapshot->process(m_scopePid) : nullptr;
        text = "PID " + std::to_string(m_scopePid) + (p ? " " + p->name : std::string()) + ": " +
               std::to_string(m_rows.size()) + " open files";
        if (m_scopeMissing)
            text += ", the process has exited";
        else if (m_unknown > 0)
            text += ", no access (F2)";
        return text;
    }
    text = std::to_string(m_rows.size()) + " open files in " + std::to_string(m_processes) + " processes";
    if (m_unknown > 0)
        text += ", " + std::to_string(m_unknown) + " processes without access (F2)";
    return text;
}

std::string FilesView::details(const Row &row) const
{
    std::string text = describeColumns(*this, row);
    int pid = pidOf(row);
    int fd = static_cast<int>(row.id & 0xffffffffu);
    std::string info = readFdInfo(pid, fd);
    if (!info.empty())
        text += "\n/proc/" + std::to_string(pid) + "/fdinfo/" + std::to_string(fd) + ":\n" + info;
    return text;
}

}
