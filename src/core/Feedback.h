#pragma once
#include "protocol/Parameters.h"

namespace vd {
QString sensorName(SuitType model, int id);
QJsonObject parameterGrades(const Backup& backup);
QString detectionText(const Session& s, const Analysis& a);
QString calibrationText(const Session& s, const Analysis& a);
QString motorText(const Session& s, const Analysis& a);
} // namespace vd
