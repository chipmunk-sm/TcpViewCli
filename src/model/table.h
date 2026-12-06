#pragma once

#include <cstdint>
#include <regex>
#include <string>
#include <vector>

namespace tcpview {

enum class ColumnType { Text, Number };

struct Column {
    std::string key;
    std::string title;
    ColumnType type = ColumnType::Text;
    int maxWidth = 0;
    bool visible = true;
    bool rightAlign = false;
};

struct Cell {
    std::string text;
    int64_t number = 0;
    bool hasNumber = false;

    static Cell textOf(std::string value);
    static Cell numberOf(int64_t value);
    static Cell numberOf(int64_t value, std::string display);
};

struct Row {
    uint64_t id = 0;
    uint64_t parent = 0;
    int depth = 0;
    std::vector<Cell> cells;
    std::string style;
    std::string treePrefix;
    bool context = false;
};

struct SortSpec {
    int column = -1;
    bool descending = false;
};

class TextFilter {
public:
    void set(const std::string &text);
    const std::string &text() const { return m_text; }
    bool empty() const { return m_text.empty(); }
    bool isRegex() const { return m_regex; }
    bool matches(const Row &row) const;

private:
    std::string m_text;
    std::string m_lower;
    bool m_regex = false;
    std::regex m_pattern;
};

int columnIndex(const std::vector<Column> &columns, const std::string &key);
int compareCells(const Column &column, const Cell &a, const Cell &b);
void sortRows(std::vector<const Row *> &rows, const std::vector<Column> &columns, const SortSpec &sort);
std::vector<const Row *> filterAndSort(const std::vector<Row> &rows, const std::vector<Column> &columns,
                                       const TextFilter &filter, const SortSpec &sort);
std::string cellText(const Row &row, int column, int treeColumn);

}
