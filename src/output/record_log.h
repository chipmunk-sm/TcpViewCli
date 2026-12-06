#pragma once

#include "model/connections_view.h"

#include <fstream>
#include <string>
#include <vector>

namespace tcpview {

std::string recordDirectory();

class RecordLog {
public:
    bool open(const DataView &view, std::string &error);
    bool write(const DataView &view, const std::vector<ConnectionEvent> &events);
    void close();
    bool isOpen() const { return m_out.is_open(); }
    const std::string &path() const { return m_path; }

private:
    std::ofstream m_out;
    std::string m_path;
};

}
