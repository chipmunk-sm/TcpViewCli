#pragma once

#include "model/data_view.h"

namespace tcpview {

class FilesView : public DataView {
public:
    enum Columns {
        ColPid,
        ColProcess,
        ColUser,
        ColFd,
        ColType,
        ColInode,
        ColInfo,
        ColTarget,
        ColCount
    };

    explicit FilesView(ViewContext &context);

    const char *id() const override { return "files"; }
    const char *title() const override { return "Files"; }
    std::string summary() const override;
    std::string details(const Row &row) const override;
    int pidOf(const Row &row) const override;
    bool needsEverySnapshot() const override { return false; }
    std::string inspectLabel() const override { return "Process"; }
    int defaultSortColumn() const override { return -1; }

    void setScope(int pid);
    int scope() const { return m_scopePid; }
    bool scoped() const;

protected:
    void buildRows(const Snapshot &snapshot) override;

private:
    int m_scopePid = 0;
    int m_processes = 0;
    int m_unknown = 0;
    bool m_scopeMissing = false;
};

}
