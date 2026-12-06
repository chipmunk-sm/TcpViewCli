#include "ui/table_widget.h"

#include "core/text.h"
#include "ui/terminal.h"
#include "ui/theme.h"

#include <algorithm>

namespace tcpview {

namespace {

std::wstring sortMark(bool descending)
{
    if (utf8Locale())
        return descending ? L"▼" : L"▲";
    return descending ? L"v" : L"^";
}

}

void TableWidget::setRows(const DataView &view, std::vector<const Row *> rows, const SortSpec &sort)
{
    m_view = &view;
    m_rows = std::move(rows);
    m_sort = sort;
    m_tree = view.treeColumn();
    layout();
    clamp();
}

void TableWidget::layout()
{
    const auto &columns = m_view->columns();
    m_visible.clear();
    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].visible)
            m_visible.push_back(static_cast<int>(i));
    }
    m_widths.assign(columns.size(), 0);
    m_starts.assign(columns.size(), 0);
    int x = 0;
    for (size_t v = 0; v < m_visible.size(); ++v) {
        int col = m_visible[v];
        const Column &column = columns[static_cast<size_t>(col)];
        int title = displayWidth(column.title) + 1;
        int width = title;
        for (const Row *row : m_rows)
            width = std::max(width, displayWidth(cellText(*row, col, m_tree)));
        bool lastColumn = v + 1 == m_visible.size();
        if (column.maxWidth > 0 && !lastColumn)
            width = std::min(width, std::max(column.maxWidth, title));
        m_widths[static_cast<size_t>(col)] = width;
        m_starts[static_cast<size_t>(col)] = x;
        x += width + (lastColumn ? 0 : 1);
    }
    m_lineWidth = x;
}

void TableWidget::clamp()
{
    if (m_rows.empty()) {
        m_index = 0;
        m_top = 0;
        return;
    }
    if (m_hasSelection) {
        for (size_t i = 0; i < m_rows.size(); ++i) {
            if (m_rows[i]->id == m_selectedId) {
                m_index = static_cast<int>(i);
                break;
            }
        }
    }
    int count = static_cast<int>(m_rows.size());
    m_index = std::max(0, std::min(m_index, count - 1));
    m_selectedId = m_rows[static_cast<size_t>(m_index)]->id;
    m_hasSelection = true;
    if (m_index < m_top)
        m_top = m_index;
    if (m_index >= m_top + m_pageHeight)
        m_top = m_index - m_pageHeight + 1;
    m_top = std::max(0, std::min(m_top, std::max(0, count - m_pageHeight)));
    m_hscroll = std::max(0, std::min(m_hscroll, std::max(0, m_lineWidth - m_screenWidth)));
}

const Row *TableWidget::selected() const
{
    if (m_rows.empty() || m_index < 0 || m_index >= static_cast<int>(m_rows.size()))
        return nullptr;
    return m_rows[static_cast<size_t>(m_index)];
}

void TableWidget::move(int delta)
{
    selectIndex(m_index + delta);
}

void TableWidget::page(int direction)
{
    move(direction * std::max(1, m_pageHeight - 1));
}

void TableWidget::home()
{
    selectIndex(0);
}

void TableWidget::end()
{
    selectIndex(static_cast<int>(m_rows.size()) - 1);
}

void TableWidget::selectIndex(int index)
{
    if (m_rows.empty())
        return;
    m_index = std::max(0, std::min(index, static_cast<int>(m_rows.size()) - 1));
    m_selectedId = m_rows[static_cast<size_t>(m_index)]->id;
    m_hasSelection = true;
    clamp();
}

void TableWidget::selectId(uint64_t id)
{
    m_selectedId = id;
    m_hasSelection = true;
    clamp();
}

void TableWidget::scrollHorizontal(int delta)
{
    m_hscroll = std::max(0, std::min(m_hscroll + delta, std::max(0, m_lineWidth - m_screenWidth)));
}

int TableWidget::rowAt(int screenY) const
{
    if (!isBody(screenY))
        return -1;
    int index = m_top + screenY - m_y - 1;
    return index < static_cast<int>(m_rows.size()) ? index : -1;
}

int TableWidget::columnAt(int screenX) const
{
    int x = screenX + m_hscroll;
    for (int col : m_visible) {
        int start = m_starts[static_cast<size_t>(col)];
        if (x >= start && x <= start + m_widths[static_cast<size_t>(col)])
            return col;
    }
    return -1;
}

std::wstring TableWidget::headerLine() const
{
    const auto &columns = m_view->columns();
    std::wstring line;
    for (size_t v = 0; v < m_visible.size(); ++v) {
        int col = m_visible[v];
        const Column &column = columns[static_cast<size_t>(col)];
        int width = m_widths[static_cast<size_t>(col)];
        std::wstring title = widen(column.title);
        if (col == m_sort.column)
            title += sortMark(m_sort.descending);
        int pad = width - displayWidth(title);
        if (column.rightAlign && pad > 0)
            line += std::wstring(static_cast<size_t>(pad), L' ') + sliceColumns(title, 0, width, false);
        else
            line += sliceColumns(title, 0, width, true);
        if (v + 1 < m_visible.size())
            line += L' ';
    }
    return line;
}

std::wstring TableWidget::lineFor(const Row *row) const
{
    const auto &columns = m_view->columns();
    std::wstring line;
    for (size_t v = 0; v < m_visible.size(); ++v) {
        int col = m_visible[v];
        int width = m_widths[static_cast<size_t>(col)];
        std::wstring text = widen(cellText(*row, col, m_tree));
        int textWidth = displayWidth(text);
        if (columns[static_cast<size_t>(col)].rightAlign && textWidth < width)
            line += std::wstring(static_cast<size_t>(width - textWidth), L' ') + text;
        else
            line += sliceColumns(text, 0, width, true);
        if (v + 1 < m_visible.size())
            line += L' ';
    }
    return line;
}

void TableWidget::draw(Terminal &terminal, const Theme &theme, int y, int height, int width)
{
    if (!m_view || height < 1)
        return;
    m_y = y;
    m_screenWidth = width;
    m_pageHeight = std::max(1, height - 1);
    clamp();

    terminal.put(y, 0, sliceColumns(headerLine(), m_hscroll, width, true), width, theme.style("header"));
    if (m_sort.column >= 0 && m_sort.column < static_cast<int>(m_widths.size()) && m_widths[static_cast<size_t>(m_sort.column)] > 0) {
        int start = m_starts[static_cast<size_t>(m_sort.column)] - m_hscroll;
        int colWidth = m_widths[static_cast<size_t>(m_sort.column)];
        std::wstring header = headerLine();
        int from = std::max(0, start);
        int to = std::min(width, start + colWidth);
        if (to > from)
            terminal.put(y, from, sliceColumns(header, from + m_hscroll, to - from, true), to - from,
                         theme.style("header_sort"));
    }

    int selectedStyle = theme.style("selected");
    for (int i = 0; i < m_pageHeight; ++i) {
        size_t index = static_cast<size_t>(m_top + i);
        if (index >= m_rows.size())
            break;
        const Row *row = m_rows[index];
        int style = static_cast<int>(index) == m_index ? selectedStyle : theme.style(row->style);
        terminal.put(y + 1 + i, 0, sliceColumns(lineFor(row), m_hscroll, width, true), width, style);
    }
}

}
