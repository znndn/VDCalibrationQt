#pragma once
#include "protocol/Parameters.h"

namespace vd {
// One reversible factory test on the selected Full group, never a fitted calibration.
struct Probe {
    Plan plan;
    QJsonObject document;
};
Probe previewProbe(const Backup& baseline, const QString& hash, const QString& file, int node,
                   const QString& mode);
Probe readProbe(const Backup& baseline, const QString& hash, const QString& file);
void claimProbe(const Probe& probe, const QString& file, bool restore, const QString& token);
} // namespace vd
