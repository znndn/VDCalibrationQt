#include "algo/Calibration.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include <Eigen/Eigenvalues>
#include <Eigen/QR>
#include <cmath>
namespace vd {
Nine Fit::params() const {
    return {bias[0], bias[1], bias[2], w(0, 0), w(1, 1), w(2, 2), w(0, 1), w(0, 2), w(1, 2)};
}
double Fit::rmse(bool after) const {
    auto& m = after ? corrected : input;
    require(m.rows() > 0 && m.rows() == targets.rows(), "无有效残差样本");
    return std::sqrt((m.rowwise().norm() - targets).squaredNorm() / m.rows());
}
double Fit::normStd() const {
    require(corrected.rows() > 1 && corrected.cols() == 3, "模长标准差样本不足");
    Eigen::VectorXd m = corrected.rowwise().norm();
    return std::sqrt((m.array() - m.mean()).square().sum() / (m.rows() - 1));
}
Mat symmetric(const Nine& p) {
    Mat m;
    m << p[3], p[6], p[7], p[6], p[4], p[8], p[7], p[8], p[5];
    return m;
}
Matrix samples(const Session& s, const Selection& sel, int id, int col, int count) {
    auto i = s.nodes.indexOf(id);
    require(i >= 0 && col >= 0 && count > 0 && col + count <= s.width &&
                sel.mask.size() == size_t(s.size()),
            "记录布局与所需列不符");
    Matrix data(sel.accepted, count);
    int k = 0;
    size_t n = 0;
    for (auto& b : s.batches)
        for (auto& r : b.rows)
            if (sel.mask[n++]) {
                require(k < sel.accepted && i < qsizetype(r.samples.size()),
                        "样本数或节点列不一致");
                for (int j = 0; j < count; ++j)
                    data(k, j) = r.samples[i][col + j];
                ++k;
            }
    require(k == sel.accepted && data.allFinite(), "无效入选数据");
    return data;
}
static Eigen::VectorXd solve(const Matrix& x, const Eigen::VectorXd& y) {
    require(x.rows() >= x.cols() && x.allFinite() && y.allFinite(), "有效样本不足或存在非有限值");
    // 原式 (X'X)^-1 X'y。列主元 QR 避免显式求逆，并在秩不足时停止。
    Eigen::ColPivHouseholderQR<Matrix> qr(x);
    qr.setThreshold(1e-11);
    require(qr.rank() == x.cols(), "方向覆盖不足或拟合病态，请重新采集不同朝向");
    return qr.solve(y);
}
static void ellipsoid(Fit& f, bool gyr, bool multi) {
    Matrix current = f.input;
    const auto n = current.rows();
    f.iterations.resize(15, 4);
    for (int k = 0; k < 5; ++k) {
        Matrix x(n, multi ? 10 : 9);
        x.leftCols(3) = current.array().square();
        x.col(3) = 2 * current.col(0).cwiseProduct(current.col(1));
        x.col(4) = 2 * current.col(0).cwiseProduct(current.col(2));
        x.col(5) = 2 * current.col(1).cwiseProduct(current.col(2));
        x.middleCols(6, 3) = 2 * current;
        if (multi)
            x.col(9) = f.targets;
        auto w = solve(x, Eigen::VectorXd::Ones(n));
        if (w[0] < 0)
            w = -w;
        Mat a;
        a << w[0], w[3], w[4], w[3], w[1], w[5], w[4], w[5], w[2];
        Eigen::SelfAdjointEigenSolver<Mat> eigen(a);
        require(eigen.info() == Eigen::Success, "椭球特征值计算失败");
        if (eigen.eigenvalues().minCoeff() <= 1e-12)
            throw EllipsoidError(k + 1);
        // Orthogonal.m 的实对称正定平方根；按列向量左乘依次合并。
        Mat step = eigen.operatorSqrt();
        Vec b = step.colPivHouseholderQr().solve(w.segment<3>(6));
        f.iterations.block<3, 3>(k * 3, 0) = step;
        f.iterations.block<3, 1>(k * 3, 3) = b;
        current = (current * step.transpose()).rowwise() + b.transpose();
        f.bias = step * f.bias + b;
        f.w = step * f.w;
    }
    // MATLAB 的 ACC/MAG 用行向量乘 mw'，GYR 直接乘 mw，迭代乘积不保证对称。
    Matrix normed = gyr ? Matrix(f.input * f.w) : current;
    if (gyr)
        normed.rowwise() += f.bias.transpose();
    Eigen::VectorXd lengths = normed.rowwise().norm();
    require(lengths.minCoeff() > 1e-12, "校准向量退化");
    double scale = multi ? (f.targets.array() / lengths.array()).mean() : f.radius / lengths.mean();
    f.w *= scale;
    f.bias *= scale;
    Mat apply = gyr ? f.w : Mat(f.w.transpose());
    f.corrected = (f.input * apply).rowwise() + f.bias.transpose();
    require(f.corrected.allFinite(), "校准输出非有限");
}
static Fit sphereModel(const Matrix& data, bool mag, bool offset) {
    require(data.cols() == 3 && data.rows() >= 4 && data.allFinite(), "请提供有效的三轴样本");
    Fit f;
    f.input = data;
    f.radius = 9.8;
    if (mag || offset) {
        Matrix x(data.rows(), 4);
        x.leftCols(3) = (mag ? -2 : 2) * data;
        x.col(3).setOnes();
        Eigen::VectorXd y = data.rowwise().squaredNorm();
        if (!mag)
            y = (9.8 * 9.8 - y.array()).matrix();
        auto p = solve(x, y);
        if (mag)
            f.radius = std::sqrt(p[3] + p.head<3>().squaredNorm());
        require(std::isfinite(f.radius) && f.radius > 0, "球心拟合无效");
        if (offset) {
            f.bias = p.head<3>();
            f.corrected = data.rowwise() + f.bias.transpose();
            require(f.corrected.allFinite(), "偏置修正输出无效");
        }
    }
    f.targets = Eigen::VectorXd::Constant(data.rows(), f.radius);
    return f;
}
Fit fitOffset(const Matrix& data, bool mag) { return sphereModel(data, mag, true); }
Fit sphere(const Matrix& data, bool mag, bool repair) {
    Fit f = sphereModel(data, mag, repair);
    if (repair)
        require(f.normStd() <= .2, "二次校准模长标准差超过 0.2，禁止合并");
    else
        ellipsoid(f, false, false);
    return f;
}
double timeScale(const Matrix& t) {
    require(t.cols() == 2 && t.rows() > 1 && t.allFinite(), "时间样本不足");
    Matrix x(t.rows(), 2);
    x.col(0) = t.col(1);
    x.col(1).setOnes();
    double r = solve(x, t.col(0))[0];
    require(std::isfinite(r) && r > 0, "时间比例无效，请检查回绕和时钟");
    return r;
}
Matrix GyroData::relativeTimes() const {
    // MATLAB subtracts each segment's own first selected pair before concatenation.
    Eigen::Index count = 0;
    for (const auto& m : segments)
        count += m.rows();
    Matrix result(count, 2);
    Eigen::Index offset = 0;
    for (const auto& m : segments) {
        if (!m.rows())
            continue;
        require(m.cols() == 5, "缺少主机或传感器时间");
        result.middleRows(offset, m.rows()) = m.rightCols(2).rowwise() - m.row(0).rightCols(2);
        offset += m.rows();
    }
    return result;
}
Fit gyro(const GyroData& d) {
    auto speed = std::all_of(d.measured.begin(), d.measured.end(),
                             [](double v) { return std::isfinite(v) && v > 0; })
                     ? d.measured
                     : speeds;
    Fit f;
    int dynamic = 0;
    for (int j = 0; j < 4; ++j) {
        auto& m = d.segments[j];
        auto n = m.rows();
        if (!n)
            continue;
        require(m.cols() >= 3 && m.allFinite(), "角速度数据无效");
        if (d.time) {
            require(m.cols() == 5, "缺少主机或传感器时间");
            for (int i = 1; i < n; ++i)
                require(m(i, 3) >= m(i - 1, 3) && m(i, 4) >= m(i - 1, 4),
                        "段内时间倒退，请检查回绕");
        }
        if (j == 3)
            continue;
        ++dynamic;
        f.input.conservativeResize(f.input.rows() + n, 3);
        f.input.bottomRows(n) = m.leftCols(3);
        f.radius = speed[j];
        f.targets.conservativeResize(f.targets.size() + n);
        f.targets.tail(n).setConstant(f.radius);
    }
    if (d.time)
        f.rate = timeScale(d.relativeTimes());
    if (dynamic) {
        ellipsoid(f, true, dynamic > 1);
        f.originalDeviation = (f.input.rowwise().norm() - f.targets).cwiseAbs().mean();
        f.fittedDeviation = (f.corrected.rowwise().norm() - f.targets).cwiseAbs().mean();
    }
    auto& stat = d.segments[3];
    require(dynamic || stat.rows(), "未选择有效的角速度段");
    if (stat.rows()) {
        Matrix x = (stat.leftCols(3) * f.w).rowwise() + f.bias.transpose();
        f.staticAdjustment = -x.colwise().mean().transpose();
        f.bias += f.staticAdjustment;
        if (!dynamic) {
            f.input = stat.leftCols(3);
            f.targets = Eigen::VectorXd::Zero(stat.rows());
        }
        f.corrected = (f.input * f.w).rowwise() + f.bias.transpose();
    }
    return f;
}
void Analysis::checkDynamicSpeed(int id, const Matrix& data) {
    // 原 get_gyrWithSpeed 只判断窗口稳定，停机零偏也可能被归为一个方向。
    // 仅复用 MotorStopButton 统计速度的界限作提示，不改变掩码、偏置或拟合输入。
    const auto low = (data.leftCols(3).rowwise().norm().array() <= gyroSpeedReference).count();
    if (low > 0)
        lowSpeedRows[id] += low;
}
Analysis analyze(const Session& s) {
    s.check();
    if (s.task == "view") {
        Analysis view;
        view.selection = selectSamples(s);
        if (view.selection.missing)
            view.warnings << "有丢帧、帧校验错误或采集中断，详见采集统计";
        return view;
    }
    if (s.task == "gyroCombined")
        return replayGyro(s);
    if (s.task == "basic" || s.task == "detectStatic" || s.task == "detectDynamic")
        return diagnose(s);
    if (s.task == "angle" || s.task == "motor")
        return analyzeMotion(s);
    Analysis a;
    a.checkOrigin(s);
    a.selection = selectSamples(s);
    auto& sel = a.selection;
    bool repair = s.task.startsWith("repair");
    require(sel.accepted > 0, "没有入选样本，请检查节点、静止段或磁场变化");
    if (!sel.done)
        a.warnings << "未达到原版自动结束条件，仅供诊断";
    if (sel.missing)
        a.warnings << "存在缺帧批次，禁止写入";
    if (s.width == 15) {
        const auto clocks = checkClocks(s, sel);
        a.warnings << clocks.raw << clocks.selected;
    }
    if (s.task == "mag" && s.width == 15) {
        if (s.options["correctMagStride"].toBool())
            a.warnings << "诊断对照按 15 列筛选和求解，禁止下发";
        else
            a.warnings << "原版 get_mag 用 10 列筛选、15 列求解，已实测存在选样差异，禁止下发";
    }
    for (int id : s.nodes) {
        Fit f;
        if (s.task == "acc" || s.task == "mag" || s.task == "repairAcc" || s.task == "repairMag") {
            bool mag = s.task.contains("mag", Qt::CaseInsensitive);
            auto data = samples(s, sel, id, mag ? 6 : 0);
            try {
                if (repair) {
                    f = fitOffset(data, mag);
                    const double sd = f.normStd();
                    a.metrics[id] = Matrix::Constant(1, 1, sd);
                    require(sd <= .2, "二次校准模长标准差超过 0.2，禁止合并");
                } else
                    f = sphere(data, mag);
            } catch (const std::runtime_error& e) {
                // 同批其他节点仍可诊断。complete / merge / exportParams 拒绝整组下发与导出。
                a.rejected[id] = QString::fromUtf8(e.what());
                continue;
            }
        } else {
            GyroData d;
            d.time = s.options["time"].toBool(s.task == "static");
            int seg = s.task == "gyr8000"    ? 0
                      : s.task == "gyr24000" ? 1
                      : s.task == "gyr36000" ? 2
                                             : 3;
            require(seg != 3 || s.task == "static" || s.task == "repairGyr", "请指定复算模式");
            auto& m = d.segments[seg];
            m = samples(s, sel, id, 3);
            if (seg < 3)
                a.checkDynamicSpeed(id, m);
            if (s.width == 15) {
                m.conservativeResize(m.rows(), 5);
                m.rightCols(2) = samples(s, sel, id, 9, 2);
            }
            try {
                f = gyro(d);
            } catch (const std::runtime_error& e) {
                a.rejected[id] = QString::fromUtf8(e.what());
                continue;
            }
        }
        a.results.push_back({id, std::move(f)});
    }
    return a;
}
} // namespace vd
