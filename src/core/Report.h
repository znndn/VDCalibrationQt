#pragma once
#include "algo/Calibration.h"
namespace vd {
QString summary(const Session& s, const Analysis& analysis);
QByteArray csv(const Matrix& m);
void report(const QString& dir, const Session& s, const Analysis& analysis);
QString compare(const QString& dir, const QString& reference, bool& ok);
} // namespace vd
