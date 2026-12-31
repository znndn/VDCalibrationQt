#include "algo/Motion.h"
#include <Eigen/Geometry>
#include <QJsonArray>
#include <limits>
#include <numbers>

namespace vd {
using Quat = Eigen::Quaterniond;
static Vec angles(const Quat& q) {
    double w = q.w(), x = q.x(), y = q.y(), z = q.z();
    return Vec(std::atan2(2 * (y * z + w * x), 1 - 2 * (x * x + y * y)),
               std::asin(std::clamp(2 * (w * y - x * z), -1., 1.)),
               std::atan2(2 * (x * y + w * z), 1 - 2 * (y * y + z * z))) *
           (180 / std::numbers::pi);
}
Vec angleError(const Matrix& q) {
    require(q.cols() == 4 && q.rows() > 20 && q.allFinite(), "至少需要 21 帧有限四元数");
    auto read = [&](Eigen::Index i) {
        Quat v(q(i, 0), q(i, 1), q(i, 2), q(i, 3));
        require(std::isfinite(v.norm()) && v.norm() > 1e-10, "无效四元数");
        return v.normalized();
    };
    // MATLAB 行 10 和 end-10。标量在前，终点左乘起点的逆。
    return angles((read(q.rows() - 11) * read(9).inverse()).normalized());
}
double measuredMotorSpeed(double speed, double circles) {
    return circles == 10 && std::isfinite(speed) && speed > 0 ? speed : 0.;
}
MotorResult motor(const Matrix& d, int circles) {
    require(circles > 0 && d.rows() >= 3 && d.cols() == 5 && d.allFinite(),
            "请检查圈数、角速度与时间列");
    MotorResult m;
    m.rate = timeScale(d.rightCols(2));
    Eigen::VectorXd norms = d.leftCols(3).rowwise().norm();
    QList<int> moving;
    for (int i = 0; i < d.rows(); ++i) {
        if (i)
            require(d(i, 4) >= d(i - 1, 4) && d(i, 3) >= d(i - 1, 3), "电机记录时间倒退");
        if (norms[i] > .02)
            moving << i;
    }
    require(moving.size() >= 2, "未找到有效转动段，请检查电机是否启动");
    auto integrate = [&](double factor, bool unwrap) {
        Quat q = Quat::Identity();
        Vec last = Vec::Zero(), total = Vec::Zero();
        for (int i = 1; i < d.rows(); ++i) {
            double speed = norms[i] * factor;
            if (speed <= .02)
                continue;
            double dt = (d(i, 4) - d(i - 1, 4)) * m.rate;
            Vec axis = d.row(i).head<3>().transpose() / norms[i];
            // w_matrix(omega,1) 对应当前姿态右乘本地角增量。
            q = (q * Quat(Eigen::AngleAxisd(speed * dt, axis))).normalized();
            Vec a = angles(q), delta = a - last;
            for (int j = 0; j < 3; ++j)
                if (std::abs(delta[j]) > 180)
                    delta[j] -= std::copysign(360., delta[j]);
            total += delta;
            last = a;
        }
        return unwrap ? total.norm() : angles(q).norm();
    };
    m.angle = integrate(1, true);
    // 原版按固定 3600° 算误差，即使圈数不同也不改动；非十圈只允许查看。
    const double target = 360. * circles;
    const double denominator = target - (3600 - m.angle);
    // At exactly five turns the denominator is zero. Accumulated roundoff can
    // leave a tiny positive value, making a sign check alone platform dependent.
    const double roundoff = 8 * std::numeric_limits<double>::epsilon() * d.rows() * 3600;
    require(denominator > roundoff, "原版固定 3600° 导致补偿分母为负或接近零，请校对圈数");
    m.ratio = target / denominator;
    require(std::isfinite(m.ratio) && m.ratio > 0, "原版固定 3600° 导致比例无效，请校对圈数");
    int mid = int(moving.size() / 2) - 1;
    m.start = moving.front();
    m.end = moving.back();
    for (int i = 1; i <= mid; ++i)
        if (moving[i] - moving[i - 1] > 2)
            m.start = moving[i];
    for (int i = mid + 2; i < moving.size(); ++i)
        if (moving[i] - moving[i - 1] > 2) {
            m.end = moving[i - 1];
            break;
        }
    int center = (m.start + m.end) / 2, span = (m.end - m.start) / 4;
    m.speed = norms.segment(center - span, 2 * span + 1).mean() * m.ratio;
    m.error = integrate(m.ratio, false);
    require(std::isfinite(m.speed) && m.speed > 0 && std::isfinite(m.error),
            "转动区间或电机速度异常");
    return m;
}
static Matrix motorMetrics(const Matrix& d, const MotorResult& r) {
    // The original plot uses 0.03 rad/s; getMotorSpeed integrates above 0.02.
    int count = 0;
    double mean = 0, m2 = 0;
    for (int i = 0; i < d.rows(); ++i) {
        double v = d.row(i).head(3).norm();
        if (v > .03) {
            double delta = v - mean;
            mean += delta / ++count;
            m2 += delta * (v - mean);
        }
    }
    Matrix metrics(1, count ? 6 : 4);
    metrics.leftCols(4) << r.rate, r.angle, r.start + 1, r.end + 1;
    if (count)
        metrics.rightCols(2) << mean, count > 1 ? std::sqrt(m2 / (count - 1)) : 0.;
    return metrics;
}
Analysis analyzeMotion(const Session& s) {
    Analysis a;
    a.selection = selectSamples(s);
    if (a.selection.missing)
        a.warnings << "存在丢帧或采集中断，结果仅作诊断";
    require(s.width == 15, "需要 QuaRawTime 记录");
    for (int id : s.nodes) {
        if (s.task == "angle") {
            auto v = angleError(samples(s, a.selection, id, 11, 4));
            a.warnings << QString("节点 %1  姿态误差 °   %2   %3   %4")
                              .arg(id)
                              .arg(v.x())
                              .arg(v.y())
                              .arg(v.z());
            a.extra[id] = Matrix(v.transpose());
        } else {
            Matrix d = samples(s, a.selection, id, 3);
            auto old = s.options["oldG"].toArray();
            require(!s.options.contains("oldG") || old.size() == 9, "原 GYR 参数必须有九项");
            if (old.size() == 9) {
                Nine c;
                for (int j = 0; j < 9; ++j) {
                    require(old[j].isDouble(), "原 GYR 参数无效");
                    c[j] = old[j].toDouble();
                }
                d = (d * symmetric(c)).rowwise() + Vec(c[0], c[1], c[2]).transpose();
            } else
                a.warnings << "无原 GYR 参数，未补偿，仅供诊断";
            d.conservativeResize(d.rows(), 5);
            d.rightCols(2) = samples(s, a.selection, id, 9, 2);
            int circles = s.options["circles"].toInt(10);
            require(!s.options.contains("circles") || s.options["circles"].toInt(-1) > 0,
                    "圈数必须是正整数");
            auto r = motor(d, circles);
            Matrix v(1, 3);
            v << r.speed, r.ratio, r.error;
            a.extra[id] = v;
            a.motorInput = d;
            auto& metrics = a.metrics[id];
            metrics = motorMetrics(d, r);
            if (metrics.cols() == 6)
                a.warnings
                    << QString(
                           "转动区间第 %1–%2 行，超过 0.03 rad/s 的模长均值 %3，标准差 %4 rad/s")
                           .arg(r.start + 1)
                           .arg(r.end + 1)
                           .arg(metrics(4), 0, 'g', 10)
                           .arg(metrics(5), 0, 'g', 8);
            a.warnings << QString("电机 %1   %2 档   %3 圈    速度 %4 rad/s    比例 %5    误差 %6° "
                                  "   时间比例 %7    积分 %8°")
                              .arg(s.options["motorId"].toInt(-1))
                              .arg(s.options["speed"].toInt())
                              .arg(circles)
                              .arg(r.speed, 0, 'g', 12)
                              .arg(r.ratio)
                              .arg(r.error)
                              .arg(r.rate)
                              .arg(r.angle);
            if (circles != 10)
                a.warnings << "非 10 圈受旧版固定 3600° 影响，禁止用作实测速度";
            const bool angleOk = std::abs(r.angle - 360. * circles) <= 180;
            if (!angleOk)
                a.warnings << "积分与设定相差超过半圈，禁止纳入电机参数";
            const int speed = s.options["speed"].toInt();
            a.motorSpeedEligible = replayComplete(s, a.selection) && old.size() == 9 && angleOk &&
                                   metrics.cols() == 6 && !s.options["estimated"].toBool() &&
                                   !s.options["matDecodedOnly"].toBool() &&
                                   !s.options["synthetic"].toBool() &&
                                   s.options["motorId"].toInt(-1) >= 0 &&
                                   (speed == 8000 || speed == 24000 || speed == 36000) &&
                                   measuredMotorSpeed(r.speed, s.options["circles"].toInt()) > 0;
            if (!a.motorSpeedEligible)
                a.warnings << "本次结果仅供诊断，不能保存为实测速度";
            break;
        }
    }
    return a;
}
static const QStringList names{"gyr8000", "gyr24000", "gyr36000", "static"};
int gyroSlot(const QString& task) { return int(names.indexOf(task)); }
static const Session& validateSegments(const GyroSegments& sources) {
    const Session* first = nullptr;
    for (int k = 0; k < 4; ++k) {
        if (!sources[k])
            continue;
        const Session& part = *sources[k];
        part.check();
        require(gyroSlot(part.task) == k && part.size() > 0, "档位与记录不符或段内无数据");
        require(part.captureOk(), "所选档位记录中断或缺帧");
        if (!first)
            first = &part;
        require(first->nodes == part.nodes && first->model == part.model && first->hz == part.hz &&
                    first->options.value("device") == part.options.value("device"),
                "各档设备、节点和频率必须一致");
        require(first->options["synthetic"].toBool() == part.options["synthetic"].toBool(),
                "合成记录不能与现场记录混合");
    }
    require(first, "请选择已收集的档位");
    return *first;
}
void MotorRuns::add(const Session& run, const GyroSegments& gyro) {
    const auto& base = validateSegments(gyro);
    run.check();
    require(run.task == "motor" && run.nodes.size() == 1, "测速记录应只包含一个传感器");
    const auto device = run.options["device"].toString();
    require(!device.isEmpty() && device == base.options["device"].toString() &&
                run.model == base.model && run.hz == base.hz && !base.options["synthetic"].toBool(),
            "测速和 GYR 的设备、机型或采样率不符");
    const int motorId = run.options["motorId"].toInt(-1);
    const int slot = gyroSlot("gyr" + QString::number(run.options["speed"].toInt()));
    require(slot >= 0 && slot < 3 && !speed[slot], "测速档位无效或重复");
    require(id < 0 || (motorId == id && run.nodes.first() == node &&
                       run.options["oldG"] == original),
            "请使用同一电机、传感器及原 GYR 参数的三档测速记录");
    const auto a = analyzeMotion(run);
    require(a.motorSpeedEligible, "测速记录不满足 10 圈实测速度条件");
    id = motorId;
    node = run.nodes.first();
    original = run.options["oldG"];
    speed[slot] = a.extra.first()(0, 0);
}
Session joinGyro(const GyroSegments& sources, bool time, const std::array<double, 3>& measured,
                 int motorId) {
    const Session& first = validateSegments(sources);
    Session joined;
    joined.task = "gyroCombined";
    joined.nodes = first.nodes;
    joined.model = first.model;
    joined.hz = first.hz;
    for (auto key : {"device", "synthetic"})
        if (first.options.contains(key))
            joined.options[key] = first.options.value(key);
    QJsonArray parts;
    for (int k = 0; k < 4; ++k)
        if (auto& s = sources[k]) {
            if (s->options.value("estimated").toBool())
                joined.options["estimated"] = true;
            double shift = joined.batches.empty() ? 0. : joined.batches.back().t;
            parts.append(QJsonObject{{"slot", k},
                                     {"count", qint64(s->batches.size())},
                                     {"shift", shift},
                                     {"options", s->options}});
            // 外层批次时标单调。行内主机、传感器时钟仍保留各段原点，回归时分别归零。
            for (auto batch : s->batches) {
                batch.t += shift;
                joined.batches.push_back(std::move(batch));
            }
        }
    bool complete = (sources[0] || sources[1] || sources[2]) && motorId >= 0 &&
                    std::all_of(measured.begin(), measured.end(),
                                [](double v) { return std::isfinite(v) && v > 0; });
    const auto& actual = complete ? measured : speeds;
    joined.options["parts"] = parts;
    joined.options["time"] = time;
    joined.options["motorId"] = motorId;
    joined.options["measured"] = complete;
    joined.options["speeds"] = QJsonArray{actual[0], actual[1], actual[2]};
    return joined;
}
GyroSegments splitGyro(const Session& s) {
    s.check();
    require(s.captureOk(), "联合记录采集中断或缺帧");
    auto parts = s.options["parts"].toArray();
    require(s.task == "gyroCombined" && s.width == 15 && !parts.isEmpty() && parts.size() <= 4,
            "缺少联合校准分段");
    GyroSegments sources{};
    size_t pos = 0;
    int prev = -1;
    for (auto val : parts) {
        auto p = val.toObject();
        int k = p["slot"].toInt(-1), n = p["count"].toInt(-1);
        require(k > prev && k < 4 && n > 0 && size_t(n) <= s.batches.size() - pos, "分段边界异常");
        const double shift = p["shift"].toDouble(-1);
        require(shift == (pos ? s.batches[pos - 1].t : 0.) && p["options"].isObject(),
                "分段时间偏移或选项异常");
        prev = k;
        auto x = std::make_shared<Session>();
        x->nodes = s.nodes;
        x->model = s.model;
        x->hz = s.hz;
        x->task = names[k];
        x->options = p["options"].toObject();
        require(x->options.value("device") == s.options.value("device") &&
                    x->options.value("synthetic").toBool() == s.options.value("synthetic").toBool(),
                "分段设备或数据来源与联合记录不一致");
        x->batches.assign(s.batches.begin() + pos, s.batches.begin() + pos + n);
        for (auto& b : x->batches)
            b.t -= shift;
        pos += n;
        sources[k] = x;
    }
    require(pos == s.batches.size(), "联合记录含未归属批次");
    validateSegments(sources);
    return sources;
}
static std::array<double, 3> joinedSpeeds(const Session& s) {
    require(s.captureOk(), "联合记录采集中断或缺帧，无法通过校准");
    auto v = s.options["speeds"].toArray();
    require(v.size() == 3 && s.options["time"].isBool() && s.options["measured"].isBool(),
            "缺少速度来源或时间设置");
    const bool measured = s.options["measured"].toBool();
    require(!measured || s.options["motorId"].toInt(-1) >= 0, "实测转速缺少电机编号");
    std::array<double, 3> used{};
    for (int j = 0; j < 3; ++j) {
        used[j] = v[j].toDouble();
        require(std::isfinite(used[j]) && used[j] > 0 && (measured || used[j] == speeds[j]),
                "三档速度不完整或与标记的默认值不一致");
    }
    return used;
}
Analysis replayGyro(const Session& s) {
    return combineGyro(splitGyro(s), s.options["time"].toBool(), joinedSpeeds(s));
}

// Only an unselected prefix may have absent sensors. No rows are trimmed,
// no masks changed, and a diagnostic result remains incomplete.
static bool missingOnlyAtStartup(const Session& s, const Selection& selected) {
    if (s.model != SuitType::VDSuitFull || !selected.missing ||
        selected.missing >= selected.initialized || selected.mask.size() != size_t(s.size()))
        return false;
    quint32 expected = 0;
    for (int id : s.nodes)
        expected |= 1u << id;
    size_t rowIndex = 0;
    for (const auto& batch : s.batches)
        for (const auto& row : batch.rows) {
            const bool missing = (row.present & expected) != expected;
            if (missing != (rowIndex < size_t(selected.missing)) ||
                (missing && selected.mask[rowIndex]))
                return false;
            ++rowIndex;
        }
    return true;
}

enum class JointMode { Calibration, StartupAudit, ClockAudit };
static Analysis fitSegments(const GyroSegments& sources, bool time,
                            const std::array<double, 3>& speed, JointMode mode) {
    Analysis a;
    std::array<Selection, 4> selections;
    const auto& base = validateSegments(sources);
    QStringList clockErrors;
    for (int j = 0; j < 4; ++j)
        if (auto s = sources[j]) {
            a.checkOrigin(*s);
            auto& selected = selections[j];
            selected = selectSamples(*s);
            require(selected.done, "所选档位未完成");
            if (selected.missing) {
                require(mode == JointMode::StartupAudit && missingOnlyAtStartup(*s, selected),
                        "所选档位存在缺节点或缺帧");
                a.selection.missing += selected.missing;
                a.warnings << QString("%1 起始 %2 行缺节点，保留原始整段，仅供 MATLAB 对照")
                                  .arg(s->task).arg(selected.missing);
            }
            const auto clocks = checkClocks(*s, selected);
            a.warnings << clocks.raw << clocks.selected;
            if (time)
                clockErrors << clocks.selected;
            a.selection.accepted += selected.accepted;
            a.selection.faces += selected.faces;
            a.selection.mask.insert(a.selection.mask.end(), selected.mask.begin(),
                                    selected.mask.end());
        }
    if (mode == JointMode::ClockAudit) {
        require(time, "时间倒退对照需要启用 --time");
        require(!a.wireReplay, "时间倒退对照只接受原始分段");
        require(!clockErrors.isEmpty(), "入选样本时间连续，请使用常规联合校准");
        a.clockDiagnostic = true;
    } else {
        require(clockErrors.isEmpty(), "时间比例计算已停止，请核对各档的时钟回绕：\n" +
                                           clockErrors.join('\n'));
    }
    a.selection.done = true;
    for (int id : base.nodes) {
        GyroData data;
        data.time = time && !a.clockDiagnostic;
        data.measured = speed;
        for (int j = 0; j < 4; ++j)
            if (auto s = sources[j]) {
                auto& x = data.segments[j];
                x = samples(*s, selections[j], id, 3);
                if (j < 3)
                    a.checkDynamicSpeed(id, x);
                x.conservativeResize(x.rows(), 5);
                x.rightCols(2) = samples(*s, selections[j], id, 9, 2);
            }
        auto fit = gyro(data);
        if (a.clockDiagnostic)
            fit.rate = timeScale(data.relativeTimes());
        a.results.push_back({id, std::move(fit)});
    }
    return a;
}
Analysis combineGyro(const GyroSegments& sources, bool time, const std::array<double, 3>& speed) {
    return fitSegments(sources, time, speed, JointMode::Calibration);
}
Analysis auditFullStart(const Session& joined) {
    require(joined.model == SuitType::VDSuitFull, "仅适用于 Full 原始分段");
    auto result = fitSegments(splitGyro(joined), joined.options["time"].toBool(),
                              joinedSpeeds(joined), JointMode::StartupAudit);
    require(result.selection.missing && result.lowSpeedRows.empty() && !result.wireReplay,
            "只核对开头缺节点且无低速的原始记录");
    return result;
}
Analysis auditFullClock(const Session& joined) {
    require(joined.model == SuitType::VDSuitFull, "仅适用于 Full 原始分段");
    // A stopped motor and a clock jump can coexist. Keep both diagnostics and the
    // original selection. Neither condition can produce a usable calibration.
    return fitSegments(splitGyro(joined), joined.options["time"].toBool(),
                       joinedSpeeds(joined), JointMode::ClockAudit);
}
} // namespace vd
