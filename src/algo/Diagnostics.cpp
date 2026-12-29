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
static bool hardware(const Matrix& m, int kind) {
    int n = int(m.rows());
    if (!kind && jumps(m.rowwise().norm(), .05))
        return true;
    for (int i = 0; i < 3; ++i) {
        auto x = m.col(i);
        Eigen::VectorXd dd = x.tail(n - 2) - 2 * x.segment(1, n - 2) + x.head(n - 2);
        if ((dd.array() == 0).count() > .7 * n || (dd.array().abs() > 20000).count() > .3 * n)
            return true;
        if (kind && jumps(x, kind == 1 ? .2 : .05))
            return true;
    }
    return false;
}
static double trimmed(const Matrix& m) {
    double worst = 0;
    auto k = m.rows() / 10;
    for (int i = 0; i < 3; ++i) {
        Eigen::VectorXd v = m.col(i);
        std::sort(v.data(), v.data() + v.size());
        worst = std::max(worst, std::abs(v.segment(k, v.size() - 2 * k).mean()));
    }
    return worst / (.07 * std::numbers::pi / 180);
}
Analysis diagnose(const Session& s) {
    Analysis a;
    a.selection = selectSamples(s);
    auto& sel = a.selection;
    require(sel.accepted >= 4, "数据不足，检查静置、磁场变化和节点");
    if (s.task != "basic" && !sel.done)
        a.warnings << "未达到检测结束条件，仅作参考";
    quint32 online = 0;
    for (auto& b : s.batches)
        for (auto& r : b.rows)
            online |= r.present;
    QStringList grades{"正常", "性能下降", "异常", "缺失"};
    for (int id : s.nodes) {
        Matrix level = Matrix::Constant(1, 3, -1);
        if (!(online & (1u << id)))
            level.setConstant(3);
        else if (s.task == "basic") {
            for (int j = 0; j < 3; ++j)
                level(j) = hardware(samples(s, sel, id, j * 3), j) ? 2 : 0;
        } else if (s.task == "detectStatic") {
            Eigen::ArrayXd delta = (samples(s, sel, id, 0).rowwise().norm().array() - 9.8).abs();
            double gb = trimmed(samples(s, sel, id, 3));
            level(0) = (delta > .4).count() > 60 ? 2 : (delta > .2).count() > 60 ? 1 : 0;
            level(1) = gb > 30 ? 2 : gb > 10 ? 1 : 0;
        } else {
            try {
                auto m = samples(s, sel, id, 6);
                auto fit = sphere(m, true, true);
                Eigen::ArrayXd delta = m.rowwise().norm() - fit.corrected.rowwise().norm();
                double sd = std::sqrt((delta - delta.mean()).square().sum() / (delta.size() - 1));
                level(2) = sd > .02 ? 2 : sd > .01 ? 1 : 0;
            } catch (std::exception&) {
                level(2) = 2;
                a.warnings << QString("ID %1 磁场方向不足或拟合失败").arg(id);
            }
        }
        QString text = QString("ID %1").arg(id);
        for (int j = 0; j < 3; ++j)
            if (level(j) >= 0)
                text += "  " + QStringList{"ACC", "GYR", "MAG"}[j] + " " + grades[int(level(j))];
        a.warnings << text;
        a.extra[id] = level;
    }
    return a;
}
} // namespace vd
