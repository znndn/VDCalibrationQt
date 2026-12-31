#include "ui/ResultViewAdapter.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include "core/Feedback.h"
#include "core/MagStride.h"
#include "ui/Theme.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace vd::ui {

namespace {

constexpr double kAccScale = 9.8 * 8.0 / 32768.0;
constexpr double kGyrScale = 0.07 * std::numbers::pi / 180.0;
constexpr double kMagScale = 8.0 / 32768.0;

QString nodeTitle(const Session& s, int id) {
    return QStringLiteral("%1号 %2").arg(id).arg(sensorName(s.model, id));
}

QVector<double> colToVec(const Matrix& m, Eigen::Index col) {
    QVector<double> out;
    out.reserve(m.rows());
    for (Eigen::Index r = 0; r < m.rows(); ++r)
        out.push_back(m(r, col));
    return out;
}

QVector<double> normToVec(const Matrix& m) {
    QVector<double> out;
    out.reserve(m.rows());
    for (Eigen::Index r = 0; r < m.rows(); ++r)
        out.push_back(m.row(r).head<3>().norm());
    return out;
}

QVector<Eigen::Vector3d> matToPts(const Matrix& m) {
    QVector<Eigen::Vector3d> out;
    out.reserve(m.rows());
    for (Eigen::Index r = 0; r < m.rows(); ++r)
        out.push_back(Eigen::Vector3d(m(r, 0), m(r, 1), m(r, 2)));
    return out;
}

QVector<int> activeNodes(const Session& s, const QList<int>& selected) {
    QVector<int> ids;
    for (int id : s.nodes)
        if (selected.isEmpty() || selected.contains(id))
            ids.push_back(id);
    if (ids.isEmpty())
        for (int id : s.nodes)
            ids.push_back(id);
    return ids;
}

FigurePageSpec makeOrthogonalityPage(const Analysis& a, const QString& title) {
    FigurePageSpec page;
    page.tabTitle = QStringLiteral("比例正交");
    page.windowTitle = title;
    page.forcedRows = 2;
    page.forcedCols = 3;
    if (a.results.empty())
        return page;

    const QStringList labels{
        QStringLiteral("|Wxx - 1|"), QStringLiteral("|Wyy - 1|"), QStringLiteral("|Wzz - 1|"),
        QStringLiteral("|Wxy|"),     QStringLiteral("|Wxz|"),     QStringLiteral("|Wyz|"),
    };
    const auto& pal = plotPalette();
    for (int k = 0; k < 6; ++k) {
        FigureItem item;
        item.kind = FigureItem::Kind::Plot2D;
        item.label = labels.at(k);
        item.spec2D.title = labels.at(k);
        item.spec2D.xLabel = QStringLiteral("节点序号 (ID)");
        item.spec2D.forceYMinZero = true;
        Series2D ser;
        ser.name = labels.at(k);
        ser.color = pal.seriesColor(k);
        ser.markers = true;
        for (const auto& n : a.results) {
            const auto& w = n.fit.w;
            double v = 0.0;
            if (k < 3)
                v = std::abs(w(k, k) - 1.0);
            else if (k == 3)
                v = std::abs(w(0, 1));
            else if (k == 4)
                v = std::abs(w(0, 2));
            else
                v = std::abs(w(1, 2));
            ser.x.push_back(double(n.id));
            ser.y.push_back(v);
        }
        item.spec2D.series.push_back(std::move(ser));
        page.items.push_back(std::move(item));
    }
    return page;
}

void addNormAnd3DPages(QVector<FigurePageSpec>& pages, const Session& s, const QVector<int>& ids,
                       const QMap<int, Matrix>& rawMap, const QMap<int, Matrix>& corrMap,
                       const QMap<int, double>& targetMap, const QString& prefix,
                       const QString& unit, bool want3D, bool threeAxisRedBlue = false,
                       bool threeAxisAfterOnly = false, const QString& note = {}) {
    const auto& pal = plotPalette();
    FigurePageSpec normPage;
    normPage.tabTitle = prefix + QStringLiteral("模长");
    normPage.windowTitle = QStringLiteral("【%1】模长对比").arg(prefix);
    normPage.subtitle = note;

    FigurePageSpec p3dPage;
    p3dPage.tabTitle = prefix + QStringLiteral(" 3D");
    p3dPage.windowTitle = QStringLiteral("【%1】三维轨迹对比").arg(prefix);
    p3dPage.subtitle = note;

    FigurePageSpec axisPage;
    axisPage.tabTitle = threeAxisRedBlue ? QStringLiteral("三轴前后") : QStringLiteral("校准后三轴");
    axisPage.windowTitle = QStringLiteral("【%1】%2").arg(prefix, axisPage.tabTitle);
    axisPage.subtitle = note;

    for (int id : ids) {
        if (!rawMap.contains(id) || !corrMap.contains(id))
            continue;
        const auto& raw = rawMap.value(id);
        const auto& corr = corrMap.value(id);
        const QString title = nodeTitle(s, id);

        FigureItem ni;
        ni.kind = FigureItem::Kind::Plot2D;
        ni.label = title + QStringLiteral(" 模长");
        ni.spec2D.title = title;
        ni.spec2D.xLabel = QStringLiteral("采样序号");
        ni.spec2D.yLabel = unit;
        {
            Series2D sb;
            sb.name = QStringLiteral("校准前");
            sb.y = normToVec(raw);
            sb.color = pal.seriesColor(0);
            sb.markers = sb.y.size() <= 160;
            Series2D sa;
            sa.name = QStringLiteral("校准后");
            sa.y = normToVec(corr);
            sa.color = pal.seriesColor(1);
            sa.markers = sa.y.size() <= 160;
            ni.spec2D.series = {sb, sa};
            if (targetMap.contains(id)) {
                ni.spec2D.hLines.push_back(
                    {targetMap.value(id),
                     QStringLiteral("目标 %1").arg(targetMap.value(id), 0, 'g', 5),
                     pal.seriesColor(2), Qt::DashLine});
            }
        }
        normPage.items.push_back(std::move(ni));

        if (want3D) {
            FigureItem ti;
            ti.kind = FigureItem::Kind::Plot3D;
            ti.label = title + QStringLiteral(" 3D");
            ti.spec3D.title = title;
            ti.spec3D.xLabel = QStringLiteral("X (%1)").arg(unit);
            ti.spec3D.yLabel = QStringLiteral("Y (%1)").arg(unit);
            ti.spec3D.zLabel = QStringLiteral("Z (%1)").arg(unit);
            ti.spec3D.refSphereRadius = targetMap.value(id, 0.0);
            Series3D sb;
            sb.name = QStringLiteral("校准前");
            sb.points = matToPts(raw);
            sb.color = pal.seriesColor(0);
            sb.drawMarkers = sb.points.size() <= 400;
            Series3D sa;
            sa.name = QStringLiteral("校准后");
            sa.points = matToPts(corr);
            sa.color = pal.seriesColor(1);
            sa.drawMarkers = sa.points.size() <= 400;
            ti.spec3D.series = {sb, sa};
            p3dPage.items.push_back(std::move(ti));
        }

        if (threeAxisRedBlue || threeAxisAfterOnly) {
            FigureItem ai;
            ai.kind = FigureItem::Kind::Plot2D;
            ai.label = title + (threeAxisRedBlue ? QStringLiteral(" 三轴前后") : QStringLiteral(" 三轴"));
            ai.spec2D.title = title;
            ai.spec2D.xLabel = QStringLiteral("采样序号");
            ai.spec2D.yLabel = unit;
            const QStringList xyz{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
            if (threeAxisRedBlue) {
                for (int c = 0; c < 3; ++c) {
                    Series2D sr;
                    sr.name = QStringLiteral("前 %1").arg(xyz.at(c));
                    sr.y = colToVec(raw, c);
                    sr.color = QColor(0x00, 0x55, 0xCC);
                    sr.markers = false;
                    ai.spec2D.series.push_back(std::move(sr));
                }
                for (int c = 0; c < 3; ++c) {
                    Series2D sc;
                    sc.name = QStringLiteral("后 %1").arg(xyz.at(c));
                    sc.y = colToVec(corr, c);
                    sc.color = QColor(0xDC, 0x26, 0x26);
                    sc.markers = false;
                    ai.spec2D.series.push_back(std::move(sc));
                }
            } else {
                for (int c = 0; c < 3; ++c) {
                    Series2D sc;
                    sc.name = xyz.at(c);
                    sc.y = colToVec(corr, c);
                    sc.color = pal.seriesColor(c);
                    sc.markers = sc.y.size() <= 160;
                    ai.spec2D.series.push_back(std::move(sc));
                }
            }
            axisPage.items.push_back(std::move(ai));
        }
    }

    if (!normPage.items.isEmpty())
        pages.push_back(std::move(normPage));
    if (want3D && !p3dPage.items.isEmpty())
        pages.push_back(std::move(p3dPage));
    if ((threeAxisRedBlue || threeAxisAfterOnly) && !axisPage.items.isEmpty())
        pages.push_back(std::move(axisPage));
}

void addMagStridePage(QVector<FigurePageSpec>& pages, const Session& s, const QVector<int>& ids,
                      const MagComparison& comp) {
    const auto& pal = plotPalette();

    FigurePageSpec page;
    page.tabTitle = QStringLiteral("MAG 双路径对照");
    page.windowTitle = QStringLiteral("MAG 选样双路径对照（仅诊断，出厂 MAG 禁写）");
    page.subtitle = QStringLiteral("原版 %1 行 / 按布局 %2 行 / 交集 %3 / 分歧 %4%5")
                        .arg(comp.legacy.accepted)
                        .arg(comp.layout.accepted)
                        .arg(comp.overlap)
                        .arg(comp.different)
                        .arg(comp.firstBatch ? QStringLiteral("（首处分歧：第 %1 批 / 行 %2）")
                                                   .arg(comp.firstBatch)
                                                   .arg(comp.firstRow)
                                             : QString());

    // Mask comparison timeline
    if (!comp.legacy.mask.empty() && comp.legacy.mask.size() == comp.layout.mask.size()) {
        FigureItem mi;
        mi.kind = FigureItem::Kind::Plot2D;
        mi.label = QStringLiteral("选样掩码差异");
        mi.spec2D.title = QStringLiteral("逐行选样掩码（0/1，分歧 %1 行）").arg(comp.different);
        mi.spec2D.xLabel = QStringLiteral("原始行号");
        mi.spec2D.yLabel = QStringLiteral("入选标记");
        mi.spec2D.forceYMinZero = true;
        mi.spec2D.fixedYMaxHint = 2.4;
        Series2D sl, ly;
        sl.name = QStringLiteral("原版 10 列选样");
        sl.color = pal.seriesColor(0);
        ly.name = QStringLiteral("按布局选样 (+1.15 偏移)");
        ly.color = pal.seriesColor(1);
        const size_t n = comp.legacy.mask.size();
        sl.y.reserve(qsizetype(n));
        ly.y.reserve(qsizetype(n));
        for (size_t i = 0; i < n; ++i) {
            sl.y.push_back(double(comp.legacy.mask[i]));
            ly.y.push_back(double(comp.layout.mask[i]) + 1.15);
        }
        mi.spec2D.series = {sl, ly};
        if (comp.firstRow > 0) {
            mi.spec2D.vLines.push_back(
                {double(comp.firstRow), QStringLiteral("首处分歧行 %1").arg(comp.firstRow),
                 QColor(0xDC, 0x26, 0x26), Qt::DashLine});
        }
        page.items.push_back(std::move(mi));
    }

    // Per-node residual comparison
    for (const auto& n : comp.nodes) {
        if (!ids.contains(n.id))
            continue;
        if (!n.legacy.failure.isEmpty() || !n.layout.failure.isEmpty())
            continue;
        FigureItem ni;
        ni.kind = FigureItem::Kind::Plot2D;
        ni.label = nodeTitle(s, n.id) + QStringLiteral(" 残差对比");
        ni.spec2D.title = QStringLiteral("%1 模长残差 (R=%2 / %3 G)")
                              .arg(nodeTitle(s, n.id))
                              .arg(n.legacy.radius, 0, 'g', 6)
                              .arg(n.layout.radius, 0, 'g', 6);
        ni.spec2D.xLabel = QStringLiteral("样本序号");
        ni.spec2D.yLabel = QStringLiteral("G");
        Series2D s1, s2;
        s1.name = QStringLiteral("原版路径残差");
        s1.color = pal.seriesColor(0);
        s1.y.reserve(n.legacy.residual.size());
        for (Eigen::Index i = 0; i < n.legacy.residual.size(); ++i)
            s1.y.push_back(n.legacy.residual[i]);
        s2.name = QStringLiteral("按布局路径残差");
        s2.color = pal.seriesColor(1);
        s2.y.reserve(n.layout.residual.size());
        for (Eigen::Index i = 0; i < n.layout.residual.size(); ++i)
            s2.y.push_back(n.layout.residual[i]);
        ni.spec2D.series = {s1, s2};
        ni.spec2D.hLines.push_back({0.0, QString(), QColor(0x88, 0x88, 0x88), Qt::DotLine});
        page.items.push_back(std::move(ni));
    }
    if (!page.items.isEmpty())
        pages.push_back(std::move(page));
}

void addDirectionSpeedPage(QVector<FigurePageSpec>& pages, const Selection& sel) {
    if (sel.directions.empty())
        return;
    const auto& pal = plotPalette();
    FigurePageSpec page;
    page.tabTitle = QStringLiteral("方向速率");
    page.windowTitle = QStringLiteral("动态 GYR 分面方向速率统计（虚线 = 0.03 rad/s 门限）");

    FigureItem item;
    item.kind = FigureItem::Kind::Plot2D;
    item.label = QStringLiteral("各方向速率");
    item.spec2D.title = QStringLiteral("各聚类方向角速度范围（min / mean / max）");
    item.spec2D.xLabel = QStringLiteral("方向编号");
    item.spec2D.yLabel = QStringLiteral("rad/s");
    item.spec2D.forceYMinZero = true;

    Series2D sMin, sMean, sMax;
    sMin.name = QStringLiteral("最小 rad/s");
    sMin.color = pal.seriesColor(5);
    sMin.markers = true;
    sMean.name = QStringLiteral("平均 rad/s");
    sMean.color = pal.seriesColor(0);
    sMean.markers = true;
    sMax.name = QStringLiteral("最大 rad/s");
    sMax.color = pal.seriesColor(1);
    sMax.markers = true;

    for (size_t i = 0; i < sel.directions.size(); ++i) {
        const auto& d = sel.directions[i];
        const int cnt = std::max(1, i < sel.counts.size() ? sel.counts[i] : 1);
        const double x = double(i + 1);
        sMin.x.push_back(x);
        sMin.y.push_back(d.minimum);
        sMean.x.push_back(x);
        sMean.y.push_back(d.sum / cnt);
        sMax.x.push_back(x);
        sMax.y.push_back(d.maximum);
        if (d.low > 0) {
            item.spec2D.vLines.push_back({x, QString(), QColor(0xDC, 0x26, 0x26, 120), Qt::DotLine});
        }
    }
    item.spec2D.series = {sMin, sMean, sMax};
    item.spec2D.hLines.push_back({gyroSpeedReference, QStringLiteral("0.03 rad/s 低速界限"),
                                  QColor(0xDC, 0x26, 0x26), Qt::DashLine});
    page.items.push_back(std::move(item));
    pages.push_back(std::move(page));
}

void buildGates(const Session& s, const Analysis& a, bool isReplay, ResultBundle& out) {
    auto& gates = out.gates;
    if (isReplay)
        gates.push_back({QStringLiteral("离线回放 · 禁止下发"), GateBadge::Kind::Warn,
                         QStringLiteral("回放记录不可直接写入实机")});
    if (s.options["synthetic"].toBool())
        gates.push_back({QStringLiteral("合成示例"), GateBadge::Kind::Neutral,
                         QStringLiteral("合成数据仅用于验证与演示，不能作生产参数")});
    if (s.options["matDecodedOnly"].toBool())
        gates.push_back({QStringLiteral("MAT 导入 · 禁写"), GateBadge::Kind::Warn,
                         QStringLiteral("不包含串口原始收发字节")});
    if (s.task == "mag")
        gates.push_back({QStringLiteral("出厂 MAG 默认禁写"), GateBadge::Kind::Danger,
                         QStringLiteral("原版 10 列选样 / 15 列求解存在分歧，仅展示双路径诊断")});
    if (!s.captureOk())
        gates.push_back({QStringLiteral("采集中断/缺帧"), GateBadge::Kind::Danger,
                         QStringLiteral("记录不完整，仅供排查")});
    if (a.selection.missing > 0)
        gates.push_back({QStringLiteral("缺帧批 %1").arg(a.selection.missing),
                         GateBadge::Kind::Danger, QStringLiteral("存在缺帧批次，禁止写入")});
    if (!a.lowSpeedRows.isEmpty()) {
        qsizetype total = 0;
        for (auto v : a.lowSpeedRows)
            total += v;
        gates.push_back({QStringLiteral("低速 GYR %1 行 · 禁写").arg(total),
                         GateBadge::Kind::Danger,
                         QStringLiteral("入选动态 GYR 存在 <= 0.03 rad/s 低速行")});
    }
    if (s.task == "motor" && !a.motorSpeedEligible) {
        const int turns = s.options["circles"].toInt(10);
        gates.push_back({turns != 10 ? QStringLiteral("电机非 10 圈 · 禁存")
                                     : QStringLiteral("电机结果仅诊断"),
                         GateBadge::Kind::Danger,
                         QStringLiteral("不满足 10 圈实测速度准入条件")});
    }
    if (!a.rejected.isEmpty())
        gates.push_back({QStringLiteral("未通过节点 %1 个").arg(a.rejected.size()),
                         GateBadge::Kind::Danger, QStringLiteral("存在求解失败或异常节点")});
    for (const auto& w : a.warnings)
        if (w.contains(QStringLiteral("时间倒退")))
            out.clockWarning = true;
    if (out.clockWarning)
        gates.push_back({QStringLiteral("检测到时钟回跳"), GateBadge::Kind::Danger,
                         QStringLiteral("请核对原始与入选行。入选时间倒退时停止时间拟合。")});
    if (s.task != "view" && s.task != "motor" && s.task != "angle" && !a.selection.done)
        gates.push_back({QStringLiteral("未达自动结束条件"), GateBadge::Kind::Warn,
                         QStringLiteral("仅作诊断参考")});
    if (out.isDetection) {
        if (out.nodeGrades.values().contains(2))
            gates.push_back({QStringLiteral("检测异常"), GateBadge::Kind::Danger, {}});
        else if (out.nodeGrades.values().contains(1))
            gates.push_back({QStringLiteral("性能下降"), GateBadge::Kind::Warn, {}});
        else if (a.complete(s) && !out.nodeGrades.isEmpty() &&
                 std::all_of(out.nodeGrades.cbegin(), out.nodeGrades.cend(),
                             [](int grade) { return grade == 0; }))
            gates.push_back({QStringLiteral("检测正常"), GateBadge::Kind::Ok, {}});
        return;
    }
    if (gates.isEmpty() && a.complete(s))
        gates.push_back({QStringLiteral("复算完成"), GateBadge::Kind::Ok, {}});
}

void buildParamTable(const Session& s, const Analysis& a, bool replay, ResultBundle& out) {
    if (!a.results.empty() || (!out.isDetection && !a.rejected.isEmpty())) {
        const bool mag = s.task.contains("mag", Qt::CaseInsensitive);
        const bool sphere = mag || s.task.contains("acc", Qt::CaseInsensitive);
        const bool timed = s.width == 15 && s.options["time"].toBool(s.task == "static");
        const bool readOnly = replay || s.options["synthetic"].toBool() ||
                              s.options["matDecodedOnly"].toBool();
        const auto scaleHeader = !sphere ? QStringLiteral("时间比例")
                                         : mag ? QStringLiteral("半径 (G)") : QStringLiteral("半径 (m/s²)");
        out.paramHeaders = {
            QStringLiteral("节点"),     QStringLiteral("bias X"),   QStringLiteral("bias Y"),
            QStringLiteral("bias Z"),   QStringLiteral("Wxx"),      QStringLiteral("Wyy"),
            QStringLiteral("Wzz"),      QStringLiteral("Wxy"),      QStringLiteral("Wxz"),
            QStringLiteral("Wyz"),      scaleHeader, QStringLiteral("RMSE 前→后"),
            QStringLiteral("状态"),
        };
        for (const auto& n : a.results) {
            const auto p = n.fit.params();
            QStringList row;
            row << QString::number(n.id);
            for (double v : p)
                row << QString::number(v, 'g', 7);
            row << (sphere ? QString::number(n.fit.radius, 'g', 8)
                           : timed ? QString::number(n.fit.rate, 'g', 12) : QStringLiteral("未启用"));
            if (n.fit.targets.size() == n.fit.input.rows() && n.fit.input.rows() > 0) {
                row << QStringLiteral("%1 → %2")
                           .arg(n.fit.rmse(false), 0, 'g', 4)
                           .arg(n.fit.rmse(true), 0, 'g', 4);
            } else {
                row << QStringLiteral("—");
            }
            row << (a.lowSpeedRows.contains(n.id) ? QStringLiteral("低速拦截")
                    : s.task == "mag" || !a.complete(s) ? QStringLiteral("禁写诊断")
                    : out.clockWarning ? QStringLiteral("核对时钟")
                    : readOnly ? QStringLiteral("只读")
                               : QStringLiteral("待预览"));
            out.paramRows.push_back(std::move(row));
        }
        for (auto it = a.rejected.cbegin(); it != a.rejected.cend(); ++it) {
            QStringList row;
            row << QString::number(it.key());
            for (int k = 0; k < 11; ++k)
                row << QStringLiteral("—");
            row << it.value();
            out.paramRows.push_back(std::move(row));
        }
        return;
    }

    if (out.isDetection && !a.extra.isEmpty()) {
        out.paramHeaders = {QStringLiteral("节点"), QStringLiteral("名称"), QStringLiteral("ACC"),
                            QStringLiteral("GYR"), QStringLiteral("MAG"), QStringLiteral("指标详情")};
        const QStringList gNames{QStringLiteral("正常"), QStringLiteral("下降"),
                                 QStringLiteral("异常"), QStringLiteral("缺失"),
                                 QStringLiteral("无法评级")};
        for (int id : s.nodes) {
            if (!a.extra.contains(id))
                continue;
            const auto& lv = a.extra.value(id);
            QStringList row;
            row << QString::number(id) << sensorName(s.model, id);
            for (int j = 0; j < 3; ++j) {
                const int g = int(lv(j));
                row << (g >= 0 && g < gNames.size() ? gNames.at(g) : QStringLiteral("—"));
            }
            QString detail;
            if (a.metrics.contains(id)) {
                const auto& m = a.metrics.value(id);
                if (s.task == "detectStatic")
                    detail = QStringLiteral("ACC超0.2/0.4: %1/%2 行 · GYR截尾: %3, %4, %5 AD")
                                 .arg(m(0))
                                 .arg(m(1))
                                 .arg(m(2), 0, 'g', 4)
                                 .arg(m(3), 0, 'g', 4)
                                 .arg(m(4), 0, 'g', 4);
                else if (s.task == "detectDynamic")
                    detail = QStringLiteral("差值 std=%1 G · 校正后 std=%2 G")
                                 .arg(m(3), 0, 'g', 5)
                                 .arg(m(4), 0, 'g', 5);
                else
                    detail = QStringLiteral("二阶差分=0 最大 %1 行 · 跳变最大 %2 行")
                                 .arg(m.row(0).maxCoeff())
                                 .arg(m.row(1).maxCoeff());
            } else if (a.rejected.contains(id)) {
                detail = a.rejected.value(id);
            }
            row << detail;
            out.paramRows.push_back(std::move(row));
        }
    }
}

} // namespace

Plot2DSpec buildLiveNodePlot(const Session& s, int id, const DataViewOptions& opts) {
    Plot2DSpec spec;
    const auto pos = s.nodes.indexOf(id);
    if (pos < 0) {
        spec.title = QStringLiteral("节点 %1 不在当前记录中").arg(id);
        return spec;
    }
    const int type = opts.dataMenuIndex;
    if (type < 0 || type > 4 || (type >= 3 && s.width < 15)) {
        spec.title = QStringLiteral("本记录无四元数/时间列");
        return spec;
    }
    const int offset = type == 4 ? 9 : (type == 3 ? 11 : type * 3);
    const int count = type == 4 ? 2 : (type == 3 ? 4 : 3);
    const bool norm = opts.norm && type != 4;
    const bool ad = opts.ad && type < 3;
    const double scales[]{kAccScale, kGyrScale, kMagScale};
    const QStringList units{QStringLiteral("m/s²"), QStringLiteral("rad/s"), QStringLiteral("G"),
                            QStringLiteral("q"), QStringLiteral("s")};
    const QStringList axisNames = type == 4   ? QStringList{QStringLiteral("主机 s"), QStringLiteral("传感器 s")}
                                  : type == 3 ? QStringList{QStringLiteral("w"), QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z")}
                                              : QStringList{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};

    spec.title = QStringLiteral("%1 · %2%3")
                     .arg(nodeTitle(s, id), opts.dataLabel, ad ? QStringLiteral(" (AD)") : QString());
    spec.xLabel = QStringLiteral("采样序号");
    spec.yLabel = ad ? QStringLiteral("AD") : units.value(type);

    const auto& pal = plotPalette();
    const int nSeries = norm ? 1 : count;
    spec.series.resize(nSeries);
    for (int j = 0; j < nSeries; ++j) {
        spec.series[j].name = norm ? QStringLiteral("模值") : axisNames.at(j);
        spec.series[j].color = pal.seriesColor(j);
        spec.series[j].markers = false;
    }

    const qsizetype total = s.size();
    const qsizetype start = std::max<qsizetype>(0, total - std::max(1, opts.plotLen));
    qsizetype k = 0;
    for (const auto& b : s.batches) {
        for (const auto& r : b.rows) {
            if (k++ < start || !(r.present & (1u << id)))
                continue;
            double ss = 0.0;
            for (int j = 0; j < count; ++j) {
                const double v = r.samples[pos][offset + j] / (ad ? scales[type] : 1.0);
                ss += v * v;
                if (!norm)
                    spec.series[j].y.push_back(v);
            }
            if (norm)
                spec.series[0].y.push_back(std::sqrt(ss));
        }
    }
    return spec;
}

ResultBundle buildResultBundle(const Session& s, const Analysis& a, const QList<int>& selectedIds,
                               const DataViewOptions& viewOpts, bool isReplay) {
    ResultBundle out;
    out.isDetection =
        (s.task == "basic" || s.task == "detectStatic" || s.task == "detectDynamic");
    out.hasResults = !a.results.empty() || !a.extra.isEmpty() || !a.selection.mask.empty();
    const auto ids = activeNodes(s, selectedIds);
    const auto& pal = plotPalette();

    // Populate mannequin worst grade per node for detection coloring.
    if (out.isDetection) {
        for (auto it = a.extra.cbegin(); it != a.extra.cend(); ++it) {
            int worst = 0;
            const auto& lv = it.value();
            for (Eigen::Index j = 0; j < lv.cols(); ++j) {
                const int g = int(lv(j));
                if (g == 2)
                    worst = 2;
                else if (g == 1 && worst != 2)
                    worst = 1;
                else if (g >= 3 && worst == 0)
                    worst = g;
            }
            out.nodeGrades[it.key()] = worst;
        }
    }

    buildGates(s, a, isReplay, out);
    buildParamTable(s, a, isReplay, out);

    // 1. DataView multi-node subplot grid
    if (s.task == "view") {
        FigurePageSpec page;
        page.tabTitle = QStringLiteral("多节点波形");
        page.windowTitle = QStringLiteral("数据可视化 · %1").arg(viewOpts.dataLabel);
        for (int id : ids) {
            FigureItem item;
            item.kind = FigureItem::Kind::Plot2D;
            item.label = nodeTitle(s, id);
            item.spec2D = buildLiveNodePlot(s, id, viewOpts);
            page.items.push_back(std::move(item));
        }
        if (!page.items.isEmpty())
            out.pages.push_back(std::move(page));
        return out;
    }

    // 2. Basic detection: 3 multi-node raw data figures
    if (s.task == "basic" && !a.selection.mask.empty() && a.selection.accepted > 0) {
        const QStringList titles{QStringLiteral("力速度原始数据"), QStringLiteral("角速度原始数据"),
                                 QStringLiteral("磁感应原始数据")};
        const QStringList units{QStringLiteral("m/s²"), QStringLiteral("rad/s"), QStringLiteral("G")};
        // A held glove value is useful in the decoder but is not a fresh measurement.
        QMap<int, Matrix> fresh;
        for (int id : ids) {
            const auto pos = s.nodes.indexOf(id);
            Matrix data(a.selection.accepted, 9);
            int count = 0;
            size_t index = 0;
            for (const auto& batch : s.batches)
                for (const auto& row : batch.rows) {
                    if (!a.selection.mask.at(index++) || !(row.present & (1u << id)))
                        continue;
                    const auto& sample = row.samples.at(pos);
                    for (int c = 0; c < 9; ++c)
                        data(count, c) = sample[c];
                    ++count;
                }
            if (count) {
                data.conservativeResize(count, 9);
                fresh.insert(id, std::move(data));
            }
        }
        for (int kind = 0; kind < 3; ++kind) {
            FigurePageSpec page;
            page.tabTitle = titles.at(kind);
            page.windowTitle = titles.at(kind);
            for (int id : ids) {
                const auto it = fresh.constFind(id);
                if (it == fresh.cend())
                    continue;
                FigureItem item;
                item.kind = FigureItem::Kind::Plot2D;
                item.label = nodeTitle(s, id) + QStringLiteral(" ") + titles.at(kind);
                item.spec2D.title = nodeTitle(s, id);
                item.spec2D.xLabel = QStringLiteral("入选采样序号");
                item.spec2D.yLabel = units.at(kind);
                const QStringList xyz{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
                for (int c = 0; c < 3; ++c) {
                    Series2D ser;
                    ser.name = xyz.at(c);
                    ser.color = pal.seriesColor(c);
                    ser.y = colToVec(it.value(), 3 * kind + c);
                    item.spec2D.series.push_back(std::move(ser));
                }
                page.items.push_back(std::move(item));
            }
            if (!page.items.isEmpty())
                out.pages.push_back(std::move(page));
        }
        return out;
    }

    // 3. Static performance detection: yellow/red bands matching VDCalibrationTools.m
    if (s.task == "detectStatic" && !a.selection.mask.empty() && a.selection.accepted > 0) {
        FigurePageSpec accPage, gyrPage;
        accPage.tabTitle = QStringLiteral("力速度性能");
        accPage.windowTitle = QStringLiteral("力速度性能曲线（||a|-9.8|）");
        gyrPage.tabTitle = QStringLiteral("角速度性能");
        gyrPage.windowTitle = QStringLiteral("角速度性能曲线（|g| / w_s，单位 AD）");

        for (int id : ids) {
            Matrix am, gm;
            try {
                am = samples(s, a.selection, id, 0, 3);
                gm = samples(s, a.selection, id, 3, 3);
            } catch (...) {
                continue;
            }
            // ACC figure
            {
                FigureItem item;
                item.kind = FigureItem::Kind::Plot2D;
                item.label = nodeTitle(s, id) + QStringLiteral(" ACC 性能");
                item.spec2D.title = nodeTitle(s, id);
                item.spec2D.xLabel = QStringLiteral("入选采样序号");
                item.spec2D.yLabel = QStringLiteral("m/s²");
                item.spec2D.forceYMinZero = true;
                item.spec2D.fixedYMaxHint = 0.79;
                item.spec2D.bands = {
                    {0.0, 0.2, pal.bandGood, QStringLiteral("优异")},
                    {0.2, 0.4, pal.bandWarn, QStringLiteral("一般")},
                    {0.4, 0.8, pal.bandBad, QStringLiteral("差")},
                };
                Series2D ser;
                ser.name = QStringLiteral("||a| - 9.8|");
                ser.color = pal.seriesColor(0);
                ser.y.reserve(am.rows());
                for (Eigen::Index r = 0; r < am.rows(); ++r)
                    ser.y.push_back(std::abs(am.row(r).norm() - 9.8));
                item.spec2D.series.push_back(std::move(ser));
                accPage.items.push_back(std::move(item));
            }
            // GYR figure
            {
                FigureItem item;
                item.kind = FigureItem::Kind::Plot2D;
                item.label = nodeTitle(s, id) + QStringLiteral(" GYR 性能");
                item.spec2D.title = nodeTitle(s, id);
                item.spec2D.xLabel = QStringLiteral("入选采样序号");
                item.spec2D.yLabel = QStringLiteral("AD");
                item.spec2D.forceYMinZero = true;
                item.spec2D.fixedYMaxHint = 49.0;
                item.spec2D.bands = {
                    {0.0, 10.0, pal.bandGood, QStringLiteral("优异")},
                    {10.0, 30.0, pal.bandWarn, QStringLiteral("一般")},
                    {30.0, 50.0, pal.bandBad, QStringLiteral("差")},
                };
                const QStringList xyz{QStringLiteral("|gx|"), QStringLiteral("|gy|"), QStringLiteral("|gz|")};
                for (int c = 0; c < 3; ++c) {
                    Series2D ser;
                    ser.name = xyz.at(c);
                    ser.color = pal.seriesColor(c);
                    ser.y.reserve(gm.rows());
                    for (Eigen::Index r = 0; r < gm.rows(); ++r)
                        ser.y.push_back(std::abs(gm(r, c)) / kGyrScale);
                    item.spec2D.series.push_back(std::move(ser));
                }
                gyrPage.items.push_back(std::move(item));
            }
        }
        if (!accPage.items.isEmpty())
            out.pages.push_back(std::move(accPage));
        if (!gyrPage.items.isEmpty())
            out.pages.push_back(std::move(gyrPage));
        return out;
    }

    // 4. Dynamic performance detection: MAG bands + d1/d2 comparison with MO bias in title
    if (s.task == "detectDynamic" && !a.selection.mask.empty() && a.selection.accepted > 0) {
        FigurePageSpec magPage, cmpPage;
        magPage.tabTitle = QStringLiteral("磁感应性能");
        magPage.windowTitle = QStringLiteral("磁感应性能曲线（色带同 MATLAB，评级按 std > 0.01 / 0.02 G）");
        cmpPage.tabTitle = QStringLiteral("磁感应对比");
        cmpPage.windowTitle = QStringLiteral("磁感应对比曲线 (d1 原始 vs d2 偏置修正)");

        for (int id : ids) {
            Matrix m;
            try {
                m = samples(s, a.selection, id, 6, 3);
            } catch (...) {
                continue;
            }
            Fit fit;
            try {
                fit = fitOffset(m, true);
            } catch (...) {
                continue;
            }
            Eigen::ArrayXd d1 = m.rowwise().norm().array();
            Eigen::ArrayXd d2 = fit.corrected.rowwise().norm().array();
            const double shift = d2.mean() - d1.mean();

            FigureItem mi;
            mi.kind = FigureItem::Kind::Plot2D;
            mi.label = nodeTitle(s, id) + QStringLiteral(" MAG 性能");
            mi.spec2D.title = nodeTitle(s, id);
            mi.spec2D.xLabel = QStringLiteral("入选采样序号");
            mi.spec2D.yLabel = QStringLiteral("G");
            mi.spec2D.forceYMinZero = true;
            mi.spec2D.fixedYMaxHint = 0.06;
            mi.spec2D.bands = {
                {0.0, 0.02, pal.bandGood, QStringLiteral("优异")},
                {0.02, 0.04, pal.bandWarn, QStringLiteral("一般")},
                {0.04, 0.06, pal.bandBad, QStringLiteral("差")},
            };
            Series2D sDev;
            sDev.name = QStringLiteral("|d1 - d2 - mean(d1) + mean(d2)|");
            sDev.color = pal.seriesColor(0);
            sDev.y.reserve(d1.size());
            for (Eigen::Index r = 0; r < d1.size(); ++r)
                sDev.y.push_back(std::abs(d1[r] - d2[r] + shift));
            mi.spec2D.series.push_back(std::move(sDev));
            magPage.items.push_back(std::move(mi));

            FigureItem ci;
            ci.kind = FigureItem::Kind::Plot2D;
            ci.label = nodeTitle(s, id) + QStringLiteral(" d1/d2");
            ci.spec2D.title = QStringLiteral("%1\nMO=[%2, %3, %4] G")
                                  .arg(nodeTitle(s, id))
                                  .arg(fit.bias.x(), 0, 'g', 4)
                                  .arg(fit.bias.y(), 0, 'g', 4)
                                  .arg(fit.bias.z(), 0, 'g', 4);
            ci.spec2D.xLabel = QStringLiteral("入选采样序号");
            ci.spec2D.yLabel = QStringLiteral("G");
            Series2D s1, s2;
            s1.name = QStringLiteral("d1 原始模长");
            s1.color = pal.seriesColor(0);
            s2.name = QStringLiteral("d2 偏置修正模长");
            s2.color = pal.seriesColor(1);
            s1.y.reserve(d1.size());
            s2.y.reserve(d2.size());
            for (Eigen::Index r = 0; r < d1.size(); ++r) {
                s1.y.push_back(d1[r]);
                s2.y.push_back(d2[r]);
            }
            ci.spec2D.series = {s1, s2};
            cmpPage.items.push_back(std::move(ci));
        }
        if (!magPage.items.isEmpty())
            out.pages.push_back(std::move(magPage));
        if (!cmpPage.items.isEmpty())
            out.pages.push_back(std::move(cmpPage));
        return out;
    }

    // 5. Motor speed plot: exact MATLAB 2x1 subplot
    if (s.task == "motor" && a.motorInput.rows() > 0) {
        FigurePageSpec page;
        page.tabTitle = QStringLiteral("电机转速");
        page.windowTitle = QStringLiteral("电机转速分析 · %1 档 / %2 圈")
                               .arg(s.options["speed"].toInt())
                               .arg(s.options["circles"].toInt(10));
        page.forcedRows = 2;
        page.forcedCols = 1;

        const Eigen::Index n = a.motorInput.rows();
        double mean = 0.0, sd = 0.0, startRow = 0.0, endRow = 0.0;
        if (!a.metrics.isEmpty()) {
            const auto& m = a.metrics.first();
            if (m.cols() >= 4) {
                startRow = m(2);
                endRow = m(3);
            }
            if (m.cols() >= 6) {
                mean = m(4);
                sd = m(5);
            }
        }
        FigureItem top;
        top.kind = FigureItem::Kind::Plot2D;
        top.label = QStringLiteral("角速度模长与均值±2σ");
        top.spec2D.title = QStringLiteral("角速度模长 |ω|（> 0.03 rad/s 区间统计）");
        top.spec2D.xLabel = QStringLiteral("采样序号");
        top.spec2D.yLabel = QStringLiteral("rad/s");
        Series2D sNorm;
        sNorm.name = QStringLiteral("|ω|");
        sNorm.color = pal.seriesColor(0);
        sNorm.y = normToVec(a.motorInput);
        top.spec2D.series.push_back(std::move(sNorm));
        if (mean > 0.0) {
            top.spec2D.hLines.push_back({mean, QStringLiteral("mean = %1").arg(mean, 0, 'g', 5),
                                         pal.seriesColor(1), Qt::SolidLine});
            top.spec2D.hLines.push_back({mean + 2 * sd, QStringLiteral("mean + 2σ"),
                                         pal.seriesColor(2), Qt::DashLine});
            top.spec2D.hLines.push_back({std::max(0.0, mean - 2 * sd), QStringLiteral("mean - 2σ"),
                                         pal.seriesColor(3), Qt::DashLine});
        }
        top.spec2D.hLines.push_back({gyroSpeedReference, QStringLiteral("0.03 rad/s"),
                                     QColor(0xDC, 0x26, 0x26), Qt::DotLine});
        if (startRow > 0 && endRow > startRow && endRow <= double(n)) {
            top.spec2D.vLines.push_back({startRow, QStringLiteral("启转 %1").arg(int(startRow)),
                                         QColor(0x1F, 0xA3, 0x4A), Qt::DashLine});
            top.spec2D.vLines.push_back({endRow, QStringLiteral("停转 %1").arg(int(endRow)),
                                         QColor(0xDC, 0x26, 0x26), Qt::DashLine});
        }

        FigureItem bot;
        bot.kind = FigureItem::Kind::Plot2D;
        bot.label = QStringLiteral("三轴角速度 GyrList");
        bot.spec2D.title = QStringLiteral("三轴角速度 GyrList");
        bot.spec2D.xLabel = QStringLiteral("采样序号");
        bot.spec2D.yLabel = QStringLiteral("rad/s");
        const QStringList xyz{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
        for (int c = 0; c < 3; ++c) {
            Series2D ser;
            ser.name = xyz.at(c);
            ser.color = pal.seriesColor(c);
            ser.y = colToVec(a.motorInput, c);
            bot.spec2D.series.push_back(std::move(ser));
        }

        page.items = {std::move(top), std::move(bot)};
        out.pages.push_back(std::move(page));
        return out;
    }

    // 6. Angle error bar/summary plot
    if (s.task == "angle" && !a.extra.isEmpty()) {
        FigurePageSpec page;
        page.tabTitle = QStringLiteral("姿态误差");
        page.windowTitle = QStringLiteral("QuaRawTime 姿态误差（°）");
        FigureItem item;
        item.kind = FigureItem::Kind::Plot2D;
        item.label = QStringLiteral("Euler 误差");
        item.spec2D.title = QStringLiteral("各节点首尾姿态误差 (Roll / Pitch / Yaw)");
        item.spec2D.xLabel = QStringLiteral("节点 ID");
        item.spec2D.yLabel = QStringLiteral("°");
        const QStringList rpy{QStringLiteral("Roll"), QStringLiteral("Pitch"), QStringLiteral("Yaw")};
        for (int c = 0; c < 3; ++c) {
            Series2D ser;
            ser.name = rpy.at(c);
            ser.color = pal.seriesColor(c);
            ser.markers = true;
            for (auto it = a.extra.cbegin(); it != a.extra.cend(); ++it) {
                ser.x.push_back(double(it.key()));
                ser.y.push_back(it.value()(c));
            }
            item.spec2D.series.push_back(std::move(ser));
        }
        page.items.push_back(std::move(item));
        out.pages.push_back(std::move(page));
        return out;
    }

    // 7. Combined multi-segment gyro: split segments read-only and plot each matching MATLAB.
    if (s.task == "gyroCombined" && !a.results.empty()) {
        try {
            const auto segs = splitGyro(s);
            const auto usedArr = s.options["speeds"].toArray();
            const bool timeOn = s.options["time"].toBool();
            const QStringList segNames{QStringLiteral("8k"), QStringLiteral("24k"),
                                       QStringLiteral("36k"), QStringLiteral("静止")};
            std::array<Selection, 4> selected;
            QMap<int, const Fit*> fitMap;
            for (const auto& n : a.results)
                fitMap.insert(n.id, &n.fit);

            for (int k = 0; k < 4; ++k) {
                if (!segs[k])
                    continue;
                selected[k] = selectSamples(*segs[k]);
                QMap<int, Matrix> rawMap, corrMap;
                QMap<int, double> targets;
                for (int id : ids) {
                    if (!fitMap.contains(id))
                        continue;
                    const auto& f = *fitMap.value(id);
                    const Matrix raw = samples(*segs[k], selected[k], id, 3, 3);
                    const Matrix corr = (raw * f.w).rowwise() + f.bias.transpose();
                    rawMap[id] = raw;
                    corrMap[id] = corr;
                    if (k < 3 && k < usedArr.size())
                        targets[id] = usedArr.at(k).toDouble();
                }
                addNormAnd3DPages(out.pages, s, ids, rawMap, corrMap, targets, segNames.at(k),
                                  QStringLiteral("rad/s"), k < 3, false, k == 3);
            }

            if (timeOn) {
                FigurePageSpec timePage;
                timePage.tabTitle = QStringLiteral("时间对比");
                timePage.windowTitle = QStringLiteral("【时间】Real time / Sensor time / Calibration time");
                for (int id : ids) {
                    if (!fitMap.contains(id))
                        continue;
                    const double rate = fitMap.value(id)->rate;
                    QVector<double> realT, sensorT, calibT;
                    for (int k = 0; k < 4; ++k) {
                        if (!segs[k])
                            continue;
                        const Matrix tm = samples(*segs[k], selected[k], id, 9, 2);
                        if (tm.rows() == 0)
                            continue;
                        const double h0 = tm(0, 0), s0 = tm(0, 1);
                        for (Eigen::Index r = 0; r < tm.rows(); ++r) {
                            const double rt = tm(r, 0) - h0;
                            const double st = tm(r, 1) - s0;
                            realT.push_back(std::abs(rt));
                            sensorT.push_back(std::abs(st));
                            calibT.push_back(std::abs(st * rate));
                        }
                    }
                    if (realT.isEmpty())
                        continue;
                    FigureItem item;
                    item.kind = FigureItem::Kind::Plot2D;
                    item.label = nodeTitle(s, id) + QStringLiteral(" 时间");
                    item.spec2D.title =
                        QStringLiteral("%1 (rate = %2)").arg(nodeTitle(s, id)).arg(rate, 0, 'f', 7);
                    item.spec2D.xLabel = QStringLiteral("入选采样序号");
                    item.spec2D.yLabel = QStringLiteral("s");
                    Series2D sr, ss, sc;
                    sr.name = QStringLiteral("Real time");
                    sr.color = pal.seriesColor(0);
                    sr.y = std::move(realT);
                    ss.name = QStringLiteral("Sensor time");
                    ss.color = pal.seriesColor(1);
                    ss.y = std::move(sensorT);
                    sc.name = QStringLiteral("Calibration time");
                    sc.color = pal.seriesColor(2);
                    sc.penStyle = Qt::DashLine;
                    sc.y = std::move(calibT);
                    item.spec2D.series = {std::move(sr), std::move(ss), std::move(sc)};
                    timePage.items.push_back(std::move(item));
                }
                if (!timePage.items.isEmpty())
                    out.pages.push_back(std::move(timePage));
            }
            out.pages.push_back(
                makeOrthogonalityPage(a, QStringLiteral("角速度计校准比例正交有效性分析")));
            return out;
        } catch (...) {
            // Fall through to generic Fit rendering if split is unavailable.
        }
    }

    // 8. Single-task calibration & repair results (ACC, MAG, GYR*, static, repair*)
    if (!a.results.empty()) {
        QMap<int, Matrix> rawMap, corrMap;
        QMap<int, double> targets;
        const bool isAcc = s.task.contains("acc", Qt::CaseInsensitive);
        const bool isMag = s.task.contains("mag", Qt::CaseInsensitive);
        const bool isRepair = s.task.startsWith("repair");
        const bool isStatic = s.task == "static";
        const bool isGyrDyn = s.task.startsWith("gyr");
        const QString unit = isAcc ? QStringLiteral("m/s²")
                             : isMag ? QStringLiteral("G")
                                     : QStringLiteral("rad/s");
        const QString prefix = s.task == "acc"         ? QStringLiteral("力速度")
                               : s.task == "mag"       ? QStringLiteral("磁感应")
                               : s.task == "repairAcc" ? QStringLiteral("力速度修复")
                               : s.task == "repairMag" ? QStringLiteral("磁感应修复")
                               : s.task == "repairGyr" ? QStringLiteral("角速度修复")
                               : isStatic              ? QStringLiteral("静止 GYR ")
                                                       : QStringLiteral("角速度 ");
        for (const auto& n : a.results) {
            rawMap[n.id] = n.fit.input;
            corrMap[n.id] = n.fit.corrected;
            if (n.fit.targets.size() > 0 && !isStatic && s.task != "repairGyr")
                targets[n.id] = n.fit.targets[0];
        }
        addNormAnd3DPages(out.pages, s, ids, rawMap, corrMap, targets, prefix, unit,
                          !isStatic && s.task != "repairGyr", s.task == "repairGyr", isStatic,
                          isMag && !isRepair ? QStringLiteral("出厂 MAG 默认禁写（见双路径对照）")
                                             : QString());
        if (!isRepair)
            out.pages.push_back(makeOrthogonalityPage(
                a, prefix + QStringLiteral("校准比例正交有效性分析")));
        if (isGyrDyn)
            addDirectionSpeedPage(out.pages, a.selection);
    }

    if (a.magComparison)
        addMagStridePage(out.pages, s, ids, *a.magComparison);
    return out;
}

} // namespace vd::ui
