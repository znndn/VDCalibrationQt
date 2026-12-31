#include "algo/Selection.h"
#include <cmath>
#include <numbers>
namespace vd {
Selector::Selector(const Session& s) {
    s.check();
    meta.model = s.model;
    meta.nodes = s.nodes;
    meta.task = s.task;
    meta.options = s.options;
    meta.width = s.width;
    if (s.model == SuitType::mHandPro) {
        auto left = hand(s.model, true);
        for (int id : s.nodes)
            (left.contains(id) ? leftMask : rightMask) |= 1u << id;
    }
    repair = s.task.startsWith("repair");
    dynamic = s.task.startsWith("gyr");
    stationary = s.task == "static" || s.task == "repairGyr";
    mag = s.task == "mag" || s.task == "repairMag";
    window = s.task == "repairAcc" ? 20 : std::max(20, int(std::round(.2 * s.hz)));
    initial = s.task == "repairAcc" ? 100 : 200;
    out.goal = s.task == "repairAcc" ? 6 : 24;
    sigma.resize(s.nodes.size());
    if (s.task == "detectStatic") {
        window = 20;
        initial = 0;
        out.goal = 6;
        for (auto& a : sigma)
            a = {.02, .02, .02, .002, .002, .002};
    }
    if (s.task == "detectDynamic")
        window = 10;
    mean = sigma;
}
bool Selector::still(const Row& r) const {
    // 与 is_still_15 相同，先分别累计所有设备三轴合格元素，再判两个 90% 门限。
    int good[2] = {};
    for (auto& prev : history)
        for (size_t i = 0; i < sigma.size(); ++i)
            for (int j = 0; j < 6; ++j)
                if (std::abs(prev.samples[i][j] - r.samples[i][j]) <
                    3 * std::sqrt(2.) * sigma[i][j])
                    ++good[j / 3];
    double limit = (meta.task == "detectStatic" ? .95 : .9) * 3 * sigma.size() * history.size() - 1;
    return good[0] >= limit && good[1] >= limit;
}
bool Selector::magnetMoving() const {
    for (int id : meta.nodes)
        for (int j = 6; j < 9; ++j) {
            // 原 get_mag 在出厂模式也按 10 列寻址。保留此兼容路径；显式修正选项仅作诊断。
            int col = id * (meta.options["correctMagStride"].toBool() ? meta.width : 10) + j;
            auto pos = meta.nodes.indexOf(col / meta.width);
            if (pos < 0)
                continue;
            double sum = 0, ss = 0;
            int n = 0;
            for (auto& r : history) {
                double v = r.samples[pos][col % meta.width], d = v - sum / (n ? n : 1);
                sum += v;
                ++n;
                ss += d * (v - sum / n);
            }
            if (n > 1 && ss > .007 * .007 * (n - 1))
                return true;
        }
    return false;
}
bool Selector::takeFace(const Row& r) {
    int base = dynamic ? 3 : 0;
    std::array<double, 3> v{};
    auto& sample = r.samples.front();
    double norm = std::hypot(sample[base], sample[base + 1], sample[base + 2]);
    if (norm < 1e-12) {
        out.message = "方向向量为零，检查传感器";
        return false;
    }
    for (int j = 0; j < 3; ++j)
        v[j] = sample[base + j] / norm;
    size_t label = 0;
    for (auto& c : centers) {
        if (v[0] * c[0] + v[1] * c[1] + v[2] * c[2] > std::cos(std::numbers::pi / 18))
            break;
        ++label;
    }
    if (label == centers.size()) {
        centers.push_back(v);
        out.counts.push_back(0);
        if (dynamic)
            out.directions.push_back({v, 0, norm, norm, 0});
    }
    out.active = int(label) + 1;
    const auto& center = centers[label];
    auto point = QString("点【%1,%2,%3】附近")
                     .arg(center[0], 0, 'g', 5)
                     .arg(center[1], 0, 'g', 5)
                     .arg(center[2], 0, 'g', 5);
    int& count = out.counts[label];
    if (count >= 50) {
        out.message = point + "数据已收集完成,完成面数:" + QString::number(out.faces);
        return false;
    }
    ++count;
    if (dynamic) {
        // 与 DetectorMultFace 同样只看首节点批末行，含最终只计数不入选的完成批。
        auto& speed = out.directions[label];
        speed.minimum = std::min(speed.minimum, norm);
        speed.maximum = std::max(speed.maximum, norm);
        speed.sum += norm;
        speed.low += norm <= gyroSpeedReference;
        speed.last=lastTime;
        if (count==50)
            speed.completion=out.faces+1;
    }
    if (count < 50)
        out.message = "已收集" + point + QString::number(count * 2) + "%静止数据";
    else
        ++out.faces;
    // 第 24 面最后一批返回状态 3，原回调在追加数据前直接求解。
    if (out.faces >= out.goal) {
        out.done = true;
        out.message = meta.task == "repairAcc"      ? "静态修复数据收集完成!"
                      : meta.task == "detectStatic" ? "数据收集完成!"
                                                    : "24面数据收集完成!";
        return false;
    }
    return true;
}
void Selector::add(const Batch& b) {
    require(std::isfinite(b.t) && b.t >= lastTime, "采集批次时间无效或倒退");
    lastTime = b.t;
    for (auto& row : b.rows) {
        require(row.samples.size() == size_t(meta.nodes.size()) && row.present <= 0x7fffffff,
                "解码节点列数或掩码异常");
        for (const auto& v : row.samples)
            require(std::all_of(v.begin(), v.begin() + meta.width,
                                [](double x) { return std::isfinite(x); }),
                    "解码样本含非有限值");
    }
    if (leftMask && rightMask && meta.task != "view" && meta.task != "basic" && !out.done)
        addHands(b);
    else
        consume(b);
}
// mHandPro sends one hand per frame. Use the second row of each complete pair
// once, keeping the mask indexed by the original raw rows. This also works
// when the two hands arrive in different reads.
void Selector::addHands(const Batch& b) {
    Batch paired;
    paired.t = b.t;
    std::vector<size_t> positions;
    quint32 both = leftMask | rightMask;
    for (size_t k = 0; k < b.rows.size(); ++k) {
        const auto& r = b.rows[k];
        auto seen = r.present & both;
        if (seen != both) {
            if (seen != leftMask && seen != rightMask) {
                ++out.missing;
                pendingHand = {};
                out.message = "手套节点缺帧，请检查在线节点";
                continue;
            }
            if (!pendingHand.present || (pendingHand.present & seen)) {
                if (pendingHand.present) {
                    ++out.missing;
                    out.message = "手套连续同侧上送，另一侧缺帧";
                }
                pendingHand = r;
                continue;
            }
            // The stored second row must actually contain the held first hand,
            // not zeros or arbitrary older measurements from an edited file.
            bool matches = true;
            for (int j = 0; j < meta.nodes.size(); ++j)
                if ((pendingHand.present & (1u << meta.nodes[j])) &&
                    !std::equal(r.samples[j].begin(), r.samples[j].begin() + meta.width,
                                pendingHand.samples[j].begin())) {
                    matches = false;
                    break;
                }
            if (!matches) {
                ++out.missing;
                pendingHand = {};
                out.message = "手套帧配对数据不一致";
                continue;
            }
        }
        pendingHand = {};
        paired.rows.push_back(r);
        paired.rows.back().present = both;
        positions.push_back(k);
    }
    auto offset = out.mask.size();
    consume(paired);
    out.mask.resize(offset + b.rows.size());
    // Walk backwards so that source and destination may overlap.
    for (auto j = positions.size(); j > 0; --j) {
        auto accepted = out.mask[offset + j - 1];
        out.mask[offset + j - 1] = 0;
        out.mask[offset + positions[j - 1]] = accepted;
    }
}
void Selector::consume(const Batch& b) {
    size_t offset = out.mask.size();
    out.mask.resize(offset + b.rows.size());
    if (out.done || b.rows.empty())
        return;
    auto begin = b.rows.begin(), end = b.rows.end();
    int n = int(end - begin);
    if (meta.task == "basic" || meta.task == "view") {
        std::fill(out.mask.end() - n, out.mask.end(), 1);
        out.accepted += n;
        if (meta.task == "basic") {
            out.done = ++elapsed >= 120;
            out.message = "设备检测中...";
        }
        return;
    }
    // Full 的 get_acc / get_gyrWithSpeed / get_gyrWithStill 把原始整批
    // data_init 累入 x0，含手套尚未上线时解码器留下的空列。不能推后第 200 行。
    // 保留缺节点标志，禁止把这种诊断记录合并、导出系数或写回。
    const bool fullInit = meta.model == SuitType::VDSuitFull && meta.width == 15 &&
                          (dynamic || stationary || meta.task == "acc") &&
                          out.initialized < initial;
    int missingRows = 0;
    for (const auto& row : b.rows)
        if (std::any_of(meta.nodes.begin(), meta.nodes.end(),
                        [&](int id) { return !(row.present & (1u << id)); }))
            ++missingRows;
    if (missingRows) {
        out.missing += missingRows;
        out.message = "所选节点缺帧，请检查在线节点";
        if (!fullInit)
            return;
    }
    if (dynamic && n > window) {
        begin = end - window;
        n = window;
    }
    bool accept = false;
    if (meta.task == "detectStatic") {
        if (++elapsed > window && std::all_of(begin, end, [this](auto& r) { return still(r); }))
            accept = takeFace(b.rows.back());
        else
            out.message = "请静止";
        history.insert(history.end(), begin, end);
    } else if (meta.task == "detectDynamic") {
        out.done = b.t >= 15;
        out.message = b.t <= 5 ? QString("开始倒计时:%1s").arg(qRound(5 - b.t))
                               : QString("还剩%1秒").arg(std::max(0, qRound(15 - b.t)));
        if (b.t > 5) {
            elapsed += n;
            history.insert(history.end(), begin, end);
            while (int(history.size()) > window)
                history.pop_front();
            accept = elapsed > window && magnetMoving();
        }
    } else if (mag) {
        history.insert(history.end(), begin, end);
        int limit = repair && meta.options["gym"].toBool() ? 85 : 35;
        out.done = b.t > limit;
        accept = b.t > 5 && !out.done && magnetMoving();
        out.message = b.t <= 5 ? QString("开始倒计时: %1 s").arg(qRound(5 - b.t))
                               : QString("正在采集数据,倒计时: %1 s").arg(qRound(limit - b.t));
    } else if (dynamic || stationary || meta.task == "acc" || meta.task == "repairAcc") {
        if (out.initialized < initial) {
            for (auto it = begin; it != end; ++it) {
                ++out.initialized;
                for (size_t i = 0; i < sigma.size(); ++i)
                    for (int j = 0; j < 6; ++j) {
                        double v = it->samples[i][j], delta = v - mean[i][j];
                        mean[i][j] += delta / out.initialized;
                        sigma[i][j] += delta * (v - mean[i][j]);
                    }
            }
            if (out.initialized >= initial)
                for (auto& a : sigma)
                    for (double& v : a)
                        v = std::sqrt(v / (out.initialized - 1)) * (dynamic ? 1.5 : 1);
            out.message =
                QString("已收集%1%静止数据").arg(qRound(out.initialized * 100.0 / initial));
        } else if ((elapsed += n) >= window) {
            bool stable = std::all_of(begin, end, [this](auto& r) { return still(r); });
            if (!stable)
                out.message = stationary ? "检测到抖动，请保持静止!" : "请静止";
            else if (stationary) {
                accept = true;
                out.done = out.accepted + n >= (repair ? 300 : 1000);
                out.message = out.done ? "静止数据收集完成!"
                                       : QString("采集%1帧静止数据").arg(out.accepted + n);
            } else
                accept = takeFace(b.rows.back());
        }
        history.insert(history.end(), begin, end);
    } else if (meta.task == "motor") {
        double sum = 0;
        for (const auto& row : b.rows) {
            const auto& v = row.samples.front();
            sum += std::hypot(v[3], v[4], v[5]);
        }
        out.message = QString("采集电机数据中，当前转速 %1").arg(sum / n, 0, 'g', 5);
        accept = true;
    } else
        accept = true;
    while (int(history.size()) > window)
        history.pop_front();
    if (accept) {
        std::fill(out.mask.end() - n, out.mask.end(), 1);
        out.accepted += n;
    }
}
Selection selectSamples(const Session& s) {
    Selector selector(s);
    for (auto& b : s.batches)
        selector.add(b);
    auto result = selector.result();
    if (!s.captureOk()) {
        ++result.missing;
        result.done = false;
        result.message = "采集中断、帧错误或缺帧，仅供诊断";
    }
    return result;
}
ClockCheck checkClocks(const Session& s, const Selection& selection) {
    ClockCheck result;
    if (s.width != 15)
        return result;
    require(s.task != "gyroCombined" && selection.mask.size() == size_t(s.size()),
            "时间检查需要原始分段和完整掩码");
    struct Previous {
        qsizetype index = 0;
        double host = 0, sensor = 0;
        bool reported = false;
    };
    std::vector<Previous> raw(s.nodes.size()), selected(s.nodes.size());
    qsizetype index = 0;
    for (const auto& batch : s.batches)
        for (const auto& row : batch.rows) {
            ++index;
            for (qsizetype k = 0; k < s.nodes.size(); ++k) {
                const int id = s.nodes[k];
                if (!(row.present & (1u << id)))
                    continue;
                const auto& v = row.samples.at(k);
                auto inspect = [&](Previous& p, QStringList& issues, const QString& kind) {
                    if (p.reported)
                        return;
                    if (p.index && (v[9] < p.host || v[10] < p.sensor)) {
                        const bool sensor = v[10] < p.sensor;
                        issues << QString("%1 节点 %2 %3（原始行 %4→%5）%6时间倒退 %7 s")
                                      .arg(s.task)
                                      .arg(id)
                                      .arg(kind)
                                      .arg(p.index)
                                      .arg(index)
                                      .arg(sensor ? "传感器" : "主机")
                                      .arg(sensor ? p.sensor - v[10] : p.host - v[9], 0, 'g', 10);
                        p.reported = true;
                    } else
                        p = {index, v[9], v[10]};
                };
                inspect(raw[k], result.raw, QStringLiteral("全部样本"));
                if (selection.mask[index - 1])
                    inspect(selected[k], result.selected, QStringLiteral("入选样本"));
            }
        }
    return result;
}
bool replayComplete(const Session& s, const Selection& selection) {
    const bool manual = s.task == "view" || s.task == "motor" || s.task == "angle";
    return s.captureOk() && !selection.missing && selection.accepted > 0 &&
           (manual || selection.done);
}
} // namespace vd
