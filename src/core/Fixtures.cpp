#include "core/Fixtures.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include "core/Legacy.h"
#include "core/Report.h"
#include <Eigen/Cholesky>
#include <QDir>
#include <QJsonArray>
#include <numbers>

namespace vd {
static void parameterGrid(const QDir& directory) {
    Matrix raw(216, 10), flags(216, 3);
    int i = 0;
    for (bool glove : {false, true})
        for (double bias : {0., .001})
            for (double diagonal : {.5, .91, 1., 1.1, 1.49, 1.5})
                for (double cross : {-.25, -.2, -.1, -.099, 0., .099, .1, .2, .25}) {
                    Nine p = identity;
                    p[0] = bias;
                    p[4] = diagonal;
                    p[8] = cross;
                    raw(i, 0) = glove;
                    for (int j = 0; j < 9; ++j)
                        raw(i, j + 1) = p[j];
                    for (int kind = 0; kind < 3; ++kind)
                        flags(i, kind) = parameterGrade(p, kind, glove) != 0;
                    ++i;
                }
    saveFile(directory.filePath("parameter-grid.source.csv"), csv(raw));
    saveFile(directory.filePath("parameter-grid.grade.csv"), csv(flags));
}
// Exercise every nonempty subset of the three speeds and rest, with nonzero
// independent clock origins, unequal sample counts and off-axis perturbations.
static void gyroGrid(const QDir& directory) {
    std::array<Matrix, 4> segments;
    Matrix input(0, 6);
    const std::array<double, 3> measured{.1736, .5192, .7645};
    for (int k = 0; k < 4; ++k) {
        int n = 85 + 11 * k;
        auto& m = segments[k];
        m.resize(n, 5);
        for (int i = 0; i < n; ++i) {
            const double z = 1 - (2. * i + 1) / n, rad = std::sqrt(1 - z * z),
                         phi = i * 2.399963229728653;
            double x = rad * std::cos(phi), y = rad * std::sin(phi);
            const double v = k == 3 ? 0. : measured[k];
            m.row(i) << .001 + v * (1.02 * x + .011 * y) + .00009 * std::sin(5 * phi),
                -.003 + v * (.008 * x + .98 * y + .013 * z) + .00007 * std::cos(3 * phi),
                .002 + v * (.017 * y + 1.015 * z) + .00005 * std::sin(7 * phi),
                (5 - k) * 7. + .01 * i + .00004 * std::sin(phi), 3.25 * k + .009997 * i;
        }
        input.conservativeResize(input.rows() + n, 6);
        input.bottomRows(n).col(0).setConstant(k + 1);
        input.bottomRows(n).rightCols(5) = m;
    }
    saveFile(directory.filePath("gyro-grid.source.csv"), csv(input));
    Matrix expected(60, 18);
    int row = 0;
    for (int mask = 1; mask < 16; ++mask)
        for (int time = 0; time < 2; ++time)
            for (int custom = 0; custom < 2; ++custom) {
                GyroData d;
                for (int k = 0; k < 4; ++k)
                    if (mask & (1 << k))
                        d.segments[k] = segments[k];
                d.time = time;
                if (custom)
                    d.measured = measured;
                auto f = gyro(d);
                expected.row(row++) << mask, time, custom, f.rate, f.bias.transpose(), f.w.row(0),
                    f.w.row(1), f.w.row(2), f.rmse(false), f.rmse(true);
            }
    saveFile(directory.filePath("gyro-grid.result.csv"), csv(expected));
}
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
    gyroGrid(directory);
    parameterGrid(directory);
    for (auto model :
         {SuitType::VDSuit, SuitType::VDSuitFull, SuitType::mHandPro, SuitType::DreamsCapX1}) {
        streamExamples(directory, model);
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
    // Generate raw measurements whose old (nonidentity) calibration recovers the
    // known ten-turn motion. Both tools must apply the stored coefficients first.
    Nine old{.0012, -.0023, .0056, 1.012, .983, 1.034, .009, -.021, .015};
    QJsonArray oldG;
    for (double value : old)
        oldG.append(value);
    spin.options["oldG"] = oldG;
    const auto factor = symmetric(old).ldlt();
    for (auto& b : spin.batches) {
        auto& v = b.rows.front().samples.front();
        Vec raw = factor.solve(Vec(v[3] - old[0], v[4] - old[1], v[5] - old[2]));
        std::copy_n(raw.data(), 3, v.begin() + 3);
    }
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
