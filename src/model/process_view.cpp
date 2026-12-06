#include "model/process_view.h"

#include "core/text.h"
#include "enrich/users.h"

#include <unistd.h>

#include <climits>
#include <cstdio>
#include <functional>
#include <unordered_set>

namespace tcpview {

namespace {

std::string readLink(const std::string &path)
{
    char buffer[PATH_MAX];
    ssize_t len = readlink(path.c_str(), buffer, sizeof(buffer) - 1);
    if (len <= 0)
        return std::string();
    return std::string(buffer, static_cast<size_t>(len));
}

std::string formatStart(std::time_t start, std::time_t now)
{
    if (now - start < 24 * 3600)
        return formatTime(start, "%H:%M");
    if (now - start < 365 * 24 * 3600)
        return formatTime(start, "%b%d");
    return formatTime(start, "%Y");
}

std::string socketText(const InetSocket &s)
{
    std::string text = std::string(protocolName(s.protocol)) + " " + s.localAddress + ":" + std::to_string(s.localPort);
    if (s.state != StateListen && s.remotePort != 0)
        text += " -> " + s.remoteAddress + ":" + std::to_string(s.remotePort);
    if (isTcp(s.protocol))
        text += " " + std::string(stateName(s.state));
    return text;
}

}

std::string processStateName(char state)
{
    switch (state) {
    case 'R': return "running";
    case 'S': return "sleeping";
    case 'D': return "disk sleep";
    case 'Z': return "zombie";
    case 'T': return "stopped";
    case 't': return "tracing stop";
    case 'I': return "idle";
    case 'X': return "dead";
    case 'P': return "parked";
    default: return std::string(1, state);
    }
}

ProcessView::ProcessView(ViewContext &context)
    : DataView(context)
{
    m_columns = {
        {"pid", "PID", ColumnType::Number, 8, true, true},
        {"ppid", "PPID", ColumnType::Number, 8, false, true},
        {"user", "User", ColumnType::Text, 16, true, false},
        {"state", "S", ColumnType::Text, 3, true, false},
        {"nice", "NI", ColumnType::Number, 4, false, true},
        {"threads", "Thr", ColumnType::Number, 6, true, true},
        {"cpu", "CPU%", ColumnType::Number, 6, true, true},
        {"memory", "RSS", ColumnType::Number, 8, true, true},
        {"start", "Start", ColumnType::Number, 6, true, false},
        {"sockets", "Net", ColumnType::Number, 5, true, true},
        {"files", "FDs", ColumnType::Number, 6, true, true},
        {"name", "Name", ColumnType::Text, 16, false, false},
        {"command", "Command", ColumnType::Text, 0, true, false},
    };
    m_toggles = {
        {L't', "tree", "Tree", true},
        {L'K', "kernel", "Kernel threads", true},
        {L'n', "network", "Network only", false},
    };
}

void ProcessView::ingest(const Snapshot &snapshot)
{
    double dt = m_previousTime > 0 ? snapshot.monotonic - m_previousTime : 0;
    double hz = static_cast<double>(snapshot.system.ticksPerSecond > 0 ? snapshot.system.ticksPerSecond : 100);
    std::unordered_map<int, CpuSample> current;
    m_cpu.clear();
    for (const auto &item : snapshot.processes) {
        const Process &p = item.second;
        current[p.pid] = {p.startTicks, p.cpuTicks};
        auto prev = m_previous.find(p.pid);
        if (dt > 0.05 && prev != m_previous.end() && prev->second.startTicks == p.startTicks &&
            p.cpuTicks >= prev->second.cpuTicks)
            m_cpu[p.pid] = static_cast<double>(p.cpuTicks - prev->second.cpuTicks) * 100.0 / (hz * dt);
    }
    m_previous.swap(current);
    m_previousTime = snapshot.monotonic;
}

void ProcessView::buildRows(const Snapshot &snapshot)
{
    std::unordered_set<uint64_t> inetInodes;
    for (const auto &socket : snapshot.sockets) {
        if (socket.inode != 0)
            inetInodes.insert(socket.inode);
    }

    bool showKernel = toggleValue("kernel");
    bool networkOnly = toggleValue("network");
    double hz = static_cast<double>(snapshot.system.ticksPerSecond > 0 ? snapshot.system.ticksPerSecond : 100);

    m_rows.clear();
    m_total = 0;
    m_threads = 0;
    m_running = 0;
    m_zombies = 0;
    m_kernel = 0;
    for (const auto &item : snapshot.processes) {
        const Process &p = item.second;
        ++m_total;
        m_threads += p.threads;
        if (p.state == 'R')
            ++m_running;
        if (p.state == 'Z')
            ++m_zombies;
        if (p.kernelThread)
            ++m_kernel;
        if (p.kernelThread && !showKernel)
            continue;
        int sockets = 0;
        for (const auto &file : p.files) {
            if (file.kind == FileKind::Socket && inetInodes.count(file.inode))
                ++sockets;
        }
        if (networkOnly && sockets == 0)
            continue;

        Row row;
        row.id = static_cast<uint64_t>(p.pid);
        row.parent = static_cast<uint64_t>(p.ppid);
        row.cells.resize(ColCount);
        row.cells[ColPid] = Cell::numberOf(p.pid);
        row.cells[ColPpid] = Cell::numberOf(p.ppid);
        row.cells[ColUser] = Cell::textOf(m_context.users.name(p.uid));
        row.cells[ColState] = Cell::textOf(std::string(1, p.state));
        row.cells[ColNice] = Cell::numberOf(p.nice);
        row.cells[ColThreads] = Cell::numberOf(p.threads);
        auto cpu = m_cpu.find(p.pid);
        if (cpu != m_cpu.end()) {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.1f", cpu->second);
            row.cells[ColCpu] = Cell::numberOf(static_cast<int64_t>(cpu->second * 10.0 + 0.5), buffer);
        }
        row.cells[ColMemory] = Cell::numberOf(static_cast<int64_t>(p.rssBytes), p.rssBytes ? formatBytes(p.rssBytes) : "0");
        std::time_t start = snapshot.system.bootTime + static_cast<std::time_t>(static_cast<double>(p.startTicks) / hz);
        row.cells[ColStart] = Cell::numberOf(static_cast<int64_t>(start), formatStart(start, snapshot.time));
        if (p.filesKnown) {
            row.cells[ColSockets] = sockets ? Cell::numberOf(sockets) : Cell::numberOf(0, "");
            row.cells[ColFiles] = Cell::numberOf(static_cast<int64_t>(p.files.size()));
        } else {
            row.cells[ColSockets] = Cell::textOf("-");
            row.cells[ColFiles] = Cell::textOf("-");
        }
        row.cells[ColName] = Cell::textOf(p.name);
        row.cells[ColCommand] = Cell::textOf(p.label());

        if (p.kernelThread)
            row.style = "proc_kernel";
        else if (p.state == 'R')
            row.style = "proc_running";
        else if (p.state == 'Z')
            row.style = "proc_zombie";
        else if (p.state == 'D')
            row.style = "proc_disk";
        else if (p.state == 'T' || p.state == 't')
            row.style = "proc_stopped";
        m_rows.push_back(std::move(row));
    }
}

int ProcessView::treeColumn() const
{
    return toggleValue("tree") ? static_cast<int>(ColCommand) : -1;
}

std::vector<const Row *> ProcessView::query(const TextFilter &filter, const SortSpec &sort) const
{
    if (!toggleValue("tree"))
        return DataView::query(filter, sort);

    bool ascii = !utf8Locale();
    const std::string branch = ascii ? "|- " : "├─ ";
    const std::string branchCollapsed = ascii ? "|+ " : "├+ ";
    const std::string last = ascii ? "`- " : "└─ ";
    const std::string lastCollapsed = ascii ? "`+ " : "└+ ";
    const std::string pipe = ascii ? "|  " : "│  ";
    const std::string blank = "   ";

    std::unordered_map<uint64_t, const Row *> byId;
    for (const auto &row : m_rows)
        byId[row.id] = &row;

    std::unordered_set<uint64_t> visible;
    std::unordered_set<uint64_t> context;
    for (const auto &row : m_rows) {
        if (filter.matches(row))
            visible.insert(row.id);
    }
    if (!filter.empty()) {
        std::vector<uint64_t> matched(visible.begin(), visible.end());
        for (uint64_t id : matched) {
            uint64_t parent = byId[id]->parent;
            while (parent != 0 && byId.count(parent) && !visible.count(parent)) {
                visible.insert(parent);
                context.insert(parent);
                parent = byId[parent]->parent;
            }
        }
    }

    std::unordered_map<uint64_t, std::vector<const Row *>> children;
    std::vector<const Row *> roots;
    for (const auto &row : m_rows) {
        if (!visible.count(row.id))
            continue;
        if (row.parent != row.id && visible.count(row.parent))
            children[row.parent].push_back(&row);
        else
            roots.push_back(&row);
    }
    sortRows(roots, m_columns, sort);
    for (auto &item : children)
        sortRows(item.second, m_columns, sort);

    m_treeRows.clear();
    m_treeRows.reserve(visible.size());
    std::function<void(const Row *, const std::string &, bool, int)> emit;
    emit = [&](const Row *row, const std::string &base, bool isLast, int depth) {
        auto kids = children.find(row->id);
        bool hasChildren = kids != children.end() && !kids->second.empty();
        bool collapsed = hasChildren && m_collapsed.count(static_cast<int>(row->id));
        Row copy = *row;
        copy.depth = depth;
        if (context.count(row->id)) {
            copy.context = true;
            copy.style = "context";
        }
        if (depth == 0)
            copy.treePrefix = collapsed ? "+ " : "";
        else
            copy.treePrefix = base + (isLast ? (collapsed ? lastCollapsed : last) : (collapsed ? branchCollapsed : branch));
        m_treeRows.push_back(std::move(copy));
        if (!hasChildren || collapsed)
            return;
        std::string next = depth == 0 ? std::string() : base + (isLast ? blank : pipe);
        const auto &list = kids->second;
        for (size_t i = 0; i < list.size(); ++i)
            emit(list[i], next, i + 1 == list.size(), depth + 1);
    };
    for (const Row *root : roots)
        emit(root, std::string(), true, 0);

    std::vector<const Row *> result;
    result.reserve(m_treeRows.size());
    for (const auto &row : m_treeRows)
        result.push_back(&row);
    return result;
}

bool ProcessView::setExpanded(const Row &row, bool expanded)
{
    if (!toggleValue("tree"))
        return false;
    int pid = static_cast<int>(row.id);
    if (expanded)
        return m_collapsed.erase(pid) > 0;
    return m_collapsed.insert(pid).second;
}

void ProcessView::reveal(uint64_t id)
{
    if (!m_snapshot)
        return;
    const Process *p = m_snapshot->process(static_cast<int>(id));
    for (int guard = 0; p && guard < 4096; ++guard) {
        m_collapsed.erase(p->ppid);
        if (p->ppid == p->pid)
            break;
        p = m_snapshot->process(p->ppid);
    }
}

int ProcessView::pidOf(const Row &row) const
{
    return static_cast<int>(row.id);
}

std::string ProcessView::summary() const
{
    std::string text = std::to_string(m_total) + " processes, " + std::to_string(m_threads) + " threads, running " +
                       std::to_string(m_running);
    if (m_zombies > 0)
        text += ", zombie " + std::to_string(m_zombies);
    if (!toggleValue("kernel") && m_kernel > 0)
        text += ", " + std::to_string(m_kernel) + " kernel threads hidden";
    if (toggleValue("network"))
        text += ", network only";
    return text;
}

std::string ProcessView::details(const Row &row) const
{
    if (!m_snapshot)
        return describeColumns(*this, row);
    const Process *p = m_snapshot->process(static_cast<int>(row.id));
    if (!p)
        return describeColumns(*this, row) + "\nThe process has exited.\n";

    double hz = static_cast<double>(m_snapshot->system.ticksPerSecond > 0 ? m_snapshot->system.ticksPerSecond : 100);
    std::time_t start = m_snapshot->system.bootTime + static_cast<std::time_t>(static_cast<double>(p->startTicks) / hz);
    std::string base = "/proc/" + std::to_string(p->pid);
    std::string text;
    text += "PID       " + std::to_string(p->pid) + "\n";
    text += "PPID      " + std::to_string(p->ppid) + "\n";
    text += "User      " + m_context.users.name(p->uid) + " (" + std::to_string(p->uid) + ")\n";
    text += "State     " + processStateName(p->state) + "\n";
    text += "Threads   " + std::to_string(p->threads) + "\n";
    text += "Nice      " + std::to_string(p->nice) + "\n";
    text += "RSS       " + formatBytes(p->rssBytes) + "\n";
    text += "CPU time  " + formatDuration(static_cast<uint64_t>(static_cast<double>(p->cpuTicks) / hz)) + "\n";
    text += "Started   " + formatTime(start, "%Y-%m-%d %H:%M:%S") + "\n";
    text += "Name      " + p->name + "\n";
    text += "Command   " + p->label() + "\n";
    std::string exe = readLink(base + "/exe");
    std::string cwd = readLink(base + "/cwd");
    if (!exe.empty())
        text += "Exe       " + exe + "\n";
    if (!cwd.empty())
        text += "Cwd       " + cwd + "\n";

    if (!p->filesKnown) {
        text += "\nOpen files are unknown: press F2 to read processes of all users.\n";
        return text;
    }
    text += "Open fds  " + std::to_string(p->files.size()) + "\n";

    std::unordered_map<uint64_t, const InetSocket *> inet;
    for (const auto &socket : m_snapshot->sockets)
        inet[socket.inode] = &socket;
    std::string sockets;
    for (const auto &file : p->files) {
        if (file.kind != FileKind::Socket)
            continue;
        auto it = inet.find(file.inode);
        if (it != inet.end())
            sockets += "  fd " + std::to_string(file.fd) + "  " + socketText(*it->second) + "\n";
    }
    if (!sockets.empty())
        text += "\nNetwork sockets:\n" + sockets;
    return text;
}

}
