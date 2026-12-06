#include "model/view_factory.h"

#include "model/connections_view.h"
#include "model/files_view.h"
#include "model/process_view.h"

namespace tcpview {

const std::vector<std::string> &viewIds()
{
    static const std::vector<std::string> ids = {"connections", "processes", "files"};
    return ids;
}

std::unique_ptr<DataView> createView(const std::string &id, ViewContext &context)
{
    if (id == "connections")
        return std::unique_ptr<DataView>(new ConnectionsView(context));
    if (id == "processes")
        return std::unique_ptr<DataView>(new ProcessView(context));
    if (id == "files")
        return std::unique_ptr<DataView>(new FilesView(context));
    return nullptr;
}

}
