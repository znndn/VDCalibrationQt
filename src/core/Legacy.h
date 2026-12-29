#pragma once
#include "protocol/Parameters.h"
namespace vd {
// MATLAB v5 / v7（非 HDF5）。数值按 MATLAB 列主序，cell 和标量 struct 不丢字段。
struct MatValue {
    int rows = 0, cols = 0;
    QList<double> data;
    QList<MatValue> cells;
    QMap<QString, MatValue> fields;
    QString text;
    // Preserve MATLAB array classes (including empty cells and logical arrays)
    // independently of the compact numeric element type chosen by the writer.
    int arrayClass = 0;
    bool logical = false;
    double scalar() const;
};
using MatFile = QMap<QString, MatValue>;
MatFile readMat(const QString& path);
void writeMat(const QString& path, const MatFile& values);
// Auto-detection is only possible with the optional Qt metadata inside Param.
Session importRecording(const MatFile& file);
Session importRecording(const MatFile& file, SuitType model, double hz, QString mode);
MatFile exportRecording(const Session& s, int chunkSize = 500);
struct LegacyParams {
    ValuesById values;
    QList<int> nodes;
    int need = 0;
    QMap<int, int> available;
    QMap<int, std::array<double, 3>> motors;
};
LegacyParams importParams(const MatFile& file);
QString describeParams(const LegacyParams& data, SuitType model);
MatFile exportParams(const Session& s, const Analysis& analysis, MatFile previous = {});
} // namespace vd
