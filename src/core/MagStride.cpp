#include "core/MagStride.h"
#include "core/Report.h"
#include <QDir>
#include <QTextStream>
#include <cmath>

namespace vd {
static MagEvaluation evaluate(const Session& s, const Selection& selected, int id,
                              const Matrix& common) {
    MagEvaluation e;
    try {
        auto f = sphere(samples(s, selected, id, 6), true, s.task == "repairMag");
        e.params = f.params();
        e.radius = f.radius;
        e.corrected = (common * f.w.transpose()).rowwise() + f.bias.transpose();
        e.residual = e.corrected.rowwise().norm().array() - f.radius;
        e.rmse = std::sqrt(e.residual.squaredNorm() / common.rows());
        require(e.corrected.allFinite() && std::isfinite(e.rmse), "评估残差非有限");
    } catch (const EllipsoidError& error) {
        e.invalidIteration = error.iteration;
        e.failure = QString::fromUtf8(error.what());
    } catch (const std::runtime_error& error) {
        e.invalidIteration = -1;
        e.failure = QString::fromUtf8(error.what());
    }
    return e;
}

MagComparison compareMagStride(Session s) {
    s.check();
    require((s.task == "mag" && s.mode == "qua") || (s.task == "repairMag" && s.mode == "after") ||
                (s.task == "view" && s.mode != "before"),
            "需要出厂 MAG 的 QuaRawTime 或修复 MAG 的校准后记录");
    s.task = s.width == 15 ? "mag" : "repairMag";
    MagComparison c;
    s.options["correctMagStride"] = false;
    c.legacy = selectSamples(s);
    s.options["correctMagStride"] = true;
    c.layout = selectSamples(s);
    // Evaluate both transforms on the same rows, including rows selected by only one path.
    Selection common;
    size_t i = 0;
    qsizetype batch = 0;
    for (auto& b : s.batches) {
        ++batch;
        for (size_t k = 0; k < b.rows.size(); ++k, ++i) {
            bool a = c.legacy.mask.at(i), d = c.layout.mask.at(i);
            c.overlap += a && d;
            common.mask.push_back(a || d);
            common.accepted += a || d;
            if (a != d && ++c.different == 1) {
                c.firstBatch = batch;
                c.firstRow = qsizetype(i) + 1;
                c.firstTime = b.t;
            }
        }
    }
    for (int id : s.nodes) {
        auto input = samples(s, common, id, 6);
        c.nodes.push_back({id, evaluate(s, c.legacy, id, input), evaluate(s, c.layout, id, input)});
    }
    return c;
}

QString writeMagComparison(const QString& dir, const Session& s, const MagComparison& c) {
    QDir out(dir);
    require(!out.exists() && QDir().mkpath(dir), "请指定新建的 MAG 诊断目录");
    QString text;
    QTextStream log(&text);
    log.setRealNumberPrecision(17);
    log << "MAG 离线诊断，禁止下发。legacy 为原版固定 10 列，layout 按实际列宽。\n"
        << "width=" << s.width << " rows=" << s.size() << " legacy=" << c.legacy.accepted
        << " layout=" << c.layout.accepted << " overlap=" << c.overlap
        << " different=" << c.different << " evaluation=" << c.overlap + c.different << "\n";
    if (c.firstBatch)
        log << "firstBatch=" << c.firstBatch << " firstRow=" << c.firstRow << " t=" << c.firstTime
            << " s (1-based)\n";
    else
        log << "掩码一致\n";
    if (!c.legacy.done || c.legacy.missing)
        log << "记录未完成、采集中断或有缺帧，仅供排查。\n";
    QByteArray masks = "row,batch,t,legacy,layout\n";
    qsizetype index = 0, batch = 0;
    QList<qsizetype> rows;
    for (auto& b : s.batches) {
        ++batch;
        for (size_t j = 0; j < b.rows.size(); ++j) {
            auto a = c.legacy.mask.at(index), d = c.layout.mask.at(index);
            ++index;
            if (a || d)
                rows << index;
            masks += QByteArray::number(index) + ',' + QByteArray::number(batch) + ',' +
                     QByteArray::number(b.t, 'g', 17) + ',' + QByteArray::number(a) + ',' +
                     QByteArray::number(d) + '\n';
        }
    }
    saveFile(out.filePath("masks.csv"), masks);
    // 即使拟合被拒绝也保留原始输入与批次，供原 get_mag 和 Orthogonal 独立复核。
    if (s.width == 15) {
        auto original = s;
        original.task = "mag";
        original.options["correctMagStride"] = false;
        Analysis exportOnly;
        exportOnly.selection = c.legacy;
        report(dir, original, exportOnly);
        QByteArray layoutMask;
        for (auto picked : c.layout.mask)
            layoutMask += picked ? "1\n" : "0\n";
        saveFile(out.filePath("magLayout.mask.csv"), layoutMask);
        // 原回调仅返回各自入选行的校正值。诊断表另用并集，不能按相同行号直接比较。
        for (const auto& node : c.nodes) {
            const auto writePath = [&](QString key, const Selection& sel, const MagEvaluation& e) {
                const auto prefix = out.filePath(key + "_" + QString::number(node.id));
                saveFile(prefix + ".invalidIteration.csv",
                         QByteArray::number(e.invalidIteration) + '\n');
                if (!e.failure.isEmpty())
                    return;
                Matrix params(1, 10);
                for (int i = 0; i < 9; ++i)
                    params(0, i) = e.params[i];
                params(0, 9) = e.radius;
                Matrix corrected(sel.accepted, 3);
                int count = 0;
                for (qsizetype i = 0; i < rows.size(); ++i)
                    if (sel.mask.at(rows[i] - 1))
                        corrected.row(count++) = e.corrected.row(i);
                require(count == sel.accepted, "MAG 掩码与入选行数不一致");
                saveFile(prefix + ".params.csv", csv(params));
                saveFile(prefix + ".corrected.csv", csv(corrected));
            };
            writePath("mag", c.legacy, node.legacy);
            writePath("magLayout", c.layout, node.layout);
        }
    }
    log << "评估行取并集。残差 = 校正模长 - 各自拟合半径 (G)。差值均为 layout - legacy。\n"
        << "参数顺序 bx by bz w11 w22 w33 w12 w13 w23\n";
    for (const auto& n : c.nodes) {
        log << "\nID " << n.id << "\n";
        auto describe = [&](const char* name, const MagEvaluation& e) {
            log << name;
            if (!e.failure.isEmpty()) {
                log << " 无法拟合 " << e.failure << "\n";
                return;
            }
            for (auto p : e.params)
                log << " " << p;
            log << "\nradius=" << e.radius << " rmse=" << e.rmse << " G\n";
        };
        describe("legacy", n.legacy);
        describe("layout", n.layout);
        if (!n.legacy.failure.isEmpty() || !n.layout.failure.isEmpty())
            continue;
        log << "delta";
        for (size_t i = 0; i < n.legacy.params.size(); ++i)
            log << " " << n.layout.params[i] - n.legacy.params[i];
        Matrix data(rows.size(), 6);
        for (qsizetype i = 0; i < rows.size(); ++i)
            data(i, 0) = double(rows[i]);
        data.col(1) = n.legacy.residual;
        data.col(2) = n.layout.residual;
        data.rightCols(3) = n.layout.corrected - n.legacy.corrected;
        log << "\nRMS(delta xyz) G";
        for (int j = 3; j < 6; ++j)
            log << " " << std::sqrt(data.col(j).squaredNorm() / data.rows());
        log << "\n";
        saveFile(out.filePath(QString("node-%1.csv").arg(n.id)),
                 "row,legacy_residual,layout_residual,dx,dy,dz\n" + csv(data));
    }
    saveFile(out.filePath("mag-stride.txt"), text.toUtf8());
    return text;
}
} // namespace vd
