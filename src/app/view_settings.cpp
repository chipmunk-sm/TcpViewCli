#include "app/view_settings.h"

namespace tcpview {

SortSpec applyViewSettings(DataView &view, const ViewSettings &settings)
{
    SortSpec sort;
    sort.column = view.defaultSortColumn();
    if (settings.hasSort)
        sort.column = settings.sortColumn.empty() ? -1 : columnIndex(view.columns(), settings.sortColumn);
    sort.descending = settings.descending;

    if (!settings.columns.empty()) {
        bool any = false;
        for (const auto &key : settings.columns)
            any = any || columnIndex(view.columns(), key) >= 0;
        if (any) {
            for (auto &column : view.columns())
                column.visible = false;
            for (const auto &key : settings.columns) {
                int index = columnIndex(view.columns(), key);
                if (index >= 0)
                    view.columns()[static_cast<size_t>(index)].visible = true;
            }
        }
    }
    for (const auto &item : settings.toggles)
        view.setToggle(item.first, item.second);
    return sort;
}

ViewSettings captureViewSettings(const DataView &view, const SortSpec &sort)
{
    ViewSettings settings;
    settings.hasSort = true;
    if (sort.column >= 0 && sort.column < static_cast<int>(view.columns().size()))
        settings.sortColumn = view.columns()[static_cast<size_t>(sort.column)].key;
    settings.descending = sort.descending;
    for (const auto &column : view.columns()) {
        if (column.visible)
            settings.columns.push_back(column.key);
    }
    for (const auto &toggle : view.toggles())
        settings.toggles[toggle.id] = toggle.value;
    return settings;
}

}
