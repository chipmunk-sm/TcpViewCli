#pragma once

#include <map>
#include <string>
#include <vector>

namespace tcpview {

struct StyleColor {
    int foreground = -1;
    int background = -1;
    bool bold = false;
};

struct ViewSettings {
    std::string sortColumn;
    bool hasSort = false;
    bool descending = false;
    std::vector<std::string> columns;
    std::map<std::string, bool> toggles;
};

struct Config {
    int intervalMs = 1000;
    int removeTimeoutSec = 10;
    int recordIntervalMs = 100;
    bool resolveDns = true;
    bool mouse = true;
    std::string exportDirectory = "~";
    std::string startView = "connections";
    std::map<std::string, ViewSettings> views;
    std::map<std::string, StyleColor> colors;

    bool load(const std::string &path, std::string &error);
    bool save(const std::string &path, std::string &error) const;

    static std::string defaultPath();
};

int colorFromName(const std::string &name);
std::string colorName(int color);

}
