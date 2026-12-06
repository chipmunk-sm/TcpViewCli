#include "model/data_view.h"

#include <algorithm>

namespace tcpview {

DataView::DataView(ViewContext &context)
    : m_context(context)
{
}

void DataView::update(std::shared_ptr<const Snapshot> snapshot)
{
    if (!snapshot)
        return;
    m_snapshot = std::move(snapshot);
    ingest(*m_snapshot);
    buildRows(*m_snapshot);
}

void DataView::rebuild()
{
    if (m_snapshot)
        buildRows(*m_snapshot);
}

void DataView::ingest(const Snapshot &)
{
}

std::vector<const Row *> DataView::query(const TextFilter &filter, const SortSpec &sort) const
{
    return filterAndSort(m_rows, m_columns, filter, sort);
}

std::string DataView::details(const Row &row) const
{
    return describeColumns(*this, row);
}

int DataView::pidOf(const Row &) const
{
    return 0;
}

bool DataView::setExpanded(const Row &, bool)
{
    return false;
}

void DataView::reveal(uint64_t)
{
}

bool DataView::toggleValue(const std::string &id) const
{
    for (const auto &toggle : m_toggles) {
        if (toggle.id == id)
            return toggle.value;
    }
    return false;
}

void DataView::setToggle(const std::string &id, bool value)
{
    for (auto &toggle : m_toggles) {
        if (toggle.id == id)
            toggle.value = value;
    }
}

std::string describeColumns(const DataView &view, const Row &row)
{
    const auto &columns = view.columns();
    size_t width = 0;
    for (const auto &column : columns)
        width = std::max(width, column.title.size());
    std::string text;
    for (size_t i = 0; i < columns.size() && i < row.cells.size(); ++i) {
        std::string title = columns[i].title;
        title.append(width - title.size(), ' ');
        text += title + "  " + row.cells[i].text + "\n";
    }
    return text;
}

}
