#pragma once

#include "app/config.h"

#include <map>
#include <string>

namespace tcpview {

class Terminal;

std::map<std::string, StyleColor> defaultColors();

class Theme {
public:
    void build(Terminal &terminal, const std::map<std::string, StyleColor> &colors);
    int style(const std::string &name) const;

private:
    std::map<std::string, int> m_styles;
};

}
