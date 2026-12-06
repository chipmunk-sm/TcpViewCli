#pragma once

#include "model/data_view.h"

#include <ostream>
#include <string>
#include <vector>

namespace tcpview {

enum class ExportFormat { Csv, Json, Text };

std::string csvField(const std::string &value);
ExportFormat formatFromPath(const std::string &path);
const char *formatExtension(ExportFormat format);
void writeCsv(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows);
void writeJson(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows);
void writeText(std::ostream &out, const DataView &view, const std::vector<const Row *> &rows);
void writeTable(std::ostream &out, ExportFormat format, const DataView &view, const std::vector<const Row *> &rows);
bool exportToFile(const std::string &path, ExportFormat format, const DataView &view,
                  const std::vector<const Row *> &rows, std::string &error);
std::string rowLine(const DataView &view, const Row &row);

}
