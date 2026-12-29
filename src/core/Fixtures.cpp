#include "core/Fixtures.h"
#include "algo/Motion.h"
#include "core/Legacy.h"
#include "core/Report.h"
#include <QDir>

namespace vd {
// 构造确定性的非连续节点、负值、保留字及逐手指时间。只在内存组帧。
void interoperabilityExamples(const QString& path) {
    QDir directory(path);
    for (auto model :
         {SuitType::VDSuit, SuitType::VDSuitFull, SuitType::mHandPro, SuitType::DreamsCapX1}) {
        auto ids = model == SuitType::mHandPro ? QList<int>{0, 1} : QList<int>{1, 5, 8};
        for (auto g : groups(model, ids)) {
            QString key = directory.filePath(QString("model%1_id%2").arg(int(model)).arg(g.root));
            Matrix raw(g.ids.size(), 29);
            ValuesById values;
            int row = 0;
            for (int id : g.ids) {
                auto& p = values[id];
                for (int i = 0; i < 27; ++i) {
                    double v = (i % 2 ? -1 : 1) * (i * 37 + id + 1) / 10000.;
                    raw(row, i) = p.raw[i / 9][i % 9] = v;
                }
                p.reserved = quint16(145 + id);
                raw(row, 27) = p.reserved / 10000.;
                raw(row, 28) = p.time = 1.000000003 + id * .000000071;
                ++row;
            }
            saveFile(key + ".pack.csv", csv(raw));
            auto wire = g.read(false, nullptr) + g.read(true, nullptr);
            for (int field = 0; field <= 4; ++field)
                wire += g.write(field, values, nullptr);
            QByteArray text;
            for (char c : wire)
                text += QByteArray::number(quint8(c)) + '\n';
            saveFile(key + ".wire.csv", text);
        }
    }
    auto s = example();
    s.batches.resize(12);
    s.batches.back().rows.pop_back();
    writeMat(directory.filePath("chunks.mat"), exportRecording(s, 11));
    Matrix rows = Matrix::Zero(s.size(), 406);
    int k = 0;
    for (auto& b : s.batches)
        for (auto& r : b.rows) {
            for (int j = 0; j < s.nodes.size(); ++j)
                for (int c = 0; c < 15; ++c)
                    rows(k, s.nodes[j] * 15 + c) = r.samples[j][c];
            rows(k++, 405) = r.tail;
        }
    saveFile(directory.filePath("chunks.rows.csv"), csv(rows));
    GyroSegments segments;
    int i = 0;
    for (auto name : {"gyr8000", "gyr24000", "gyr36000", "static"})
        segments[i++] = std::make_shared<Session>(example(name));
    auto combined = joinGyro(segments, true, {.1736, .5192, .7645}, 7);
    combined.save(directory.filePath("gyroCombined.vdr"));
    report(path, combined, analyze(combined));
    // Diagnostic counterpart of mag.vdr. No second recording or parameter plan.
    auto layout = example("mag");
    layout.options["correctMagStride"] = true;
    report(path, layout, analyze(layout));
}
} // namespace vd
