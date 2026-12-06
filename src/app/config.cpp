#include "app/config.h"

#include "core/json.h"
#include "core/paths.h"
#include "core/text.h"

#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace tcpview {

namespace {

const char *const kColorNames[] = {
    "black",        "red",        "green",        "yellow",        "blue",        "magenta",        "cyan",        "white",
    "bright_black", "bright_red", "bright_green", "bright_yellow", "bright_blue", "bright_magenta", "bright_cyan", "bright_white",
};

ViewSettings parseView(const JsonValue &value)
{
    ViewSettings settings;
    if (auto sort = value.find("sort"); sort && sort->isObject()) {
        if (auto column = sort->find("column"); column && column->isString()) {
            settings.sortColumn = column->asString();
            settings.hasSort = true;
        } else if (column) {
            settings.hasSort = true;
        }
        if (auto descending = sort->find("descending"))
            settings.descending = descending->asBool(false);
    }
    if (auto columns = value.find("columns"); columns && columns->isArray()) {
        for (const auto &item : columns->items()) {
            if (item.isString())
                settings.columns.push_back(item.asString());
        }
    }
    if (auto toggles = value.find("toggles"); toggles && toggles->isObject()) {
        for (const auto &member : toggles->members()) {
            if (member.second.isBool())
                settings.toggles[member.first] = member.second.asBool(false);
        }
    }
    return settings;
}

JsonValue dumpView(const ViewSettings &settings)
{
    JsonValue view = JsonValue::makeObject();
    JsonValue sort = JsonValue::makeObject();
    sort.set("column", settings.sortColumn.empty() ? JsonValue() : JsonValue::makeString(settings.sortColumn));
    sort.set("descending", JsonValue::makeBool(settings.descending));
    view.set("sort", std::move(sort));
    JsonValue columns = JsonValue::makeArray();
    for (const auto &column : settings.columns)
        columns.push(JsonValue::makeString(column));
    view.set("columns", std::move(columns));
    JsonValue toggles = JsonValue::makeObject();
    for (const auto &item : settings.toggles)
        toggles.set(item.first, JsonValue::makeBool(item.second));
    view.set("toggles", std::move(toggles));
    return view;
}

}

int colorFromName(const std::string &name)
{
    auto lower = toLower(name);
    for (int i = 0; i < 16; ++i) {
        if (lower == kColorNames[i])
            return i;
    }
    return -1;
}

std::string colorName(int color)
{
    if (color >= 0 && color < 16)
        return kColorNames[color];
    return "default";
}

std::string Config::defaultPath()
{
    const char *xdg = geteuid() == 0 && std::getenv("SUDO_UID") ? nullptr : std::getenv("XDG_CONFIG_HOME");
    std::string base = (xdg && *xdg) ? std::string(xdg) : homeDirectory() + "/.config";
    return base + "/tcpview-cli/config.json";
}

bool Config::load(const std::string &path, std::string &error)
{
    std::ifstream in(path);
    if (!in) {
        error.clear();
        return false;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();

    JsonValue root;
    if (!parseJson(buffer.str(), root, error)) {
        error = path + ": " + error;
        return false;
    }
    if (!root.isObject()) {
        error = path + ": root must be an object";
        return false;
    }

    if (auto v = root.find("interval_ms"))
        intervalMs = static_cast<int>(v->asNumber(intervalMs));
    if (auto v = root.find("remove_timeout_sec"))
        removeTimeoutSec = static_cast<int>(v->asNumber(removeTimeoutSec));
    if (auto v = root.find("record_interval_ms"))
        recordIntervalMs = static_cast<int>(v->asNumber(recordIntervalMs));
    if (auto v = root.find("resolve_dns"))
        resolveDns = v->asBool(resolveDns);
    if (auto v = root.find("mouse"))
        mouse = v->asBool(mouse);
    if (auto v = root.find("export_directory"); v && v->isString())
        exportDirectory = v->asString();
    if (auto v = root.find("start_view"); v && v->isString())
        startView = v->asString();
    if (auto v = root.find("views"); v && v->isObject()) {
        for (const auto &member : v->members()) {
            if (member.second.isObject())
                views[member.first] = parseView(member.second);
        }
    }
    if (auto v = root.find("colors"); v && v->isObject()) {
        for (const auto &member : v->members()) {
            if (!member.second.isObject())
                continue;
            StyleColor color;
            if (auto fg = member.second.find("fg"); fg && fg->isString())
                color.foreground = colorFromName(fg->asString());
            if (auto bg = member.second.find("bg"); bg && bg->isString())
                color.background = colorFromName(bg->asString());
            if (auto bold = member.second.find("bold"))
                color.bold = bold->asBool(false);
            colors[member.first] = color;
        }
    }

    if (intervalMs < 100)
        intervalMs = 100;
    if (removeTimeoutSec < 0)
        removeTimeoutSec = 0;
    if (recordIntervalMs < 0)
        recordIntervalMs = 0;
    else if (recordIntervalMs > 0 && recordIntervalMs < 20)
        recordIntervalMs = 20;
    return true;
}

bool Config::save(const std::string &path, std::string &error) const
{
    auto slash = path.find_last_of('/');
    if (slash != std::string::npos && !makeDirectories(path.substr(0, slash))) {
        error = "cannot create directory for " + path;
        return false;
    }

    JsonValue root = JsonValue::makeObject();
    root.set("interval_ms", JsonValue::makeNumber(intervalMs));
    root.set("remove_timeout_sec", JsonValue::makeNumber(removeTimeoutSec));
    root.set("record_interval_ms", JsonValue::makeNumber(recordIntervalMs));
    root.set("resolve_dns", JsonValue::makeBool(resolveDns));
    root.set("mouse", JsonValue::makeBool(mouse));
    root.set("export_directory", JsonValue::makeString(exportDirectory));
    root.set("start_view", JsonValue::makeString(startView));

    JsonValue viewObject = JsonValue::makeObject();
    for (const auto &item : views)
        viewObject.set(item.first, dumpView(item.second));
    root.set("views", std::move(viewObject));

    JsonValue colorObject = JsonValue::makeObject();
    for (const auto &item : colors) {
        JsonValue entry = JsonValue::makeObject();
        entry.set("fg", JsonValue::makeString(colorName(item.second.foreground)));
        entry.set("bg", JsonValue::makeString(colorName(item.second.background)));
        if (item.second.bold)
            entry.set("bold", JsonValue::makeBool(true));
        colorObject.set(item.first, std::move(entry));
    }
    root.set("colors", std::move(colorObject));

    std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) {
            error = "cannot write " + tmp + ": " + std::strerror(errno);
            return false;
        }
        out << root.dump(2) << "\n";
        if (!out) {
            error = "cannot write " + tmp;
            return false;
        }
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        error = "cannot replace " + path + ": " + std::strerror(errno);
        unlink(tmp.c_str());
        return false;
    }
    return true;
}

}
