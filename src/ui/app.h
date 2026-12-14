#pragma once

#include "app/config.h"
#include "collect/collector.h"
#include "enrich/resolver.h"
#include "enrich/services.h"
#include "enrich/users.h"
#include "model/data_view.h"
#include "output/record_log.h"
#include "ui/keymap.h"
#include "ui/table_widget.h"
#include "ui/terminal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace tcpview {

struct AppOptions {
    std::string filter;
    int pid = 0;
};

class App : public DialogHost {
public:
    App(Config &config, std::string configPath, const AppOptions &options);
    ~App() override;

    int run();

    Terminal &terminal() override { return m_terminal; }
    const Theme &theme() const override { return m_theme; }
    void drawBackground() override;
    void idle() override;
    bool shouldExit() const override;

private:
    struct ViewState {
        std::unique_ptr<DataView> view;
        TextFilter filter;
        SortSpec sort;
        TableWidget table;
        bool stale = true;
        bool dirty = true;
    };

    struct Hit {
        int x0;
        int x1;
        int value;
    };

    ViewState &current() { return m_views[static_cast<size_t>(m_current)]; }
    int viewIndex(const std::string &id) const;

    void pump();
    void applySnapshot(const std::shared_ptr<const Snapshot> &snapshot);
    void prepare(ViewState &state);
    void refreshTable(ViewState &state);

    void draw();
    void drawTitle(int y);
    void drawTabs(int y);
    void drawFilter(int y);
    void drawFooter(int y);
    int tableTop() const;

    void handleEvent(const InputEvent &event);
    void handleFilterEvent(const InputEvent &event);
    void handleMouse(const InputEvent &event);
    bool handleViewToggle(const InputEvent &event);
    void execute(Command command);

    void switchView(int index);
    void toggle(ViewToggle &toggle);
    void setSort(int column, bool descending);
    void cycleSort(int direction);
    void setStatus(const std::string &message, bool error = false);
    std::string helpText() const;

    void actionPrivileged();
    void actionInspect();
    void actionWhois();
    void actionCopy();
    void writeClipboard(const std::string &text);
    std::string saveText(const std::string &name, const std::string &text);
    std::vector<TextAction> textActions(const std::string &name, const std::string &text);
    void actionSave();
    void actionSort();
    void actionColumns();
    void actionDetails();
    void actionOpenFiles();
    void actionShowProcess(int pid);
    void actionKill();
    void actionExpand(bool expand);
    void persist();
    ConnectionsView *connectionsView();
    void applySamples();
    void syncRecordLog();
    void flushRecordLog();
    void stopRecordLog(const std::string &reason);

    Config &m_config;
    std::string m_configPath;
    ServiceNames m_services;
    UserNames m_users;
    Resolver m_resolver;
    ViewContext m_context;
    Collector m_collector;
    Terminal m_terminal;
    Theme m_theme;

    std::vector<ViewState> m_views;
    int m_current = 0;
    std::shared_ptr<const Snapshot> m_snapshot;
    uint64_t m_sequence = 0;

    bool m_running = true;
    bool m_paused = false;
    bool m_editingFilter = false;
    LineEditor m_filterEditor;
    std::string m_filterBackup;

    std::string m_status;
    bool m_statusError = false;
    std::chrono::steady_clock::time_point m_statusTime;
    std::chrono::steady_clock::time_point m_nextLookup;

    RecordLog m_recordLog;
    bool m_recordFailed = false;

    std::vector<Hit> m_tabHits;
    std::vector<Hit> m_footerHits;
};

}
