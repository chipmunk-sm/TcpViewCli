#include "model/table.h"

#include "core/text.h"

#include <algorithm>

namespace tcpview {

Cell Cell::textOf(std::string value)
{
    Cell cell;
    cell.text = std::move(value);
    return cell;
}

Cell Cell::numberOf(int64_t value)
{
    return numberOf(value, std::to_string(value));
}

Cell Cell::numberOf(int64_t value, std::string display)
{
    Cell cell;
    cell.text = std::move(display);
    cell.number = value;
    cell.hasNumber = true;
    return cell;
}

void TextFilter::set(const std::string &text)
{
    m_text = text;
    m_lower = toLower(text);
    m_regex = false;
    if (text.empty())
        return;
    try {
        m_pattern = std::regex(text, std::regex::ECMAScript | std::regex::icase | std::regex::optimize);
        m_regex = true;
    } catch (const std::regex_error &) {
        m_regex = false;
    }
}

bool TextFilter::matches(const Row &row) const
{
    if (m_text.empty())
        return true;
    for (const auto &cell : row.cells) {
        if (m_regex) {
            if (std::regex_search(cell.text, m_pattern))
                return true;
        } else if (toLower(cell.text).find(m_lower) != std::string::npos) {
            return true;
        }
    }
    return false;
}

int columnIndex(const std::vector<Column> &columns, const std::string &key)
{
    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].key == key)
            return static_cast<int>(i);
    }
    return -1;
}

int compareCells(const Column &column, const Cell &a, const Cell &b)
{
    if (column.type == ColumnType::Number) {
        if (a.hasNumber != b.hasNumber)
            return a.hasNumber ? -1 : 1;
        if (a.number != b.number)
            return a.number < b.number ? -1 : 1;
        return 0;
    }
    if (a.text.empty() != b.text.empty())
        return a.text.empty() ? 1 : -1;
    return a.text.compare(b.text);
}

void sortRows(std::vector<const Row *> &rows, const std::vector<Column> &columns, const SortSpec &sort)
{
    int column = sort.column;
    bool valid = column >= 0 && column < static_cast<int>(columns.size());
    std::stable_sort(rows.begin(), rows.end(), [&](const Row *a, const Row *b) {
        if (valid) {
            size_t c = static_cast<size_t>(column);
            if (c < a->cells.size() && c < b->cells.size()) {
                int r = compareCells(columns[c], a->cells[c], b->cells[c]);
                if (r != 0)
                    return sort.descending ? r > 0 : r < 0;
            }
            return a->id < b->id;
        }
        return sort.descending ? a->id > b->id : a->id < b->id;
    });
}

std::vector<const Row *> filterAndSort(const std::vector<Row> &rows, const std::vector<Column> &columns,
                                       const TextFilter &filter, const SortSpec &sort)
{
    std::vector<const Row *> result;
    result.reserve(rows.size());
    for (const auto &row : rows) {
        if (filter.matches(row))
            result.push_back(&row);
    }
    sortRows(result, columns, sort);
    return result;
}

std::string cellText(const Row &row, int column, int treeColumn)
{
    if (column < 0 || column >= static_cast<int>(row.cells.size()))
        return std::string();
    if (column == treeColumn && !row.treePrefix.empty())
        return row.treePrefix + row.cells[static_cast<size_t>(column)].text;
    return row.cells[static_cast<size_t>(column)].text;
}

}
