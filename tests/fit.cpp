#include "algo/Calibration.h"
#include <iostream>
using namespace vd;
static void checkFullColdStart() {
    for (QString task : {"gyr24000", "static", "acc"}) {
        auto cold = example(task, 1);
        for (int i = 0; i < 5; ++i) {
            auto& row = cold.batches[i].rows.front();
            row.present &= ~(1u << cold.nodes.back());
            row.samples.back() = {};
        }
        auto reference = cold;
        for (int i = 0; i < 5; ++i)
            reference.batches[i].rows.front().present |= 1u << cold.nodes.back();
        Selector live(cold);
        for (int i = 0; i < 200; ++i)
            live.add(cold.batches[i]);
        require(live.result().initialized == 200 && live.result().missing == 5,
                "Full delayed glove must not shift the initialization window");
        const auto actual = selectSamples(cold);
        const auto expected = selectSamples(reference);
        require(expected.done && actual.mask == expected.mask && actual.counts == expected.counts &&
                    actual.missing == 5 && !replayComplete(cold, actual),
                "match original x0 and selection, but reject incomplete device data");
    }
}
int main() {
    try {
        checkFullColdStart();
        auto s = example();
        auto a = analyze(s);
        auto& sel = a.selection;
        require(sel.faces == 24 && sel.accepted == 1199 * 3 && a.results.size() == 2,
                QString("选择 %1 面 %2 行").arg(sel.faces).arg(sel.accepted));
        require(a.results[0].fit.rmse(true) < .002 && a.results[1].fit.w(0, 1) < -.01,
                "交叉项或残差");
        auto& f = a.results[0].fit;
        Vec test;
        test << .15, 9.8 * .97 - .16, .02;
        test[0] += .012 * 9.8;
        test[2] += .007 * 9.8;
        require((f.w * test + f.bias - Vec(0, 9.8, 0)).norm() < .002, "独立方向三轴误差");
        auto v = example("acc", 1);
        require(analyze(v).selection.accepted == 1199, "逐帧计数");
        auto flat = example("acc");
        for (auto& batch : flat.batches)
            for (auto& row : batch.rows)
                for (auto& sample : row.samples)
                    std::fill_n(sample.begin(), 6, 1.);
        auto none = selectSamples(flat);
        require(none.initialized == 201 && !none.done && !none.accepted,
                "strict zero sigma gate or initialization count changed");
        require(selectSamples(example("repairAcc")).accepted == 897 &&
                    selectSamples(example("static")).accepted == 1002,
                "six-face final batch vs stationary row cutoff");
        try {
            sphere(Matrix::Ones(40, 3));
            return 2;
        } catch (const std::exception&) {
        }
        try {
            sphere(Matrix::Constant(40, 3, NAN));
            return 3;
        } catch (const std::exception&) {
        }
        auto m = example("mag");
        auto mag = selectSamples(m);
        m.options["correctMagStride"] = true;
        require(mag.mask != selectSamples(m).mask, "非连续节点应暴露 MAG 差异");
    } catch (std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
