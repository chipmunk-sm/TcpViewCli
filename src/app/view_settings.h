#pragma once

#include "app/config.h"
#include "model/data_view.h"

namespace tcpview {

SortSpec applyViewSettings(DataView &view, const ViewSettings &settings);
ViewSettings captureViewSettings(const DataView &view, const SortSpec &sort);

}
