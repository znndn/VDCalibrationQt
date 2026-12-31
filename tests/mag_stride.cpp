#include "RecordModes.h"
#include "core/MagStride.h"
#include "core/Report.h"
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

using namespace vd;
static void isolated(int width, int pos, int axis, bool legacy, bool layout) {
    Session s;
    s.nodes = {1, 4};
    s.width = width;
    s.mode = width == 15 ? "qua" : "after";
    s.task = width == 15 ? "mag" : "repairMag";
    for (int k = 0; k < 2; ++k) {
        Batch b;
        b.t = 5 + .01 * k;
        Row r{18, 0, {Values{}, Values{}}};
        r.samples[pos][axis] = .1 * k;
        b.rows.push_back(r);
        s.batches.push_back(b);
    }
    auto c = compareMagStride(s);
    std::cout << width << " node=" << s.nodes[pos] << " component=" << axis
              << " legacy=" << c.legacy.accepted << " layout=" << c.layout.accepted << "\n";
    require(c.legacy.mask == std::vector<quint8>{0, quint8(legacy)} &&
                c.layout.mask == std::vector<quint8>{0, quint8(layout)} &&
                c.legacy.accepted == int(legacy) && c.layout.accepted == int(layout) &&
                !c.legacy.missing && !c.layout.missing,
            "isolated signal");
    for (auto& n : c.nodes)
        require(!n.legacy.failure.isEmpty() && !n.layout.failure.isEmpty(), "two-row fit");
}

static void fixture(QString task) {
    auto s = example(task);
    const bool repair = s.width == 10;
    auto c = compareMagStride(s);
    auto original = analyze(s);
    require(c.legacy.mask == original.selection.mask && c.legacy.mask.size() == 4665 &&
                c.layout.mask.size() == 4665 && c.legacy.done && c.layout.done &&
                c.layout.accepted == 3000 && c.legacy.accepted == (repair ? 3000 : 336) &&
                c.overlap == c.legacy.accepted && c.different == (repair ? 0 : 2664) &&
                c.firstBatch == (repair ? 0 : 167) && c.firstRow == (repair ? 0 : 499) &&
                std::abs(c.firstTime - (repair ? 0 : 5.01)) < 1e-12,
            "mask comparison");
    require(c.nodes.size() == 2 && !s.options.contains("correctMagStride"), "isolated diagnosis");
    for (size_t i = 0; i < c.nodes.size(); ++i) {
        auto& n = c.nodes[i];
        require(n.id == s.nodes.at(i) && n.legacy.failure.isEmpty() && n.layout.failure.isEmpty() &&
                    n.legacy.params == original.results.at(i).fit.params() &&
                    n.legacy.residual.rows() == 3000 && n.layout.residual.rows() == 3000,
                "common sample evaluation");
        if (repair)
            require(n.legacy.params == n.layout.params && n.legacy.corrected == n.layout.corrected,
                    "10-column control");
        else
            require(std::abs(n.legacy.radius - n.layout.radius) > 1e-6 &&
                        (n.legacy.corrected - n.layout.corrected).norm() > 1e-6 &&
                        n.legacy.rmse < 1e-12 && n.layout.rmse < 1e-12,
                    "15-column fit: different scales despite near-zero radial residuals");
    }
    QTemporaryDir dir;
    require(dir.isValid(), "temp");
    std::cout << writeMagComparison(dir.filePath("results"), s, c).toStdString();
}

static void mixedOutcome() {
    auto s = example("mag");
    for (auto& b : s.batches)
        for (auto& row : b.rows)
            for (int k = 6; k < 9; ++k)
                row.samples[0][k] = .1;
    const auto a = analyze(s);
    require(!a.complete(s) && a.rejected.contains(1) && a.results.size() == 1 &&
                a.results.front().id == 4 && summary(s, a).contains("未通过"),
            "A bad node must not hide a good one or enable a partial calibration");
    const auto c = compareMagStride(s);
    QTemporaryDir dir;
    require(dir.isValid(), "temp");
    writeMagComparison(dir.filePath("audit"), s, c);
    QDir audit(dir.filePath("audit"));
    require(audit.exists("mag.trace.csv") && audit.exists("magLayout.mask.csv") &&
                !audit.exists("mag_1.params.csv") && audit.exists("mag_1.invalidIteration.csv") &&
                audit.exists("mag_4.params.csv") && audit.exists("magLayout_4.params.csv"),
            "diagnosis artifacts");
    QFile f(audit.filePath("mag_4.corrected.csv"));
    require(f.open(QIODevice::ReadOnly) && f.readAll().count('\n') == c.legacy.accepted,
            "comparison must use the corresponding selected rows");
}

int main() {
    try {
        require(magRecordingModes("--mag-only") == QStringList{"qua"},
                "factory MAG must stop after the single QuaRawTime recording");
        require(magRecordingModes("--mag-pair") == QStringList{"qua", "after"},
                "paired MAG must record factory then repair");
        require(magRecordingModes("--detect-dynamic").isEmpty(), "magnetic detection is separate");
        isolated(15, 1, 6, false, true);
        isolated(15, 0, 1, true, false);
        isolated(10, 1, 6, true, true);
        isolated(10, 0, 1, false, false);
        fixture("mag");
        fixture("repairMag");
        mixedOutcome();
    } catch (const std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
