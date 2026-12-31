#pragma once
#include <QStringList>

namespace vd {
// Factory MAG uses QuaRawTime. Only the paired run requests a second, calibrated stream.
inline QStringList magRecordingModes(const QString& flag) {
    if (flag == "--mag-only")
        return {"qua"};
    if (flag == "--mag-pair")
        return {"qua", "after"};
    return {};
}
} // namespace vd
