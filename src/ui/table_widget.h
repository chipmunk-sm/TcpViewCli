#pragma once

#include "model/data_view.h"

#include <string>
#include <vector>

namespace tcpview {

class Terminal;
class Theme;

class TableWidget {
public:
    void setRows(const DataView &view, std::vector<const Row *> rows, const SortSpec &sort);
    void draw(Terminal &terminal, const Theme &theme, int y, int height, int width);

    const std::vector<const Row *> &rows() const { return m_rows; }
    const Row *selected() const;
    void move(int delta);
    void page(int direction);
    void home();
    void end();
    void scrollHorizontal(int delta);
    void selectId(uint64_t id);
    int rowAt(int screenY) const;
    void selectIndex(int index);
    int selectedIndex() const { return m_index; }
    int columnAt(int screenX) const;
    bool isHeader(int screenY) const { return screenY == m_y; }
    bool isBody(int screenY) const { return screenY > m_y && screenY <= m_y + m_pageHeight; }

private:
    void layout();
    void clamp();
    std::wstring lineFor(const Row *row) const;
    std::wstring headerLine() const;

    const DataView *m_view = nullptr;
    std::vector<const Row *> m_rows;
    SortSpec m_sort;
    int m_tree = -1;
    std::vector<int> m_visible;
    std::vector<int> m_widths;
    std::vector<int> m_starts;
    int m_lineWidth = 0;
    uint64_t m_selectedId = 0;
    bool m_hasSelection = false;
    int m_index = 0;
    int m_top = 0;
    int m_hscroll = 0;
    int m_y = 0;
    int m_pageHeight = 1;
    int m_screenWidth = 80;
};

}
