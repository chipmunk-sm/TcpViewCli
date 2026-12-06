#pragma once

#include "model/data_view.h"

#include <set>
#include <unordered_map>

namespace tcpview {

class ProcessView : public DataView {
public:
    enum Columns {
        ColPid,
        ColPpid,
        ColUser,
        ColState,
        ColNice,
        ColThreads,
        ColCpu,
        ColMemory,
        ColStart,
        ColSockets,
        ColFiles,
        ColName,
        ColCommand,
        ColCount
    };

    explicit ProcessView(ViewContext &context);

    const char *id() const override { return "processes"; }
    const char *title() const override { return "Processes"; }
    std::string summary() const override;
    std::vector<const Row *> query(const TextFilter &filter, const SortSpec &sort) const override;
    std::string details(const Row &row) const override;
    int pidOf(const Row &row) const override;
    int treeColumn() const override;
    bool setExpanded(const Row &row, bool expanded) override;
    void reveal(uint64_t id) override;
    std::string inspectLabel() const override { return "Files"; }
    int defaultSortColumn() const override { return ColPid; }

protected:
    void ingest(const Snapshot &snapshot) override;
    void buildRows(const Snapshot &snapshot) override;

private:
    struct CpuSample {
        uint64_t startTicks = 0;
        uint64_t cpuTicks = 0;
    };

    std::unordered_map<int, CpuSample> m_previous;
    std::unordered_map<int, double> m_cpu;
    double m_previousTime = 0;
    std::set<int> m_collapsed;
    mutable std::vector<Row> m_treeRows;
    int m_total = 0;
    int m_threads = 0;
    int m_running = 0;
    int m_zombies = 0;
    int m_kernel = 0;
};

std::string processStateName(char state);

}
