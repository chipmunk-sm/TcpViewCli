#pragma once

#include "model/data_view.h"

#include <ctime>
#include <deque>
#include <unordered_map>

namespace tcpview {

struct ConnectionEvent {
    std::time_t time = 0;
    std::string kind;
    Row row;
};

class ConnectionsView : public DataView {
public:
    enum Columns {
        ColProtocol,
        ColLocalHost,
        ColLocalAddress,
        ColLocalPort,
        ColState,
        ColRemoteHost,
        ColRemoteAddress,
        ColRemotePort,
        ColUser,
        ColInode,
        ColRxQueue,
        ColTxQueue,
        ColTime,
        ColPid,
        ColProcess,
        ColCount
    };

    explicit ConnectionsView(ViewContext &context);

    const char *id() const override { return "connections"; }
    const char *title() const override { return "Connections"; }
    std::string summary() const override;
    bool refreshLookups() override;
    bool lookupsPending() const override;
    std::string details(const Row &row) const override;
    int pidOf(const Row &row) const override;
    std::string inspectLabel() const override { return "Whois"; }

    std::string remoteAddressOf(const Row &row) const;

    void setEventLog(bool enabled);
    bool eventLog() const { return m_eventLog; }
    std::vector<ConnectionEvent> currentConnections();
    std::vector<ConnectionEvent> takeEvents();
    void logMarker(std::time_t time, const char *kind);
    void ingestSample(const NetSample &sample);
    void setSampled(bool sampled);
    bool sampled() const { return m_sampled; }

protected:
    void ingest(const Snapshot &snapshot) override;
    void buildRows(const Snapshot &snapshot) override;

private:
    struct Tracked {
        uint64_t id = 0;
        InetSocket socket;
        std::time_t firstSeen = 0;
        std::time_t lastSeen = 0;
        uint64_t generation = 0;
        bool removed = false;
        int pid = 0;
        std::vector<int> owners;
        std::string process;
        std::string localHost;
        std::string remoteHost;
        bool loggedWithoutPid = false;
        uint64_t removedGeneration = 0;
        bool destroySeen = false;
        bool transient = false;
    };

    const Tracked *findTracked(uint64_t id) const;
    std::string lookupHost(const std::string &address);
    Row makeRow(Tracked &t);
    void logEvent(std::time_t time, const char *kind, Tracked &t);
    void assignOwner(Tracked &t, const Snapshot &owners);
    void mergeDestroyed(const DestroyedSocket &destroyed, const NetSample &sample, std::vector<ConnectionEvent> &out);
    void diffSockets(const std::vector<InetSocket> &sockets, std::time_t now, const Snapshot &owners);

    std::unordered_map<std::string, Tracked> m_items;
    std::unordered_map<uint64_t, std::string> m_idToKey;
    uint64_t m_nextId = 1;
    uint64_t m_generation = 0;
    bool m_eventLog = false;
    bool m_sampled = false;
    std::vector<ConnectionEvent> m_events;
    std::deque<uint64_t> m_shortIds;
};

}
