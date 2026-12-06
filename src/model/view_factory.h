#pragma once

#include "model/data_view.h"

#include <memory>
#include <string>
#include <vector>

namespace tcpview {

const std::vector<std::string> &viewIds();
std::unique_ptr<DataView> createView(const std::string &id, ViewContext &context);

}
