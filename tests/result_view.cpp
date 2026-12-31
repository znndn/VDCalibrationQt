#include "algo/Motion.h"
#include "core/Fixtures.h"
#include "protocol/Device.h"
#include "ui/ResultViewAdapter.h"
#include <algorithm>
#include <iostream>

using namespace vd;
using namespace vd::ui;
namespace {
bool badge(const ResultBundle& b, const QString& text) {
    return std::any_of(b.gates.cbegin(), b.gates.cend(),
                       [&](const auto& g) { return g.text == text; });
}
void checkDetection() {
    auto s = example("basic");
    s.options.remove("synthetic");
    auto a = analyze(s);
    auto b = buildResultBundle(s, a, s.nodes, {}, false);
    require(b.nodeGrades.value(4) == 2 && badge(b, "检测异常") && !badge(b, "校验通过") &&
                !badge(b, "检测正常") && b.pages.size() == 3,
            "hardware fault displayed as success");
    a.extra[4].setZero();
    a.extra[4](0) = 1;
    require(badge(buildResultBundle(s, a, s.nodes, {}, false), "性能下降"), "missing warning");

    // Alternate hands within one display batch, including held data and an absent node.
    s.model = SuitType::mHandPro;
    s.nodes = {0, 1, 2};
    s.batches.resize(1);
    auto& rows = s.batches[0].rows;
    rows.clear();
    for (int i = 0; i < 6; ++i) {
        Values right{}, left{};
        right[0] = i + 1;
        left[0] = 100 + i;
        rows.push_back({1u << (i % 2), i, {right, left, Values{}}});
    }
    a = Analysis{};
    a.selection.mask.assign(6, 1);
    a.selection.accepted = 6;
    a.extra[2] = Matrix::Constant(1, 3, 3);
    b = buildResultBundle(s, a, s.nodes, {}, true);
    require(b.pages.size() == 3 && b.pages.first().items.size() == 2 &&
                b.pages.first().items.at(0).spec2D.series.first().y == QVector<double>{1, 3, 5} &&
                b.pages.first().items.at(1).spec2D.series.first().y == QVector<double>{101, 103, 105},
            "held, missing or duplicated hand data in basic plot");
    require(buildLiveNodePlot(s, 0, {}).series.first().y == QVector<double>{1, 3, 5},
            "held data in live plot");
    DataViewOptions empty;
    empty.dataMenuIndex = -1;
    require(buildLiveNodePlot(s, 0, empty).series.isEmpty(), "negative channel index");
}
void checkProgress() {
    const auto s = example("gyr24000");
    Selector sel(s);
    Progress p;
    int batch = 0;
    for (const auto& b : s.batches) {
        sel.add(b);
        if (++batch % 13 == 0 || sel.result().done)
            p.snapshot(sel.result());
    }
    const auto reference = selectSamples(s);
    require(p.faces == 24 && p.counts == reference.counts && p.selected == reference.accepted &&
                p.active == reference.active && p.goal == reference.goal, "UI batch drift");
}
void checkTable() {
    for (QString task : {"acc", "static", "repairGyr", "gyr24000"}) {
        auto s = example(task);
        const auto a = analyze(s);
        auto b = buildResultBundle(s, a, s.nodes, {}, true);
        require(b.paramRows.size() == qsizetype(a.results.size()) && !b.paramRows.empty() &&
                    b.paramRows.first().last() == "只读", "offline result appears writable");
        if (task == "acc")
            require(b.paramHeaders.at(10).contains("m/s²"), "missing radius unit");
        else if (task == "static")
            require(b.paramRows.first().at(10).toDouble() > 0, "active clock missing");
        else
            require(b.paramRows.first().at(10) == "未启用", "disabled time scale shown as one");
    }
    GyroSegments pieces;
    pieces[0] = std::make_shared<Session>(example("gyr8000"));
    pieces[3] = std::make_shared<Session>(example("static"));
    for (bool timed : {true, false}) {
        auto s = joinGyro(pieces, timed, {}, -1);
        auto a = analyze(s);
        auto b = buildResultBundle(s, a, s.nodes, {}, true);
        bool timePage = std::any_of(b.pages.cbegin(), b.pages.cend(),
                                    [](const auto& p) { return p.tabTitle == "时间对比"; });
        require(timePage == timed && (b.paramRows.first().at(10) != "未启用") == timed,
                "combined time flag not reflected in view");
    }
}
} // namespace
int main() {
    try {
        checkDetection();
        checkProgress();
        checkTable();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
