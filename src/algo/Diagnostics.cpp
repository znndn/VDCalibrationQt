#include "algo/Diagnostics.h"
#include <cmath>
#include <numbers>

namespace vd {
int parameterGrade(const Nine& p, int kind, bool glove) {
    bool bias = false;
    double diag = 0, cross = 0, maxAcc = -1;
    for (int i = 0; i < 3; ++i) {
        bias |= p[i] != 0;
        diag = std::max(diag, std::abs(p[3 + i] - 1));
        cross = std::max(cross, std::abs(p[6 + i]));
        maxAcc = std::max(maxAcc, p[6 + i]);
    }
    // cc_bad_mini 的 ACC 通过分支是 abs(cross < 0.1)，负交叉项也会通过。
    if (bias && diag < (kind == 0 ? .1 : .5) && (kind == 0 ? maxAcc : cross) < .1)
        return 0;
    if (!bias && diag == 0 && cross == 0)
        return 1;
    if (diag >= .5 || (kind == 1 ? (glove ? cross > .1 : cross >= .1) : cross >= .2))
        return 2;
    return 0;
}
static bool jumps(const Eigen::VectorXd& d, double proportion) {
    Eigen::VectorXd values = d.tail(d.size() - 1) - d.head(d.size() - 1);
    // 原 kmeans 的中心差门限为 20000，物理量正常范围内不可能触发。
    if (values.maxCoeff() - values.minCoeff() <= 20000)
        return false;
    Vec centers(values.minCoeff(), values.mean(), values.maxCoeff());
    Eigen::Vector3i count;
    for (int step = 0; step < 100; ++step) {
        count.setZero();
        Vec sums = Vec::Zero();
        for (double v : values) {
            Eigen::Index idx;
            (centers.array() - v).abs().minCoeff(&idx);
            sums[idx] += v;
            ++count[idx];
        }
        Vec prev = centers;
        for (int j = 0; j < 3; ++j)
            if (count[j])
                centers[j] = sums[j] / count[j];
        if (prev == centers)
            break;
    }
    return centers.maxCoeff() - centers.minCoeff() > 20000 &&
           1 - double(count.maxCoeff()) / d.size() > proportion;
}
static bool hardware(const Matrix& m, int kind, Matrix& counts) {
    int n = int(m.rows());
    bool bad = !kind && jumps(m.rowwise().norm(), .05);
    for (int i = 0; i < 3; ++i) {
        auto x = m.col(i);
        // diff(diff(x)) compares to exact zero. Preserve both subtractions.
        Eigen::VectorXd dx = x.tail(n - 1) - x.head(n - 1);
        Eigen::VectorXd dd = dx.tail(n - 2) - dx.head(n - 2);
        counts(0, kind * 3 + i) = (dd.array() == 0).count();
        counts(1, kind * 3 + i) = (dd.array().abs() > 20000).count();
        bad |= counts(0, kind * 3 + i) > .7 * n || counts(1, kind * 3 + i) > .3 * n ||
               (kind && jumps(x, kind == 1 ? .2 : .05));
    }
    return bad;
}
static Vec trimmed(const Matrix& m) {
    Vec bias;
    auto k = m.rows() / 10;
    for (int i = 0; i < 3; ++i) {
        Eigen::VectorXd v = m.col(i);
        std::sort(v.data(), v.data() + v.size());
        bias[i] = std::abs(v.segment(k, v.size() - 2 * k).mean());
    }
    return bias / (.07 * std::numbers::pi / 180);
}
Analysis diagnose(const Session& s) {
    require(s.task == "basic" || s.task == "detectDynamic" || s.task == "detectStatic",
            "未知检测任务");
    require(s.mode == (s.task == "basic" ? "before" : "after"), "检测数据模式不符");
    Analysis a;
    a.selection = selectSamples(s);
    auto& sel = a.selection;
    require(sel.accepted >= 4, "数据不足，检查静置、磁场变化和节点");
    require(replayComplete(s, sel), "检测未完成、采集中断或缺帧，无法给出等级");
    // In basic detection, measure differences on fresh rows of each hand.
    // Static and dynamic selectors already require complete (possibly paired)
    // rows and replayComplete rejects any missing sample.
    quint32 online = 0, continuous = ~quint32{};
    std::array<Selection, 2> fresh;
    const bool hands = s.model == SuitType::mHandPro && s.task == "basic";
    if (s.task == "basic") {
        quint32 masks[2] = {};
        if (hands)
            for (int side : {0, 1}) {
                for (int id : hand(s.model, side == 1))
                    masks[side] |= 1u << id;
                fresh[side].mask.resize(sel.mask.size());
            }
        size_t row = 0;
        for (auto& b : s.batches)
            for (auto& r : b.rows) {
                if (sel.mask[row]) {
                    online |= r.present;
                    if (!hands || !r.present)
                        continuous &= r.present;
                    else
                        for (int side : {0, 1})
                            if (r.present & masks[side]) {
                                continuous &= r.present | ~masks[side];
                                fresh[side].mask[row] = 1;
                                ++fresh[side].accepted;
                            }
                }
                ++row;
            }
        continuous &= online;
    }
    QStringList grades{"正常", "性能下降", "异常", "缺失", "无法评级"};
    for (int id : s.nodes) {
        Matrix level = Matrix::Constant(1, 3, -1);
        const auto& nodeSel = hands ? fresh[hand(s.model, true).contains(id) ? 1 : 0] : sel;
        if (!(continuous & (1u << id)) || nodeSel.accepted < 4) {
            bool partial = online & (1u << id);
            level.setConstant(partial ? 4 : 3);
            a.rejected[id] = partial ? "检测窗口内有效样本不足或部分行缺失，不能使用补帧数据"
                                     : "检测窗口内无数据";
        } else if (s.task == "basic") {
            Matrix counts(2, 9);
            for (int j = 0; j < 3; ++j)
                level(j) = hardware(samples(s, nodeSel, id, j * 3), j, counts) ? 2 : 0;
            a.metrics[id] = std::move(counts);
        } else if (s.task == "detectStatic") {
            Eigen::ArrayXd delta = (samples(s, sel, id, 0).rowwise().norm().array() - 9.8).abs();
            Vec gyro = trimmed(samples(s, sel, id, 3));
            double gb = gyro.maxCoeff();
            Matrix values(1, 5);
            values << (delta > .2).count(), (delta > .4).count(), gyro.transpose();
            level(0) = values(1) > 60 ? 2 : values(0) > 60 ? 1 : 0;
            level(1) = gb > 30 ? 2 : gb > 10 ? 1 : 0;
            a.metrics[id] = std::move(values);
        } else {
            try {
                auto m = samples(s, sel, id, 6);
                auto fit = fitOffset(m, true);
                Eigen::ArrayXd delta = m.rowwise().norm() - fit.corrected.rowwise().norm();
                double sd = std::sqrt((delta - delta.mean()).square().sum() / (delta.size() - 1));
                require(std::isfinite(sd), "磁场模长差无效");
                Matrix values(1, 5);
                values << fit.bias.transpose(), sd, fit.normStd();
                a.metrics[id] = std::move(values);
                level(2) = sd > .02 ? 2 : sd > .01 ? 1 : 0;
            } catch (const std::runtime_error& e) {
                level(2) = 4;
                a.rejected[id] = QString::fromUtf8(e.what());
            }
        }
        QString text = QString("ID %1").arg(id);
        for (int j = 0; j < 3; ++j)
            if (level(j) >= 0)
                text += "  " + QStringList{"ACC", "GYR", "MAG"}[j] + " " + grades[int(level(j))];
        if (a.metrics.contains(id)) {
            const auto& v = a.metrics[id];
            if (s.task == "detectStatic")
                text += QString("   ACC 偏差超过 0.2 / 0.4 的行数 %1 / %2   GYR 截尾均值绝对值 %3, "
                                "%4, %5 AD")
                            .arg(v(0))
                            .arg(v(1))
                            .arg(v(2))
                            .arg(v(3))
                            .arg(v(4));
            else if (s.task == "detectDynamic")
                text += QString("   模长差标准差 %1 G   修正后模长标准差 %2 G").arg(v(3)).arg(v(4));
            else
                text += QString("   二阶差分为零 / 大跳变的单轴最大行数 %1 / %2")
                            .arg(v.row(0).maxCoeff())
                            .arg(v.row(1).maxCoeff());
        }
        a.warnings << text;
        a.extra[id] = level;
    }
    return a;
}
} // namespace vd
