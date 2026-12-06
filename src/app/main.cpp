#include "app/config.h"
#include "app/snapshot_mode.h"
#include "collect/root_helper.h"
#include "enrich/resolver.h"
#include "enrich/services.h"
#include "enrich/users.h"
#include "model/view_factory.h"
#include "ui/app.h"

#include <unistd.h>

#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef TCPVIEW_VERSION
#define TCPVIEW_VERSION "dev"
#endif

using namespace tcpview;

namespace {

void printUsage()
{
    std::printf(
        "Usage: tcpview-cli [options]\n"
        "\n"
        "Interactive viewer of network connections, processes and open files for Linux.\n"
        "\n"
        "Options:\n"
        "  -v, --view <name>       Start view: connections, processes, files\n"
        "  -p, --pid <pid>         Show open files of one process (files view)\n"
        "  -n, --no-dns            Do not resolve host names\n"
        "  -i, --interval <ms>     Refresh interval in milliseconds (default 1000)\n"
        "  -t, --timeout <sec>     Keep removed connections for <sec> seconds (default 10)\n"
        "  -f, --filter <regex>    Initial filter\n"
        "  -s, --sort <column>     Sort column key of the view (see --columns)\n"
        "  -r, --reverse           Reverse sort order\n"
        "      --once              Print the view as a text table and exit\n"
        "      --json              Print the view as JSON and exit\n"
        "      --csv               Print the view as CSV and exit\n"
        "      --columns           List column keys of every view and exit\n"
        "      --no-mouse          Disable mouse support\n"
        "  -c, --config <path>     Configuration file (default %s)\n"
        "  -h, --help              Show this help\n"
        "  -V, --version           Show version\n",
        Config::defaultPath().c_str());
}

bool parseInt(const char *text, int &value)
{
    if (!text || !*text)
        return false;
    char *end = nullptr;
    long v = std::strtol(text, &end, 10);
    if (*end != 0 || v < 0 || v > 100000000)
        return false;
    value = static_cast<int>(v);
    return true;
}

struct ColumnCatalog {
    ServiceNames services;
    UserNames users;
    Resolver resolver{false};
    ViewContext context{services, resolver, users, 0};

    bool hasColumn(const std::string &view, const std::string &key)
    {
        auto instance = createView(view, context);
        return instance && columnIndex(instance->columns(), key) >= 0;
    }

    void print()
    {
        for (const auto &id : viewIds()) {
            auto view = createView(id, context);
            std::printf("%s:\n", id.c_str());
            for (const auto &column : view->columns())
                std::printf("  %-16s %s%s\n", column.key.c_str(), column.title.c_str(), column.visible ? "" : " (hidden)");
        }
    }
};

}

int main(int argc, char *argv[])
{
    std::setlocale(LC_ALL, "");

    if (argc >= 3 && std::strcmp(argv[1], "--root-helper") == 0) {
        int interval = 1000;
        if (argc >= 5 && std::strcmp(argv[3], "--interval") == 0)
            parseInt(argv[4], interval);
        return runRootHelper(argv[2], interval);
    }

    std::string configPath = Config::defaultPath();
    for (int i = 1; i < argc; ++i) {
        if ((std::strcmp(argv[i], "-c") == 0 || std::strcmp(argv[i], "--config") == 0) && i + 1 < argc)
            configPath = argv[i + 1];
    }

    Config config;
    std::string error;
    if (!config.load(configPath, error) && !error.empty()) {
        std::fprintf(stderr, "tcpview-cli: %s\n", error.c_str());
        return 2;
    }

    AppOptions options;
    SnapshotRequest request;
    bool snapshot = false;
    bool viewGiven = false;
    std::string sortKey;
    bool reverse = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto needValue = [&](const char *name) -> const char * {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "tcpview-cli: %s requires a value\n", name);
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        } else if (arg == "-V" || arg == "--version") {
            std::printf("tcpview-cli %s\n", TCPVIEW_VERSION);
            return 0;
        } else if (arg == "--columns") {
            ColumnCatalog().print();
            return 0;
        } else if (arg == "-v" || arg == "--view") {
            config.startView = needValue("--view");
            viewGiven = true;
        } else if (arg == "-p" || arg == "--pid") {
            const char *value = needValue("--pid");
            if (!parseInt(value, options.pid) || options.pid <= 0) {
                std::fprintf(stderr, "tcpview-cli: invalid pid '%s'\n", value);
                return 2;
            }
        } else if (arg == "-n" || arg == "--no-dns") {
            config.resolveDns = false;
        } else if (arg == "-i" || arg == "--interval") {
            const char *value = needValue("--interval");
            if (!parseInt(value, config.intervalMs) || config.intervalMs < 100) {
                std::fprintf(stderr, "tcpview-cli: invalid interval '%s' (minimum 100)\n", value);
                return 2;
            }
        } else if (arg == "-t" || arg == "--timeout") {
            const char *value = needValue("--timeout");
            if (!parseInt(value, config.removeTimeoutSec)) {
                std::fprintf(stderr, "tcpview-cli: invalid timeout '%s'\n", value);
                return 2;
            }
        } else if (arg == "-f" || arg == "--filter") {
            options.filter = needValue("--filter");
        } else if (arg == "-s" || arg == "--sort") {
            sortKey = needValue("--sort");
        } else if (arg == "-r" || arg == "--reverse") {
            reverse = true;
        } else if (arg == "--once") {
            snapshot = true;
            request.format = ExportFormat::Text;
        } else if (arg == "--json") {
            snapshot = true;
            request.format = ExportFormat::Json;
        } else if (arg == "--csv") {
            snapshot = true;
            request.format = ExportFormat::Csv;
        } else if (arg == "--no-mouse") {
            config.mouse = false;
        } else if (arg == "-c" || arg == "--config") {
            needValue("--config");
        } else {
            std::fprintf(stderr, "tcpview-cli: unknown option '%s'\n", arg.c_str());
            printUsage();
            return 2;
        }
    }

    if (options.pid > 0 && !viewGiven)
        config.startView = "files";
    bool known = false;
    for (const auto &id : viewIds())
        known = known || id == config.startView;
    if (!known) {
        if (viewGiven) {
            std::fprintf(stderr, "tcpview-cli: unknown view '%s'\n", config.startView.c_str());
            return 2;
        }
        config.startView = "connections";
    }

    if (!sortKey.empty() || reverse) {
        ViewSettings &settings = config.views[config.startView];
        if (!sortKey.empty()) {
            if (!ColumnCatalog().hasColumn(config.startView, sortKey)) {
                std::fprintf(stderr, "tcpview-cli: unknown sort column '%s' for view %s (see --columns)\n",
                             sortKey.c_str(), config.startView.c_str());
                return 2;
            }
            settings.sortColumn = sortKey;
            settings.hasSort = true;
        }
        settings.descending = reverse;
    }

    if (snapshot) {
        request.view = config.startView;
        request.filter = options.filter;
        request.pid = options.pid;
        return runSnapshot(config, request);
    }

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        std::fprintf(stderr, "tcpview-cli: a terminal is required, use --once, --json or --csv for output to a pipe\n");
        return 2;
    }

    App app(config, configPath, options);
    return app.run();
}
