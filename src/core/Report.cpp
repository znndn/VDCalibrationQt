#include "core/Report.h"
#include "core/Feedback.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>
#include <cmath>

namespace vd {
QByteArray csv(const Matrix& m) {
    QByteArray data;
    for (int r = 0; r < m.rows(); ++r)
        for (int c = 0; c < m.cols(); ++c) {
            data += QByteArray::number(m(r, c), 'g', 17);
            data += c + 1 == m.cols() ? '\n' : ',';
        }
    return data;
}
QString summary(const Session& s, const Analysis& a) {
    QString text;
    QTextStream out(&text);
    out.setRealNumberPrecision(10);
    out << s.task.toUpper() << "   " << s.mode << "   " << s.hz << " Hz   " << s.width
        << " 列/节点\n"
        << "输入 " << s.size() << " 行   " << s.batches.size() << " 批   入选 "
        << a.selection.accepted << " 行   完成 " << a.selection.faces << " 面\n";
    if (s.options["synthetic"].toBool())
        out << "合成数据，仅供离线验证。\n";
    if (s.options["matDecodedOnly"].toBool())
        out << "MAT 解码数据，不包含原始收发字节。\n";
    if (s.options["presenceEstimated"].toBool())
        out << "旧 MAT 根据非零数据推测在线节点，无法区分实际采样与沿用前帧。\n";
    if (s.options["estimated"].toBool())
        out << "缺少可靠分批时间，按每行一批估算，静止窗口和分面进度可能不同。\n";
    if (s.options["groupedByHostTime"].toBool())
        out << "根据相邻行相同的主机时间重建批次。\n";
    if (!s.captureOk())
        out << "采集中断、帧错误或缺帧，记录不完整，仅供排查。\n";
    if (a.selection.missing && s.captureOk())
        out << "所选节点缺帧，仅供诊断，禁止下发。\n";
    if (a.clockDiagnostic)
        out << "入选样本时间倒退。以下比例按原版计算，仅供诊断，禁止下发。\n";
    if (s.options.contains("capture")) {
        auto c = s.options["capture"].toObject();
        out << "收帧 " << c["frames"].toInteger() << "  错误 " << c["errors"].toInteger()
            << "  缺帧 " << c["gaps"].toInteger() << "  峰值积压 " << c["backlogBytes"].toInteger()
            << " B  录制队列峰值 " << c["queueBatches"].toInt() << " 批  最慢批次 "
            << c["maxBatchMs"].toDouble() << " ms\n";
    }
    if (s.task == "gyroCombined") {
        if (s.options["motorId"].toInt(-1) >= 0)
            out << "电机 " << s.options["motorId"].toInt() << "  ";
        const bool custom = s.options["measured"].toBool();
        out << (custom ? (s.options["synthetic"].toBool() ? "合成指定" : "实测") : "默认")
            << " rad/s";
        for (auto v : s.options["speeds"].toArray())
            out << "  " << v.toDouble();
        out << "\n";
        if (!s.options.contains("device") && !s.options["synthetic"].toBool())
            out << "联合记录没有设备标识，无法核对各档是否来自同一套设备。\n";
    }
    for (auto it = a.lowSpeedRows.cbegin(); it != a.lowSpeedRows.cend(); ++it)
        out << "节点 " << it.key() << " 动态 GYR 入选数据有 " << it.value()
            << " 行不超过 0.03 rad/s，请检查停机段。仅供诊断，禁止下发。\n";
    for (auto& n : a.results) {
        auto& f = n.fit;
        out << "\n节点 " << n.id << "    模长 RMSE   " << f.rmse(false) << " → " << f.rmse(true)
            << "    时间比例 " << f.rate << "\n偏置 xyz       对角 xyz       交叉 12 / 13 / 23\n";
        int i = 0;
        for (double v : f.params()) {
            out << v << ((++i % 3) ? "   " : "\n");
        }
    }
    if (s.task == "repairAcc" || s.task == "repairMag")
        for (auto it = a.metrics.cbegin(); it != a.metrics.cend(); ++it)
            out << "\n节点 " << it.key() << "   修正后模长标准差 " << it.value()(0)
                << "   上限 0.2";
    for (auto it = a.rejected.cbegin(); it != a.rejected.cend(); ++it)
        out << "\n节点 " << it.key() << "   未通过   " << it.value();
    for (auto& w : a.warnings)
        out << "\n注意  " << w;
    return text;
}
void report(const QString& dir, const Session& s, const Analysis& analysis) {
    s.check();
    require(QDir().mkpath(dir), "无法创建报告目录");
    const bool magLayout = s.task == "mag" && s.options["correctMagStride"].toBool();
    QString prefix = QDir(dir).filePath(magLayout ? QStringLiteral("magLayout") : s.task);
    saveFile(prefix + ".txt", summary(s, analysis).toUtf8());
    const auto feedback = QStringList{detectionText(s, analysis), calibrationText(s, analysis),
                                      motorText(s, analysis)}
                              .join('\n')
                              .trimmed();
    if (!feedback.isEmpty())
        saveFile(prefix + ".feedback.txt", (feedback + "\n").toUtf8());
    saveFile(prefix + ".options.json", QJsonDocument(s.options).toJson());
    const auto& selected = analysis.selection;
    if (!selected.directions.empty()) {
        Matrix speedsByDirection(selected.directions.size(), 11);
        for (size_t i = 0; i < selected.directions.size(); ++i) {
            const auto& stats = selected.directions[i];
            const int count = selected.counts.at(i);
            speedsByDirection.row(i) << double(i + 1), stats.center[0], stats.center[1],
                stats.center[2], count, stats.low, stats.minimum, stats.sum / count, stats.maximum,
                stats.completion,stats.last;
        }
        saveFile(prefix + ".directions.csv",
                 "direction,x,y,z,batches,low_batches,min_rad_s,mean_rad_s,max_rad_s,completion,last_s\n" +
                     csv(speedsByDirection));
    }
    if (s.task == "gyroCombined") {
        auto used = s.options["speeds"].toArray(), parts = s.options["parts"].toArray();
        Matrix boundaries(parts.size(), 7);
        int i = 0;
        for (auto item : parts) {
            auto p = item.toObject();
            boundaries.row(i++) << p["slot"].toInt() + 1, p["count"].toInt(),
                int(s.options["time"].toBool()), int(s.options["measured"].toBool()),
                used.at(0).toDouble(), used.at(1).toDouble(), used.at(2).toDouble();
        }
        saveFile(prefix + ".parts.csv", csv(boundaries));
    }
    for (auto it = analysis.extra.begin(); it != analysis.extra.end(); ++it)
        saveFile(
            prefix + "_" + QString::number(it.key()) +
                (s.task == "basic" || s.task.startsWith("detect") ? ".grade.csv" : ".result.csv"),
            csv(it.value()));
    for (auto it = analysis.metrics.cbegin(); it != analysis.metrics.cend(); ++it)
        saveFile(prefix + "_" + QString::number(it.key()) + ".metrics.csv", csv(it.value()));
    if (analysis.motorInput.rows()) {
        saveFile(prefix + ".input.csv", csv(analysis.motorInput));
        saveFile(prefix + ".turns.csv", QByteArray::number(s.options["circles"].toInt(10)));
    }
    if (analysis.selection.mask.size() == size_t(s.size())) {
        Matrix trace(s.size(), 3 + s.nodes.size() * s.width);
        Matrix mask(s.size(), 1);
        int r = 0, batch = 0;
        for (auto& b : s.batches) {
            ++batch;
            for (auto& row : b.rows) {
                trace(r, 0) = batch;
                trace(r, 1) = b.t;
                trace(r, 2) = row.present;
                int c = 3;
                for (auto& m : row.samples)
                    for (int j = 0; j < s.width; ++j)
                        trace(r, c++) = m[j];
                mask(r, 0) = analysis.selection.mask.at(r);
                ++r;
            }
        }
        saveFile(prefix + ".trace.csv", csv(trace));
        saveFile(prefix + ".mask.csv", csv(mask));
        Matrix info(1, 2 + s.nodes.size());
        info(0, 0) = s.hz;
        info(0, 1) = s.width;
        for (int j = 0; j < s.nodes.size(); ++j)
            info(0, j + 2) = s.nodes[j];
        saveFile(prefix + ".meta.csv", csv(info));
    }
    for (auto& n : analysis.results) {
        auto& f = n.fit;
        QString name = prefix + "_" + QString::number(n.id);
        Matrix p(1, 10);
        int j = 0;
        for (double v : f.params())
            p(0, j++) = v;
        p(0, 9) = s.task == "acc" || s.task == "mag" ? f.radius : f.rate;
        saveFile(name + ".params.csv", csv(p));
        saveFile(name + ".input.csv", csv(f.input));
        saveFile(name + ".corrected.csv", csv(f.corrected));
        if (f.iterations.rows())
            saveFile(name + ".iterations.csv", csv(f.iterations));
        Matrix residuals(f.input.rows(), 2);
        residuals.col(0) = f.input.rowwise().norm() - f.targets;
        residuals.col(1) = f.corrected.rowwise().norm() - f.targets;
        saveFile(name + ".residuals.csv", csv(residuals));
    }
}
QString compare(const QString& dir, const QString& ref, bool& ok) {
    QString result;
    QTextStream out(&result);
    ok = false;
    bool passed = true;
    auto names = QDir(ref).entryList({"*.csv"}, QDir::Files);
    names.removeAll("version.csv");
    require(!names.empty(), "找不到 MATLAB 参考输出");
    // A partial MATLAB export must not pass by silently shrinking the test set.
    auto required = QDir(dir).entryList({"*.params.csv", "*.corrected.csv", "*.wire.csv",
                                         "*.rows.csv", "*.result.csv", "*.input.csv", "*.mask.csv",
                                         "*.grade.csv", "*.metrics.csv", "*.iterations.csv",
                                         "*.invalidIteration.csv", "*.counts.csv"},
                                        QDir::Files);
    for (auto& name : required)
        require(names.contains(name), "缺少 MATLAB 对照文件 " + name);
    QMap<QString, bool> timeEnabled;
    for (auto name : names) {
        QFile a(QDir(dir).filePath(name)), b(QDir(ref).filePath(name));
        require(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly), "缺少比较文件 " + name);
        bool exact = name.contains(".mask.") || name.contains(".wire.") ||
                     name.contains(".grade.") || name.endsWith(".invalidIteration.csv") ||
                     name.endsWith(".counts.csv");
        double atol = exact ? 0 : 1e-9, rtol = exact ? 0 : 1e-8;
        const bool params = name.endsWith(".params.csv");
        const QString task = name.section('_', 0, 0);
        if (params && (task == "static" || task.startsWith("gyr")) &&
            !timeEnabled.contains(task)) {
            QFile options(QDir(dir).filePath(task + ".options.json"));
            require(options.open(QIODevice::ReadOnly), "缺少时间修正设置 " + task);
            timeEnabled[task] = json(options.readAll())["time"].toBool(task == "static");
        }
        const bool useTime = timeEnabled.value(task);
        int quantized = 0;
        double maxLsb = 0;
        double maxerr = 0, sum = 0;
        int count = 0, row = 0, worstRow = 1, worstCol = 1;
        QString fail;
        while (!a.atEnd() && !b.atEnd()) {
            ++row;
            auto x = a.readLine().trimmed().split(','), y = b.readLine().trimmed().split(',');
            require(x.size() == y.size(), name + " 列数不一致");
            for (int col = 0; col < x.size(); ++col) {
                bool u = false, v = false;
                double dx = x[col].toDouble(&u), dy = y[col].toDouble(&v);
                require(u && v && std::isfinite(dx) && std::isfinite(dy), name + " 存在非法数据");
                double e = std::abs(dx - dy);
                sum += e * e;
                ++count;
                if (e > maxerr) {
                    maxerr = e;
                    worstRow = row;
                    worstCol = col + 1;
                }
                // A floating-point PASS alone can hide a half-LSB boundary
                // crossing. Column 10 of ACC/MAG is a radius, not a clock.
                double lsb = 0;
                if (params && (col < 9 || (col == 9 && useTime))) {
                    const double scale = col == 9 ? 1e9 : 1e4;
                    lsb = std::abs(std::round(dx * scale) - std::round(dy * scale));
                    require(std::isfinite(lsb), name + " 参数量化溢出");
                    maxLsb = std::max(maxLsb, lsb);
                    ++quantized;
                }
                if ((lsb != 0 || e > atol + rtol * std::abs(dy)) && fail.isEmpty())
                    fail = QString(" first=(%1,%2)").arg(row).arg(col + 1);
            }
        }
        require(a.atEnd() && b.atEnd() && count > 0, name + " 行数不一致");
        if (!fail.isEmpty())
            passed = false;
        out << name << " n=" << count << " max=" << maxerr << " @(" << worstRow << "," << worstCol
            << ") rmse=" << std::sqrt(sum / count);
        if (quantized)
            out << " quantized=" << quantized << " max_lsb=" << maxLsb;
        out << (fail.isEmpty() ? " PASS" : " FAIL") << fail << "\n";
    }
    ok = passed;
    return result;
}
} // namespace vd
