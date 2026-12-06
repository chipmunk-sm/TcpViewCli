#include "output/export.h"

#include "core/json.h"
#include "core/text.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>

namespace tcpview {

std::string csvField(const std::string &value)
{
    if (value.find_first_of(",\"\r\n") == std::string::npos)
        return value;
    std::string out = "\"";
    for (char c : value) {
        if (c == '"')
            out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

namespace {

bool parseNumber(const std::string &text, double &value)
{
    if (text.empty())
        return false;
    char *end = nullptr;
    value = std::strtod(text.c_str(), &end);
    return end && *end == 0;
}

std::vector<int> visibleColumns(const DataView &view)
{
    std::vector<int> result;
    const auto &columns = view.columns();
    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].visible)
            result.push_back(static_cast<int>(i));
    }
    return result;
}

}

ExportFormat formatFromPath(const std::string &path)
{
    auto lower = toLower(path);
    if (endsWith(lower, ".json"))
        return ExportFormat::Json;
    if (endsWith(lower, ".txt"))
        return ExportFormat::Text;
    return ExportFormat::Csv;
}

const char *formatExtension(ExportFormat format)
{
    switch (format) {
    case ExportFormat::Json: return ".json";
    case ExportFormat::Text: return ".txt";
    case ExportFormat::Csv: return ".csv";
    }
    return ".csv";
}

void writeCsv(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows)
{
    const auto &columns = view.columns();
    for (size_t col = 0; col < columns.size(); ++col) {
        if (col)
            out << ',';
        out << csvField(columns[col].title);
    }
    out << "\r\n";
    for (const auto *row : rows) {
        for (size_t col = 0; col < columns.size(); ++col) {
            if (col)
                out << ',';
            if (col < row->cells.size())
                out << csvField(row->cells[col].text);
        }
        out << "\r\n";
    }
}

void writeJson(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows)
{
    const auto &columns = view.columns();
    bool tree = view.treeColumn() >= 0;
    JsonValue root = JsonValue::makeObject();
    root.set("generated", JsonValue::makeString(formatTime(std::time(nullptr), "%Y-%m-%dT%H:%M:%S%z")));
    root.set("view", JsonValue::makeString(view.id()));
    root.set("count", JsonValue::makeNumber(static_cast<double>(rows.size())));
    JsonValue list = JsonValue::makeArray();
    for (const auto *row : rows) {
        JsonValue item = JsonValue::makeObject();
        for (size_t col = 0; col < columns.size() && col < row->cells.size(); ++col) {
            const Column &column = columns[col];
            const Cell &cell = row->cells[col];
            if (column.type == ColumnType::Number) {
                double parsed = 0;
                if (parseNumber(cell.text, parsed)) {
                    item.set(column.key, JsonValue::makeNumber(parsed));
                } else if (cell.hasNumber) {
                    item.set(column.key, JsonValue::makeNumber(static_cast<double>(cell.number)));
                    if (!cell.text.empty())
                        item.set(column.key + "_text", JsonValue::makeString(cell.text));
                } else {
                    item.set(column.key, cell.text.empty() ? JsonValue() : JsonValue::makeString(cell.text));
                }
            } else {
                item.set(column.key, cell.text.empty() ? JsonValue() : JsonValue::makeString(cell.text));
            }
        }
        if (tree) {
            item.set("depth", JsonValue::makeNumber(row->depth));
            item.set("parent", JsonValue::makeNumber(static_cast<double>(row->parent)));
        }
        list.push(std::move(item));
    }
    root.set("rows", std::move(list));
    out << root.dump(2) << "\n";
}

void writeText(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows)
{
    const auto &columns = view.columns();
    int tree = view.treeColumn();
    auto visible = visibleColumns(view);
    std::vector<int> widths(columns.size(), 0);
    for (int col : visible) {
        widths[static_cast<size_t>(col)] = displayWidth(columns[static_cast<size_t>(col)].title);
        for (const auto *row : rows)
            widths[static_cast<size_t>(col)] =
                std::max(widths[static_cast<size_t>(col)], displayWidth(cellText(*row, col, tree)));
    }
    auto emit = [&](auto cellOf) {
        std::string line;
        for (size_t i = 0; i < visible.size(); ++i) {
            int col = visible[i];
            std::string cell = cellOf(col);
            int pad = widths[static_cast<size_t>(col)] - displayWidth(cell);
            bool right = columns[static_cast<size_t>(col)].rightAlign;
            if (right)
                line.append(static_cast<size_t>(pad), ' ');
            line += cell;
            if (i + 1 < visible.size()) {
                if (!right)
                    line.append(static_cast<size_t>(pad), ' ');
                line += "  ";
            }
        }
        while (!line.empty() && line.back() == ' ')
            line.pop_back();
        out << line << "\n";
    };
    emit([&](int col) { return columns[static_cast<size_t>(col)].title; });
    for (const auto *row : rows)
        emit([&](int col) { return cellText(*row, col, tree); });
}

void writeTable(std::ostream &out, ExportFormat format, const DataView &view, const std::vector<const Row *> &rows)
{
    if (format == ExportFormat::Json)
        writeJson(out, view, rows);
    else if (format == ExportFormat::Text)
        writeText(out, view, rows);
    else
        writeCsv(out, view, rows);
}

bool exportToFile(const std::string &path, ExportFormat format, const DataView &view,
                  const std::vector<const Row *> &rows, std::string &error)
{
    std::ofstream out(path, std::ios::trunc | std::ios::binary);
    if (!out) {
        error = "cannot write " + path + ": " + std::strerror(errno);
        return false;
    }
    writeTable(out, format, view, rows);
    out.flush();
    if (!out) {
        error = "write error on " + path;
        return false;
    }
    return true;
}

std::string rowLine(const DataView &view, const Row &row)
{
    std::string text;
    for (int col : visibleColumns(view)) {
        if (!text.empty())
            text.push_back('\t');
        if (col < static_cast<int>(row.cells.size()))
            text += row.cells[static_cast<size_t>(col)].text;
    }
    return text;
}

}
