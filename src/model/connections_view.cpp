#include "model/connections_view.h"

#include "core/text.h"
#include "enrich/resolver.h"
#include "enrich/services.h"
#include "enrich/users.h"

#include <algorithm>
#include <cstddef>
#include <map>

namespace tcpview {

namespace {

const size_t kShortRows = 1000;

}

ConnectionsView::ConnectionsView(ViewContext &context)
    : DataView(context)
{
    m_columns = {
        {"protocol", "Protocol", ColumnType::Text, 8, true, false},
        {"local_host", "Local Host", ColumnType::Text, 32, false, false},
        {"local_address", "Local Address", ColumnType::Text, 39, true, false},
        {"local_port", "Local Port", ColumnType::Number, 24, true, false},
        {"state", "State", ColumnType::Text, 12, true, false},
        {"remote_host", "Remote Host", ColumnType::Text, 40, true, false},
        {"remote_address", "Remote Address", ColumnType::Text, 39, true, false},
        {"remote_port", "Remote Port", ColumnType::Number, 24, true, false},
        {"user", "User", ColumnType::Text, 16, true, false},
        {"inode", "Inode", ColumnType::Number, 12, false, true},
        {"rx_queue", "RX Queue", ColumnType::Number, 10, false, true},
        {"tx_queue", "TX Queue", ColumnType::Number, 10, false, true},
        {"time", "Time", ColumnType::Number, 17, true, false},
        {"pid", "PID", ColumnType::Number, 8, true, true},
        {"process", "Process", ColumnType::Text, 0, true, false},
    };
    m_toggles = {
        {L'r', "record", "Record", false},
    };
}

std::string ConnectionsView::lookupHost(const std::string &address)
{
    std::string host;
    if (m_context.resolver.lookup(address, host))
        return host;
    return std::string();
}

void ConnectionsView::ingest(const Snapshot &snapshot)
{
    if (!m_sampled) {
        diffSockets(snapshot.sockets, snapshot.time, snapshot);
        return;
    }
    for (auto &item : m_items) {
        Tracked &t = item.second;
        if (t.removed || t.pid != 0 || t.socket.inode == 0)
            continue;
        assignOwner(t, snapshot);
        if (t.pid != 0 && t.loggedWithoutPid && m_eventLog)
            logEvent(snapshot.time, "owner", t);
        if (t.pid != 0)
            t.loggedWithoutPid = false;
    }
}

void ConnectionsView::ingestSample(const NetSample &sample)
{
    if (sample.gap)
        logMarker(sample.time, "gap");
    if (sample.eventsLost)
        logMarker(sample.time, "lost");
    size_t mark = m_events.size();
    static const Snapshot empty;
    diffSockets(sample.sockets, sample.time, m_snapshot ? *m_snapshot : empty);
    std::vector<ConnectionEvent> shortEvents;
    for (const auto &destroyed : sample.destroyed)
        mergeDestroyed(destroyed, sample, shortEvents);
    if (!shortEvents.empty())
        m_events.insert(m_events.begin() + static_cast<std::ptrdiff_t>(mark),
                        std::make_move_iterator(shortEvents.begin()), std::make_move_iterator(shortEvents.end()));
}

void ConnectionsView::mergeDestroyed(const DestroyedSocket &destroyed, const NetSample &sample,
                                     std::vector<ConnectionEvent> &out)
{
    if (destroyed.socket.localPort == 0)
        return;
    std::string key = destroyed.socket.key();
    auto it = m_items.find(key);
    if (it != m_items.end()) {
        Tracked &t = it->second;
        if (!t.removed)
            return;
        if (!t.destroySeen && t.removedGeneration + 1 >= m_generation) {
            t.destroySeen = true;
            return;
        }
    }
    double age = std::max(0.0, sample.monotonic - destroyed.monotonic);
    std::time_t when = sample.time - static_cast<std::time_t>(age);
    Tracked tracked;
    tracked.id = m_nextId++;
    tracked.socket = destroyed.socket;
    tracked.socket.state = StateClosed;
    tracked.socket.uid = 0;
    tracked.firstSeen = when;
    tracked.lastSeen = sample.time;
    tracked.generation = m_generation;
    tracked.removedGeneration = m_generation;
    tracked.destroySeen = true;
    tracked.transient = true;
    if (m_eventLog) {
        ConnectionEvent event;
        event.time = when;
        event.kind = "short";
        event.row = makeRow(tracked);
        out.push_back(std::move(event));
    }
    tracked.removed = true;
    std::string shortKey = key + "#" + std::to_string(tracked.id);
    m_idToKey[tracked.id] = shortKey;
    m_shortIds.push_back(tracked.id);
    m_items.emplace(shortKey, std::move(tracked));
    while (m_shortIds.size() > kShortRows) {
        auto oldest = m_idToKey.find(m_shortIds.front());
        if (oldest != m_idToKey.end()) {
            m_items.erase(oldest->second);
            m_idToKey.erase(oldest);
        }
        m_shortIds.pop_front();
    }
}

void ConnectionsView::setSampled(bool sampled)
{
    m_sampled = sampled;
}

void ConnectionsView::assignOwner(Tracked &t, const Snapshot &owners)
{
    auto it = owners.socketOwners.find(t.socket.inode);
    if (t.socket.inode == 0 || it == owners.socketOwners.end() || it->second.empty())
        return;
    t.owners = it->second;
    t.pid = t.owners.front();
    if (const Process *process = owners.process(t.pid))
        t.process = process->label();
}

void ConnectionsView::diffSockets(const std::vector<InetSocket> &sockets, std::time_t now, const Snapshot &owners)
{
    ++m_generation;
    for (const auto &socket : sockets) {
        std::string key = socket.key();
        auto it = m_items.find(key);
        const char *event = nullptr;
        if (it != m_items.end() && !it->second.removed && it->second.socket.inode != 0 && socket.inode != 0 &&
            it->second.socket.inode != socket.inode) {
            Tracked old = std::move(it->second);
            m_items.erase(it);
            if (m_eventLog)
                logEvent(now, "close", old);
            old.removed = true;
            old.removedGeneration = m_generation;
            old.destroySeen = false;
            old.lastSeen = now;
            std::string oldKey = key + "#" + std::to_string(old.id);
            m_idToKey[old.id] = oldKey;
            m_items.emplace(oldKey, std::move(old));
            it = m_items.end();
        }
        if (it == m_items.end()) {
            Tracked tracked;
            tracked.id = m_nextId++;
            tracked.socket = socket;
            tracked.firstSeen = now;
            m_idToKey.emplace(tracked.id, key);
            it = m_items.emplace(key, std::move(tracked)).first;
            event = m_generation == 1 ? "present" : "open";
        }
        Tracked &t = it->second;
        if (!event) {
            if (t.removed)
                event = "open";
            else if (t.socket.state != socket.state)
                event = "state";
        }
        if (t.socket.inode != socket.inode && socket.inode != 0) {
            t.pid = 0;
            t.owners.clear();
            t.process.clear();
        }
        t.socket = socket;
        t.lastSeen = now;
        t.generation = m_generation;
        t.removed = false;
        assignOwner(t, owners);
        if (!event && t.loggedWithoutPid && t.pid != 0)
            event = "owner";
        if (t.pid != 0)
            t.loggedWithoutPid = false;
        if (event && m_eventLog) {
            logEvent(now, event, t);
            if (m_sampled && t.pid == 0 && t.socket.inode != 0)
                t.loggedWithoutPid = true;
        }
    }

    bool record = toggleValue("record");
    for (auto it = m_items.begin(); it != m_items.end();) {
        Tracked &t = it->second;
        if (t.generation != m_generation) {
            if (!t.removed) {
                if (m_eventLog)
                    logEvent(now, "close", t);
                t.removedGeneration = m_generation;
                t.destroySeen = false;
            }
            t.removed = true;
            if ((!record || t.transient) && now - t.lastSeen > m_context.removeTimeoutSec) {
                m_idToKey.erase(t.id);
                it = m_items.erase(it);
                continue;
            }
        }
        ++it;
    }
}

void ConnectionsView::buildRows(const Snapshot &)
{
    m_rows.clear();
    m_rows.reserve(m_items.size());
    for (auto &item : m_items)
        m_rows.push_back(makeRow(item.second));
}

Row ConnectionsView::makeRow(Tracked &t)
{
    const InetSocket &s = t.socket;
    if (m_context.resolver.enabled() && !t.transient) {
        if (t.localHost.empty())
            t.localHost = lookupHost(s.localAddress);
        if (t.remoteHost.empty())
            t.remoteHost = lookupHost(s.remoteAddress);
    }
    bool tcp = isTcp(s.protocol);
    unsigned int state = t.removed ? static_cast<unsigned int>(StateRemoved) : s.state;
    Row row;
    row.id = t.id;
    row.style = stateKey(state);
    row.cells.resize(ColCount);
    row.cells[ColProtocol] = Cell::textOf(protocolName(s.protocol));
    row.cells[ColLocalHost] = Cell::textOf(t.localHost);
    row.cells[ColLocalAddress] = Cell::textOf(s.localAddress);
    row.cells[ColLocalPort] = Cell::numberOf(s.localPort, m_context.services.format(s.localPort, tcp));
    row.cells[ColState] = Cell::textOf(stateName(state));
    row.cells[ColRemoteHost] = Cell::textOf(t.remoteHost);
    row.cells[ColRemoteAddress] = Cell::textOf(s.remoteAddress);
    row.cells[ColRemotePort] = Cell::numberOf(s.remotePort, m_context.services.format(s.remotePort, tcp));
    row.cells[ColUser] = Cell::textOf(t.transient ? std::string() : m_context.users.name(s.uid));
    row.cells[ColInode] = Cell::numberOf(static_cast<int64_t>(s.inode));
    row.cells[ColRxQueue] = Cell::numberOf(static_cast<int64_t>(s.rxQueue));
    row.cells[ColTxQueue] = Cell::numberOf(static_cast<int64_t>(s.txQueue));
    row.cells[ColTime] = Cell::numberOf(static_cast<int64_t>(t.firstSeen), formatTime(t.firstSeen, "%y-%m-%d %H:%M:%S"));
    row.cells[ColPid] = t.pid > 0 ? Cell::numberOf(t.pid) : Cell();
    row.cells[ColProcess] = Cell::textOf(t.process);
    return row;
}

void ConnectionsView::logEvent(std::time_t time, const char *kind, Tracked &t)
{
    ConnectionEvent event;
    event.time = time;
    event.kind = kind;
    event.row = makeRow(t);
    m_events.push_back(std::move(event));
}

void ConnectionsView::logMarker(std::time_t time, const char *kind)
{
    if (!m_eventLog)
        return;
    ConnectionEvent event;
    event.time = time;
    event.kind = kind;
    m_events.push_back(std::move(event));
}

void ConnectionsView::setEventLog(bool enabled)
{
    m_eventLog = enabled;
    m_events.clear();
}

std::vector<ConnectionEvent> ConnectionsView::currentConnections()
{
    std::vector<ConnectionEvent> events;
    std::time_t now = m_snapshot ? m_snapshot->time : std::time(nullptr);
    for (auto &item : m_items) {
        if (item.second.removed)
            continue;
        ConnectionEvent event;
        event.time = now;
        event.kind = "present";
        event.row = makeRow(item.second);
        events.push_back(std::move(event));
    }
    std::sort(events.begin(), events.end(),
              [](const ConnectionEvent &a, const ConnectionEvent &b) { return a.row.id < b.row.id; });
    return events;
}

std::vector<ConnectionEvent> ConnectionsView::takeEvents()
{
    std::vector<ConnectionEvent> events;
    events.swap(m_events);
    return events;
}

bool ConnectionsView::refreshLookups()
{
    if (!m_context.resolver.enabled())
        return false;
    bool changed = false;
    for (auto &item : m_items) {
        Tracked &t = item.second;
        if (t.transient)
            continue;
        if (t.localHost.empty()) {
            t.localHost = lookupHost(t.socket.localAddress);
            changed = changed || !t.localHost.empty();
        }
        if (t.remoteHost.empty()) {
            t.remoteHost = lookupHost(t.socket.remoteAddress);
            changed = changed || !t.remoteHost.empty();
        }
    }
    if (changed)
        rebuild();
    return changed;
}

bool ConnectionsView::lookupsPending() const
{
    if (!m_context.resolver.enabled())
        return false;
    for (const auto &item : m_items) {
        if (!item.second.transient && (item.second.localHost.empty() || item.second.remoteHost.empty()))
            return true;
    }
    return false;
}

const ConnectionsView::Tracked *ConnectionsView::findTracked(uint64_t id) const
{
    auto key = m_idToKey.find(id);
    if (key == m_idToKey.end())
        return nullptr;
    auto it = m_items.find(key->second);
    return it == m_items.end() ? nullptr : &it->second;
}

int ConnectionsView::pidOf(const Row &row) const
{
    const Tracked *t = findTracked(row.id);
    return t ? t->pid : 0;
}

std::string ConnectionsView::remoteAddressOf(const Row &row) const
{
    const Tracked *t = findTracked(row.id);
    return t ? t->socket.remoteAddress : std::string();
}

std::string ConnectionsView::summary() const
{
    std::map<std::string, int> protocols;
    int listen = 0;
    int established = 0;
    int removed = 0;
    for (const auto &item : m_items) {
        const Tracked &t = item.second;
        ++protocols[protocolName(t.socket.protocol)];
        if (t.removed)
            ++removed;
        else if (t.socket.state == StateListen)
            ++listen;
        else if (t.socket.state == StateEstablished)
            ++established;
    }
    std::string text = std::to_string(m_items.size()) + " sockets";
    std::string parts;
    for (const auto &item : protocols)
        parts += (parts.empty() ? "" : " ") + item.first + ":" + std::to_string(item.second);
    if (!parts.empty())
        text += " (" + parts + ")";
    text += ", listen " + std::to_string(listen) + ", established " + std::to_string(established);
    if (removed > 0)
        text += ", removed " + std::to_string(removed);
    return text;
}

std::string ConnectionsView::details(const Row &row) const
{
    std::string text = describeColumns(*this, row);
    const Tracked *t = findTracked(row.id);
    if (!t)
        return text;
    if (t->owners.size() > 1) {
        text += "\nShared by processes:\n";
        for (int pid : t->owners) {
            const Process *process = m_snapshot ? m_snapshot->process(pid) : nullptr;
            text += "  " + std::to_string(pid) + "  " + (process ? process->label() : std::string()) + "\n";
        }
    }
    if (t->pid == 0 && m_snapshot && !m_snapshot->privileged)
        text += "\nThe owning process is unknown: press F2 to read processes of all users.\n";
    return text;
}

}
