#include "ui/app.h"

#include "app/view_settings.h"
#include "collect/root_helper.h"
#include "core/paths.h"
#include "core/subprocess.h"
#include "core/text.h"
#include "model/connections_view.h"
#include "model/files_view.h"
#include "model/view_factory.h"
#include "output/export.h"

#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#ifndef TCPVIEW_VERSION
#define TCPVIEW_VERSION "dev"
#endif

namespace tcpview {

namespace {

volatile sig_atomic_t g_terminate = 0;

void onTerminate(int sig)
{
    g_terminate = sig;
}

void installSignals()
{
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_handler = onTerminate;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
}

struct SignalChoice {
    const char *name;
    int number;
};

const SignalChoice kSignals[] = {
    {"SIGTERM", SIGTERM}, {"SIGINT", SIGINT}, {"SIGHUP", SIGHUP}, {"SIGKILL", SIGKILL},
    {"SIGSTOP", SIGSTOP}, {"SIGCONT", SIGCONT}, {"SIGUSR1", SIGUSR1}, {"SIGUSR2", SIGUSR2},
};

std::string padRight(const std::string &text, size_t width)
{
    std::string result = text;
    if (result.size() < width)
        result.append(width - result.size(), ' ');
    return result;
}

}

App::App(Config &config, std::string configPath, const AppOptions &options)
    : m_config(config)
    , m_configPath(std::move(configPath))
    , m_resolver(config.resolveDns, 2)
    , m_context{m_services, m_resolver, m_users, config.removeTimeoutSec}
    , m_collector(config.intervalMs)
{
    for (const auto &id : viewIds()) {
        ViewState state;
        state.view = createView(id, m_context);
        if (!state.view)
            continue;
        auto it = config.views.find(state.view->id());
        if (it != config.views.end())
            state.sort = applyViewSettings(*state.view, it->second);
        else
            state.sort.column = state.view->defaultSortColumn();
        m_views.push_back(std::move(state));
    }
    int start = viewIndex(config.startView);
    m_current = start >= 0 ? start : 0;
    if (options.pid > 0) {
        int files = viewIndex("files");
        if (auto *view = dynamic_cast<FilesView *>(m_views[static_cast<size_t>(files)].view.get())) {
            view->setScope(options.pid);
            m_current = files;
        }
    }
    current().filter.set(options.filter);
}

App::~App()
{
    m_collector.stop();
    m_terminal.close();
}

int App::viewIndex(const std::string &id) const
{
    for (size_t i = 0; i < m_views.size(); ++i) {
        if (id == m_views[i].view->id())
            return static_cast<int>(i);
    }
    return -1;
}

bool App::shouldExit() const
{
    return g_terminate != 0 || !m_running;
}

int App::run()
{
    installSignals();
    if (!m_terminal.open(m_config.mouse)) {
        std::fprintf(stderr, "tcpview-cli: cannot initialize the terminal\n");
        return 1;
    }
    auto colors = defaultColors();
    for (const auto &item : m_config.colors)
        colors[item.first] = item.second;
    m_config.colors = colors;
    m_theme.build(m_terminal, colors);
    m_collector.start();
    syncRecordLog();

    while (m_running && !g_terminate) {
        pump();
        draw();
        InputEvent event = m_terminal.read(200);
        if (!event.valid())
            continue;
        if (m_editingFilter)
            handleFilterEvent(event);
        else
            handleEvent(event);
    }

    m_collector.stop();
    m_terminal.close();
    persist();
    if (m_recordLog.isOpen()) {
        flushRecordLog();
        m_recordLog.close();
        std::printf("Record log: %s\n", m_recordLog.path().c_str());
    }
    return 0;
}

void App::idle()
{
    pump();
}

void App::pump()
{
    for (const auto &message : m_collector.takeMessages())
        setStatus(message.text, message.error);

    uint64_t sequence = 0;
    auto snapshot = m_collector.latest(sequence);
    if (snapshot && sequence != m_sequence) {
        m_sequence = sequence;
        if (!m_paused)
            applySnapshot(snapshot);
    }
    applySamples();

    auto now = std::chrono::steady_clock::now();
    if (now >= m_nextLookup) {
        m_nextLookup = now + std::chrono::milliseconds(500);
        for (auto &state : m_views) {
            if (!state.stale && state.view->refreshLookups())
                state.dirty = true;
        }
    }
    prepare(current());
}

void App::applySnapshot(const std::shared_ptr<const Snapshot> &snapshot)
{
    m_snapshot = snapshot;
    syncRecordLog();
    for (size_t i = 0; i < m_views.size(); ++i) {
        ViewState &state = m_views[i];
        if (state.view->needsEverySnapshot() || static_cast<int>(i) == m_current) {
            state.view->update(snapshot);
            state.stale = false;
            state.dirty = true;
        } else {
            state.stale = true;
        }
    }
    flushRecordLog();
}

void App::prepare(ViewState &state)
{
    if (state.stale && m_snapshot) {
        state.view->update(m_snapshot);
        state.stale = false;
        state.dirty = true;
    }
    if (state.dirty)
        refreshTable(state);
}

void App::refreshTable(ViewState &state)
{
    state.table.setRows(*state.view, state.view->query(state.filter, state.sort), state.sort);
    state.dirty = false;
}

int App::tableTop() const
{
    const auto &state = m_views[static_cast<size_t>(m_current)];
    return 2 + (!state.filter.empty() && !m_editingFilter ? 1 : 0);
}

void App::drawBackground()
{
    int height = m_terminal.height();
    int width = m_terminal.width();
    m_terminal.clear();
    if (height < 4 || width < 20) {
        m_terminal.putText(0, 0, "Terminal too small", width, m_theme.style("error"));
        return;
    }
    drawTitle(0);
    drawTabs(1);
    int top = tableTop();
    if (top > 2)
        drawFilter(2);
    int tableHeight = height - top - 1;
    if (!current().view->hasData())
        m_terminal.putText(top + 1, 1, "Reading data from /proc ...", width - 2, 0);
    else
        current().table.draw(m_terminal, m_theme, top, tableHeight, width);
    drawFooter(height - 1);
}

void App::draw()
{
    m_terminal.showCursor(false);
    drawBackground();
    if (m_editingFilter && m_terminal.height() >= 4) {
        int y = m_terminal.height() - 1;
        std::string label = " Filter: ";
        int width = m_terminal.width();
        m_terminal.putText(y, 0, label, static_cast<int>(label.size()), m_theme.style("footer_key"));
        std::string hint = " Enter:apply Esc:cancel ";
        int editorWidth = width - static_cast<int>(label.size()) - static_cast<int>(hint.size());
        m_terminal.putText(y, width - static_cast<int>(hint.size()), hint, static_cast<int>(hint.size()),
                           m_theme.style("footer_key"));
        m_filterEditor.draw(m_terminal, y, static_cast<int>(label.size()), std::max(2, editorWidth),
                            m_theme.style("footer_label"));
    }
    m_terminal.present();
}

void App::drawTitle(int y)
{
    int width = m_terminal.width();
    m_terminal.fill(y, 0, width, 0);
    std::string name = " tcpview-cli ";
    m_terminal.putText(y, 0, name, static_cast<int>(name.size()), m_theme.style("title"));
    std::string info;
    if (m_snapshot) {
        const SystemInfo &sys = m_snapshot->system;
        char load[64];
        std::snprintf(load, sizeof(load), "load %.2f %.2f %.2f", sys.load[0], sys.load[1], sys.load[2]);
        info = sys.hostname + "  up " + formatDuration(static_cast<uint64_t>(sys.uptimeSec)) + "  " + load;
        if (sys.memTotalBytes > 0)
            info += "  mem " + formatBytes(sys.memTotalBytes - std::min(sys.memAvailableBytes, sys.memTotalBytes)) + "/" +
                    formatBytes(sys.memTotalBytes);
    }
    std::string flags;
    if (geteuid() == 0)
        flags += " [root]";
    else if (m_collector.helperActive())
        flags += " [sudo]";
    if (m_paused)
        flags += " [paused]";
    for (const auto &toggle : m_views[0].view->toggles()) {
        if (toggle.id == "record" && toggle.value)
            flags += std::string(m_recordLog.isOpen() ? " [record: file" : " [record: memory") +
                     (m_collector.socketEventsActive() ? " +ev]" : "]");
    }
    std::string clock = formatTime(std::time(nullptr), "%H:%M:%S") + " ";
    int x = static_cast<int>(name.size());
    m_terminal.putText(y, x, info + flags, std::max(0, width - x - static_cast<int>(clock.size())), 0);
    m_terminal.putText(y, width - static_cast<int>(clock.size()), clock, static_cast<int>(clock.size()), 0);
}

void App::drawTabs(int y)
{
    int width = m_terminal.width();
    m_terminal.fill(y, 0, width, 0);
    m_tabHits.clear();
    int x = 0;
    for (size_t i = 0; i < m_views.size(); ++i) {
        std::string label = " " + std::to_string(i + 1) + " " + m_views[i].view->title() + " ";
        int w = static_cast<int>(label.size());
        bool active = static_cast<int>(i) == m_current;
        m_terminal.putText(y, x, label, w, m_theme.style(active ? "tab_active" : "tab"));
        m_tabHits.push_back({x, x + w, static_cast<int>(i)});
        x += w + 1;
    }
    x += 1;
    auto age = std::chrono::steady_clock::now() - m_statusTime;
    if (!m_status.empty() && age < std::chrono::seconds(5)) {
        m_terminal.putText(y, x, m_status, width - x, m_theme.style(m_statusError ? "error" : "status"));
        return;
    }
    const ViewState &state = current();
    std::string text = state.view->summary();
    if (!state.filter.empty())
        text += "  |  shown " + std::to_string(state.table.rows().size());
    m_terminal.putText(y, x, text, width - x, 0);
}

void App::drawFilter(int y)
{
    const ViewState &state = current();
    std::string text = " Filter: " + state.filter.text() + (state.filter.isRegex() ? "" : "  (plain text)") +
                       "   Esc:clear  F3:edit";
    m_terminal.putText(y, 0, text, m_terminal.width(), m_theme.style("status"));
}

void App::drawFooter(int y)
{
    int width = m_terminal.width();
    m_terminal.fill(y, 0, width, m_theme.style("footer_label"));
    m_footerHits.clear();
    const ViewState &state = current();
    int slots = static_cast<int>(footerSlots().size());
    int cell = std::max(5, width / slots);
    int x = 0;
    for (const auto &slot : footerSlots()) {
        if (x >= width)
            break;
        std::string label = slot.label;
        bool active = false;
        switch (slot.command) {
        case Command::Inspect: label = state.view->inspectLabel(); break;
        case Command::PrimaryToggle:
            if (!state.view->toggles().empty()) {
                label = state.view->toggles().front().label;
                active = state.view->toggles().front().value;
            }
            break;
        case Command::Privileged: active = geteuid() == 0 || m_collector.helperActive(); break;
        case Command::Filter: active = !state.filter.empty(); break;
        case Command::Pause: active = m_paused; break;
        default: break;
        }
        std::string key = "F" + std::to_string(slot.function);
        int keyWidth = static_cast<int>(key.size());
        int labelWidth = std::max(1, cell - keyWidth);
        m_terminal.putText(y, x, key, keyWidth, m_theme.style("footer_key"));
        m_terminal.putText(y, x + keyWidth, label, std::min(labelWidth, width - x - keyWidth),
                           m_theme.style(active ? "footer_active" : "footer_label"));
        m_footerHits.push_back({x, x + cell, static_cast<int>(slot.command)});
        x += cell;
    }
}

void App::setStatus(const std::string &message, bool error)
{
    m_status = message;
    m_statusError = error;
    m_statusTime = std::chrono::steady_clock::now();
}

void App::handleEvent(const InputEvent &event)
{
    if (event.key == Key::Resize)
        return;
    if (event.key == Key::Mouse) {
        handleMouse(event);
        return;
    }
    Command command = commandFor(event);
    if (command != Command::None) {
        execute(command);
        return;
    }
    handleViewToggle(event);
}

void App::handleFilterEvent(const InputEvent &event)
{
    ViewState &state = current();
    if (event.key == Key::Enter) {
        m_editingFilter = false;
        state.filter.set(m_filterEditor.text());
        state.dirty = true;
        return;
    }
    if (event.key == Key::Escape) {
        m_editingFilter = false;
        state.filter.set(m_filterBackup);
        state.dirty = true;
        return;
    }
    if (event.key == Key::Up || event.key == Key::Down || event.key == Key::PageUp || event.key == Key::PageDown) {
        if (event.key == Key::Up)
            state.table.move(-1);
        else if (event.key == Key::Down)
            state.table.move(1);
        else
            state.table.page(event.key == Key::PageUp ? -1 : 1);
        return;
    }
    if (m_filterEditor.handle(event)) {
        state.filter.set(m_filterEditor.text());
        state.dirty = true;
    }
}

void App::handleMouse(const InputEvent &event)
{
    ViewState &state = current();
    if (event.mouse == MouseAction::WheelUp) {
        state.table.move(-3);
        return;
    }
    if (event.mouse == MouseAction::WheelDown) {
        state.table.move(3);
        return;
    }
    if (event.mouse != MouseAction::Press)
        return;
    if (event.y == 1) {
        for (const auto &hit : m_tabHits) {
            if (event.x >= hit.x0 && event.x < hit.x1) {
                switchView(hit.value);
                return;
            }
        }
        return;
    }
    if (event.y == m_terminal.height() - 1) {
        for (const auto &hit : m_footerHits) {
            if (event.x >= hit.x0 && event.x < hit.x1) {
                execute(static_cast<Command>(hit.value));
                return;
            }
        }
        return;
    }
    if (state.table.isHeader(event.y)) {
        int column = state.table.columnAt(event.x);
        if (column >= 0)
            setSort(column, column == state.sort.column ? !state.sort.descending : false);
        return;
    }
    int index = state.table.rowAt(event.y);
    if (index < 0)
        return;
    if (index == state.table.selectedIndex())
        actionDetails();
    else
        state.table.selectIndex(index);
}

bool App::handleViewToggle(const InputEvent &event)
{
    if (event.key != Key::Char)
        return false;
    for (auto &item : current().view->toggles()) {
        if (item.key == event.ch) {
            toggle(item);
            return true;
        }
    }
    return false;
}

void App::toggle(ViewToggle &item)
{
    item.value = !item.value;
    current().view->rebuild();
    current().dirty = true;
    setStatus(item.label + (item.value ? ": on" : ": off"));
    syncRecordLog();
}

ConnectionsView *App::connectionsView()
{
    int index = viewIndex("connections");
    if (index < 0)
        return nullptr;
    return dynamic_cast<ConnectionsView *>(m_views[static_cast<size_t>(index)].view.get());
}

void App::applySamples()
{
    auto samples = m_collector.takeNetSamples();
    ConnectionsView *view = connectionsView();
    if (samples.empty() || m_paused || !view || !view->sampled())
        return;
    for (const auto &sample : samples)
        view->ingestSample(sample);
    view->rebuild();
    m_views[static_cast<size_t>(viewIndex("connections"))].dirty = true;
    flushRecordLog();
}

void App::syncRecordLog()
{
    ConnectionsView *view = connectionsView();
    if (!view)
        return;
    bool sample = view->toggleValue("record") && m_config.recordIntervalMs > 0;
    if (sample != view->sampled()) {
        view->setSampled(sample);
        m_collector.setSampling(sample ? m_config.recordIntervalMs : 0);
    }
    if (!view->toggleValue("record")) {
        if (m_recordLog.isOpen()) {
            flushRecordLog();
            m_recordLog.close();
            setStatus("Record log saved to " + m_recordLog.path());
        }
        view->setEventLog(false);
        m_recordFailed = false;
        return;
    }
    if (m_recordLog.isOpen() || m_recordFailed)
        return;
    std::string error;
    if (!m_recordLog.open(*view, error)) {
        stopRecordLog(error);
        return;
    }
    if (!m_recordLog.write(*view, view->currentConnections())) {
        stopRecordLog("cannot write " + m_recordLog.path());
        return;
    }
    view->setEventLog(true);
    setStatus("Recording to " + m_recordLog.path());
}

void App::flushRecordLog()
{
    ConnectionsView *view = connectionsView();
    if (!view || !m_recordLog.isOpen())
        return;
    if (!m_recordLog.write(*view, view->takeEvents()))
        stopRecordLog("cannot write " + m_recordLog.path());
}

void App::stopRecordLog(const std::string &reason)
{
    m_recordLog.close();
    m_recordFailed = true;
    if (ConnectionsView *view = connectionsView())
        view->setEventLog(false);
    setStatus("Record log stopped: " + reason + ". Recording continues in memory only", true);
}

void App::execute(Command command)
{
    ViewState &state = current();
    switch (command) {
    case Command::Help: showText(*this, "Help", helpText()); break;
    case Command::Privileged: actionPrivileged(); break;
    case Command::Filter:
        m_filterBackup = state.filter.text();
        m_filterEditor.set(state.filter.text());
        m_editingFilter = true;
        break;
    case Command::Inspect: actionInspect(); break;
    case Command::Pause:
        applySamples();
        if (ConnectionsView *view = connectionsView()) {
            view->logMarker(std::time(nullptr), m_paused ? "resume" : "pause");
            flushRecordLog();
        }
        m_paused = !m_paused;
        m_collector.setPaused(m_paused);
        setStatus(m_paused ? "Paused" : "Resumed");
        break;
    case Command::PrimaryToggle:
        if (!state.view->toggles().empty())
            toggle(state.view->toggles().front());
        break;
    case Command::Copy: actionCopy(); break;
    case Command::Save: actionSave(); break;
    case Command::Sort: actionSort(); break;
    case Command::Quit: m_running = false; break;
    case Command::SortPrev: cycleSort(-1); break;
    case Command::SortNext: cycleSort(1); break;
    case Command::SortInvert: setSort(state.sort.column, !state.sort.descending); break;
    case Command::Columns: actionColumns(); break;
    case Command::Details: actionDetails(); break;
    case Command::ClearFilter:
        if (!state.filter.empty()) {
            state.filter.set(std::string());
            state.dirty = true;
        }
        break;
    case Command::NextView: switchView((m_current + 1) % static_cast<int>(m_views.size())); break;
    case Command::PrevView:
        switchView((m_current + static_cast<int>(m_views.size()) - 1) % static_cast<int>(m_views.size()));
        break;
    case Command::ShowConnections: switchView(viewIndex("connections")); break;
    case Command::ShowProcesses: switchView(viewIndex("processes")); break;
    case Command::ShowFiles: switchView(viewIndex("files")); break;
    case Command::OpenFiles: actionOpenFiles(); break;
    case Command::Kill: actionKill(); break;
    case Command::Expand: actionExpand(true); break;
    case Command::Collapse: actionExpand(false); break;
    case Command::Refresh:
        m_collector.refreshNow();
        m_terminal.invalidate();
        break;
    case Command::Up: state.table.move(-1); break;
    case Command::Down: state.table.move(1); break;
    case Command::PageUp: state.table.page(-1); break;
    case Command::PageDown: state.table.page(1); break;
    case Command::Home: state.table.home(); break;
    case Command::End: state.table.end(); break;
    case Command::Left: state.table.scrollHorizontal(-8); break;
    case Command::Right: state.table.scrollHorizontal(8); break;
    case Command::None: break;
    }
}

void App::switchView(int index)
{
    if (index < 0 || index >= static_cast<int>(m_views.size()))
        return;
    m_current = index;
    prepare(current());
}

void App::setSort(int column, bool descending)
{
    ViewState &state = current();
    state.sort.column = column;
    state.sort.descending = descending;
    state.dirty = true;
}

void App::cycleSort(int direction)
{
    ViewState &state = current();
    std::vector<int> order = {-1};
    const auto &columns = state.view->columns();
    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].visible)
            order.push_back(static_cast<int>(i));
    }
    auto it = std::find(order.begin(), order.end(), state.sort.column);
    int position = it == order.end() ? 0 : static_cast<int>(it - order.begin());
    int count = static_cast<int>(order.size());
    position = (position + direction + count) % count;
    setSort(order[static_cast<size_t>(position)], false);
}

std::string App::helpText() const
{
    std::string text = "tcpview-cli " TCPVIEW_VERSION " - network connections, processes and open files\n\nKeys\n";
    for (const auto &info : commandInfos())
        text += "  " + padRight(keysFor(info.command), 16) + " " + info.description + "\n";
    text += "  " + padRight("Up Down PgUp PgDn", 16) + " Move selection, Home / End jump to the first / last row\n";
    text += "  " + padRight("Left Right", 16) + " Scroll horizontally\n";
    const ViewState &state = m_views[static_cast<size_t>(m_current)];
    if (!state.view->toggles().empty()) {
        text += "\nKeys of the " + std::string(state.view->title()) + " view\n";
        for (const auto &item : state.view->toggles())
            text += "  " + padRight(narrow(std::wstring(1, item.key)), 16) + " " + item.label +
                    (item.value ? " (on)" : " (off)") + "\n";
    }
    text += "\nMouse\n"
            "  Click a tab to switch the view, a column title to sort, a row to select it\n"
            "  and the selected row again for details. Click the bottom bar to run an action.\n"
            "\nConfiguration\n  " +
            m_configPath +
            "\n  Visible columns, sorting and switches of every view are saved on exit.\n";
    return text;
}

void App::actionPrivileged()
{
    if (geteuid() == 0) {
        setStatus("Running as root: processes of all users are visible");
        return;
    }
    if (m_collector.helperWanted()) {
        m_collector.requestHelper(false);
        return;
    }
    m_terminal.suspend();
    std::printf("\nRoot access is needed to read sockets and open files of other users.\n");
    std::printf("tcpview-cli will run a helper process with sudo.\n\n");
    std::fflush(stdout);
    std::string error;
    bool ok = authenticateSudo(error);
    if (g_terminate == SIGINT)
        g_terminate = 0;
    m_terminal.resume();
    if (ok) {
        m_collector.requestHelper(true);
        setStatus("Starting root helper ...");
    } else {
        setStatus(error.empty() ? "Cannot start root helper" : error, true);
    }
}

void App::actionInspect()
{
    std::string id = current().view->id();
    if (id == "connections") {
        actionWhois();
    } else if (id == "processes") {
        actionOpenFiles();
    } else if (id == "files") {
        const Row *row = current().table.selected();
        auto *files = dynamic_cast<FilesView *>(current().view.get());
        int pid = row ? current().view->pidOf(*row) : (files ? files->scope() : 0);
        if (pid > 0)
            actionShowProcess(pid);
        else
            setStatus("No row selected", true);
    }
}

void App::actionWhois()
{
    auto *view = dynamic_cast<ConnectionsView *>(current().view.get());
    const Row *row = current().table.selected();
    if (!view || !row) {
        setStatus("No row selected", true);
        return;
    }
    std::string address = view->remoteAddressOf(*row);
    if (address.empty() || address == "0.0.0.0" || address == "::") {
        setStatus("The selected row has no remote address", true);
        return;
    }
    std::string details = view->details(*row);
    std::string output;
    std::string error;
    bool ok = false;
    bool finished = runWithProgress(*this, "whois", "Running whois " + address + " ...",
                                    [&](const std::atomic<bool> &cancel) {
                                        ok = runCapture({"whois", address}, 20000, output, error, &cancel);
                                    });
    if (!finished) {
        setStatus("whois cancelled");
        return;
    }
    std::string text = details + "\n";
    if (!ok && error.find("not found") != std::string::npos)
        text += "Command 'whois' not found, it can be installed with:\n\n  sudo apt install whois\n";
    else if (!ok)
        text += "whois failed: " + error + "\n" + output;
    else
        text += output;
    showText(*this, "whois " + address, text, textActions("whois-" + address, text));
}

void App::actionCopy()
{
    const Row *row = current().table.selected();
    if (!row) {
        setStatus("No row selected", true);
        return;
    }
    writeClipboard(rowLine(*current().view, *row));
    setStatus("Row copied to the clipboard (OSC 52)");
}

void App::writeClipboard(const std::string &text)
{
    std::string sequence = "\033]52;c;" + base64Encode(text) + "\a";
    std::string data = sequence;
    if (std::getenv("TMUX")) {
        std::string wrapped = "\033Ptmux;";
        for (char c : sequence) {
            if (c == '\033')
                wrapped.push_back('\033');
            wrapped.push_back(c);
        }
        wrapped += "\033\\";
        data += wrapped;
    }
    m_terminal.writeRaw(data);
}

std::string App::saveText(const std::string &name, const std::string &text)
{
    std::string directory = m_config.exportDirectory.empty() ? "~" : m_config.exportDirectory;
    if (directory.size() > 1 && directory.back() == '/')
        directory.pop_back();
    std::string path = directory + "/tcpview-" + name + "-" + formatTime(std::time(nullptr), "%Y%m%d-%H%M%S") + ".txt";
    if (!prompt(*this, "Save", "File name:", path) || path.empty())
        return std::string();
    path = expandHome(path);
    struct stat st;
    if (stat(path.c_str(), &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            setStatus(path + " is a directory", true);
            return "Is a directory";
        }
        if (!confirm(*this, "Overwrite " + path + "?"))
            return std::string();
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    if (!text.empty() && text.back() != '\n')
        out << '\n';
    out.close();
    if (!out) {
        std::string error = "Cannot write " + path + ": " + std::strerror(errno);
        setStatus(error, true);
        return "Save failed";
    }
    setStatus("Saved to " + path);
    return "Saved";
}

std::vector<TextAction> App::textActions(const std::string &name, const std::string &text)
{
    return {
        {L's', "save", [this, name, text]() { return saveText(name, text); }},
        {L'c', "copy",
         [this, text]() {
             writeClipboard(text);
             setStatus("Copied to the clipboard (OSC 52)");
             return std::string("Copied");
         }},
    };
}

void App::actionSave()
{
    static const ExportFormat formats[] = {ExportFormat::Csv, ExportFormat::Json, ExportFormat::Text};
    int choice = chooseFromList(*this, "Save as", {"CSV (.csv)", "JSON (.json)", "Text (.txt)"}, 0);
    if (choice < 0)
        return;
    ExportFormat format = formats[choice];
    std::string directory = m_config.exportDirectory.empty() ? "~" : m_config.exportDirectory;
    if (directory.size() > 1 && directory.back() == '/')
        directory.pop_back();
    std::string path = directory + "/tcpview-" + current().view->id() + "-" +
                       formatTime(std::time(nullptr), "%Y%m%d-%H%M%S") + formatExtension(format);
    if (!prompt(*this, "Save", "File name:", path) || path.empty())
        return;
    path = expandHome(path);
    struct stat st;
    if (stat(path.c_str(), &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            setStatus(path + " is a directory", true);
            return;
        }
        if (!confirm(*this, "Overwrite " + path + "?"))
            return;
    }
    const auto &rows = current().table.rows();
    std::string error;
    if (exportToFile(path, format, *current().view, rows, error))
        setStatus("Saved " + std::to_string(rows.size()) + " rows to " + path);
    else
        setStatus(error, true);
}

void App::actionSort()
{
    ViewState &state = current();
    std::vector<std::string> items = {"Default order"};
    for (const auto &column : state.view->columns())
        items.push_back(column.title + (column.visible ? "" : " (hidden)"));
    int index = chooseFromList(*this, "Sort by", items, state.sort.column + 1);
    if (index < 0)
        return;
    int column = index - 1;
    if (column == state.sort.column && column >= 0)
        setSort(column, !state.sort.descending);
    else
        setSort(column, false);
}

void App::actionColumns()
{
    ViewState &state = current();
    std::vector<std::string> items;
    std::vector<bool> states;
    for (const auto &column : state.view->columns()) {
        items.push_back(column.title);
        states.push_back(column.visible);
    }
    if (!toggleList(*this, "Columns", items, states))
        return;
    if (std::find(states.begin(), states.end(), true) == states.end()) {
        setStatus("At least one column must stay visible", true);
        return;
    }
    auto &columns = state.view->columns();
    for (size_t i = 0; i < columns.size(); ++i)
        columns[i].visible = states[i];
    state.dirty = true;
}

void App::actionDetails()
{
    const Row *row = current().table.selected();
    if (!row)
        return;
    std::string text = current().view->details(*row);
    showText(*this, current().view->title(), text, textActions(std::string(current().view->id()) + "-row", text));
}

void App::actionOpenFiles()
{
    const Row *row = current().table.selected();
    int pid = row ? current().view->pidOf(*row) : 0;
    if (pid <= 0) {
        setStatus("The selected row has no known process", true);
        return;
    }
    int index = viewIndex("files");
    auto *files = dynamic_cast<FilesView *>(m_views[static_cast<size_t>(index)].view.get());
    if (!files)
        return;
    files->setScope(pid);
    m_views[static_cast<size_t>(index)].stale = true;
    m_views[static_cast<size_t>(index)].table.home();
    switchView(index);
    if (m_snapshot) {
        const Process *process = m_snapshot->process(pid);
        if (process && !process->filesKnown)
            setStatus("No access to open files of PID " + std::to_string(pid) + ", press F2", true);
    }
}

void App::actionShowProcess(int pid)
{
    if (pid <= 0)
        return;
    int index = viewIndex("processes");
    ViewState &state = m_views[static_cast<size_t>(index)];
    state.view->reveal(static_cast<uint64_t>(pid));
    state.dirty = true;
    switchView(index);
    state.table.selectId(static_cast<uint64_t>(pid));
    const Row *row = state.table.selected();
    if (!row || row->id != static_cast<uint64_t>(pid))
        setStatus("PID " + std::to_string(pid) + " is hidden by the filter or view switches", true);
}

void App::actionKill()
{
    const Row *row = current().table.selected();
    int pid = row ? current().view->pidOf(*row) : 0;
    if (pid <= 0) {
        setStatus("The selected row has no known process", true);
        return;
    }
    std::string name;
    if (m_snapshot) {
        if (const Process *process = m_snapshot->process(pid))
            name = " " + process->name;
    }
    std::vector<std::string> items;
    for (const auto &choice : kSignals)
        items.push_back(std::string(choice.name) + " (" + std::to_string(choice.number) + ")");
    int index = chooseFromList(*this, "Kill "  + std::to_string(pid) + name, items, 0);
    if (index < 0)
        return;
    const SignalChoice &choice = kSignals[index];
    if (!confirm(*this, "Send " + std::string(choice.name) + " to " + std::to_string(pid) + name + "?"))
        return;
    if (::kill(pid, choice.number) == 0)
        setStatus(std::string(choice.name) + " sent to " + std::to_string(pid) + name);
    else
        setStatus(std::string("kill ") + std::to_string(pid) + ": " + std::strerror(errno), true);
}

void App::actionExpand(bool expand)
{
    ViewState &state = current();
    const Row *row = state.table.selected();
    if (!row)
        return;
    if (state.view->setExpanded(*row, expand))
        state.dirty = true;
}

void App::persist()
{
    if (m_configPath.empty())
        return;
    Config persisted;
    std::string error;
    bool loaded = persisted.load(m_configPath, error);
    if (!loaded && !error.empty()) {
        std::fprintf(stderr, "tcpview-cli: settings not saved: %s\n", error.c_str());
        return;
    }
    if (!loaded)
        persisted.colors = m_config.colors;
    for (const auto &state : m_views)
        persisted.views[state.view->id()] = captureViewSettings(*state.view, state.sort);
    persisted.startView = current().view->id();
    if (!persisted.save(m_configPath, error))
        std::fprintf(stderr, "tcpview-cli: %s\n", error.c_str());
}

}
