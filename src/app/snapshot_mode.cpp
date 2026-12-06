#include "app/snapshot_mode.h"

#include "app/view_settings.h"
#include "collect/scanner.h"
#include "enrich/resolver.h"
#include "enrich/services.h"
#include "enrich/users.h"
#include "model/files_view.h"
#include "model/view_factory.h"

#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>

namespace tcpview {

int runSnapshot(const Config &config, const SnapshotRequest &request)
{
    ServiceNames services;
    UserNames users;
    Resolver resolver(config.resolveDns && request.view == "connections", 16);
    ViewContext context{services, resolver, users, config.removeTimeoutSec};
    auto view = createView(request.view, context);
    if (!view) {
        std::fprintf(stderr, "tcpview-cli: unknown view '%s'\n", request.view.c_str());
        return 2;
    }
    SortSpec sort;
    sort.column = view->defaultSortColumn();
    auto settings = config.views.find(request.view);
    if (settings != config.views.end())
        sort = applyViewSettings(*view, settings->second);
    if (request.pid > 0) {
        if (auto *files = dynamic_cast<FilesView *>(view.get()))
            files->setScope(request.pid);
    }

    view->update(std::make_shared<const Snapshot>(scanSystem()));
    if (request.view == "processes") {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        view->update(std::make_shared<const Snapshot>(scanSystem()));
    }

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (view->lookupsPending() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        view->refreshLookups();
    }

    TextFilter filter;
    filter.set(request.filter);
    auto rows = view->query(filter, sort);
    writeTable(std::cout, request.format, *view, rows);
    std::cout.flush();
    return std::cout ? 0 : 1;
}

}
