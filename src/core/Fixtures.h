#pragma once
#include "core/Session.h"
#include <QDir>
namespace vd {
void streamExamples(const QDir& directory, SuitType model);
Session motorExample(int turns, double scale = 1.);
void interoperabilityExamples(const QString& path);
} // namespace vd
