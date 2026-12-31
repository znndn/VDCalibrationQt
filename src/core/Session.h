#pragma once
#include "core/UiTypes.h"
#include <QFile>
#include <QJsonObject>
#include <array>
#include <stdexcept>
#include <vector>

namespace vd {
using Values = std::array<double, 15>;
struct Row {
    quint32 present = 0; // 本帧确实上送的硬件 ID；补齐上一帧的数据也不改变此掩码。
    int tail = 0;
    std::vector<Values> samples; // 顺序与 Session::nodes 一致
};
struct Batch {
    double t = 0; // 自开始采集的单调秒
    QByteArray rx, tx;
    std::vector<Row> rows;
};
struct Session {
    SuitType model = SuitType::VDSuitFull;
    int width = 15;
    double hz = 100;
    QString mode = "qua", task = "view";
    QList<int> nodes;
    QJsonObject options;
    std::vector<Batch> batches;
    qsizetype size() const;
    bool captureOk() const;
    void check() const;
    void save(const QString& path) const;
    static Session load(const QString& path);
};
int nodeCount(SuitType model);
QList<int> hand(SuitType model, bool left);
QList<int> expand(SuitType model, QList<int> ids);
void require(bool condition, const QString& message);
QJsonObject json(const QByteArray& data);
void saveFile(const QString& path, const QByteArray& data);
class Recorder {
  public:
    Recorder(const QString& file, const Session& meta);
    void append(const Batch& b);
    void finish(const QJsonObject& stats = {});

  private:
    void write(const QJsonObject& obj);
    QFile file;
    qsizetype rows = 0, count = 0;
    int width, nodes;
    double last = 0;
};
Session example(QString task = "acc", int batchSize = 3);
} // namespace vd
