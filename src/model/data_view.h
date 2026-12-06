#pragma once

#include "collect/types.h"
#include "model/table.h"

#include <memory>
#include <string>
#include <vector>

namespace tcpview {

class Resolver;
class ServiceNames;
class UserNames;

struct ViewContext {
    const ServiceNames &services;
    Resolver &resolver;
    UserNames &users;
    int removeTimeoutSec = 10;
};

struct ViewToggle {
    wchar_t key = 0;
    std::string id;
    std::string label;
    bool value = false;
};

class DataView {
public:
    explicit DataView(ViewContext &context);
    virtual ~DataView() = default;

    virtual const char *id() const = 0;
    virtual const char *title() const = 0;
    virtual std::string summary() const = 0;

    void update(std::shared_ptr<const Snapshot> snapshot);
    void rebuild();
    bool hasData() const { return m_snapshot != nullptr; }
    const Snapshot *snapshot() const { return m_snapshot.get(); }

    virtual bool needsEverySnapshot() const { return true; }
    virtual bool refreshLookups() { return false; }
    virtual bool lookupsPending() const { return false; }
    virtual std::vector<const Row *> query(const TextFilter &filter, const SortSpec &sort) const;
    virtual std::string details(const Row &row) const;
    virtual int pidOf(const Row &row) const;
    virtual int treeColumn() const { return -1; }
    virtual bool setExpanded(const Row &row, bool expanded);
    virtual void reveal(uint64_t id);
    virtual std::string inspectLabel() const { return std::string(); }
    virtual int defaultSortColumn() const { return -1; }

    std::vector<Column> &columns() { return m_columns; }
    const std::vector<Column> &columns() const { return m_columns; }
    std::vector<ViewToggle> &toggles() { return m_toggles; }
    const std::vector<ViewToggle> &toggles() const { return m_toggles; }
    bool toggleValue(const std::string &id) const;
    void setToggle(const std::string &id, bool value);

protected:
    virtual void ingest(const Snapshot &snapshot);
    virtual void buildRows(const Snapshot &snapshot) = 0;

    ViewContext &m_context;
    std::shared_ptr<const Snapshot> m_snapshot;
    std::vector<Column> m_columns;
    std::vector<Row> m_rows;
    std::vector<ViewToggle> m_toggles;
};

std::string describeColumns(const DataView &view, const Row &row);

}
