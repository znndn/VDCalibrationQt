#include "core/Fixtures.h"
#include "algo/Motion.h"
#include "core/Legacy.h"
#include "core/Report.h"
#include <QDir>
#include <QJsonArray>
#include <numbers>

namespace vd {
Session motorExample(int turns, double scale) {
    require(turns == 5 || turns == 10, "电机示例仅支持 5 或 10 圈");
    Session s;
    s.task = "motor";
    s.nodes = {1};
    s.options = {{"synthetic", true},
                 {"circles", turns},
                 {"motorId", 1},
                 {"speed", 24000},
                 {"oldG", QJsonArray{0, 0, 0, 1, 1, 1, 0, 0, 0}}};
    // 100 Hz, 1 s rest at each end, 600 intervals at pi/3 rad/s per revolution.
    for (int i = 0; i <= 200 + 600 * turns; ++i) {
        Batch b;
        b.t = i * .01;
        Values v{};
        if (i > 100 && i <= 100 + 600 * turns)
            v[5] = std::numbers::pi / 3 * scale;
        v[9] = b.t;
        v[10] = i * .00998;
        v[11] = 1;
        b.rows.push_back({2, i % 256, {v}});
        s.batches.push_back(std::move(b));
    }
    return s;
}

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
    auto spin = motorExample(10);
    report(path, spin, analyze(spin));
    spin.save(directory.filePath("motor.vdr"));
    auto angle = example();
    angle.task = "angle";
    angle.batches.resize(14);
    // Non-commuting rotations at MATLAB rows 10 and end-10 (32 of 42).
    for (auto& sample : angle.batches[3].rows[0].samples)
        sample[11] = sample[12] = std::sqrt(.5);
    for (auto& sample : angle.batches[10].rows[1].samples)
        sample[11] = sample[14] = std::sqrt(.5);
    report(path, angle, analyze(angle));
    angle.save(directory.filePath("angle.vdr"));
}
} // namespace vd
