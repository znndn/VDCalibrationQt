#include "core/Feedback.h"
#include "algo/Diagnostics.h"
#include "algo/Motion.h"
#include <QJsonArray>

namespace vd {
QString sensorName(SuitType model, int id) {
    const auto mainNodes = mockBodyNodeList(model);
    if (id >= 0 && id < mainNodes.size())
        return mainNodes.at(id).section(' ', 1);
    static const QStringList fingers{"大拇指", "食指",   "中指",  "无名指",
                                     "小拇指", "拇指中", "食指中"};
    for (bool left : {false, true}) {
        auto index = hand(model, left).indexOf(id);
        if (index > 0)
            return QString("【%1%2】").arg(left ? "左" : "右", fingers.at(index - 1));
    }
    return QString("ID %1").arg(id);
}

QJsonObject parameterGrades(const Backup& backup) {
    QJsonObject result;
    for (auto it = backup.values.cbegin(); it != backup.values.cend(); ++it) {
        const bool glove = hand(backup.model, false).contains(it.key()) ||
                           hand(backup.model, true).contains(it.key());
        QJsonArray grades;
        for (int j = 0; j < 3; ++j)
            grades.append(parameterGrade(it->raw[j], j, glove));
        result[QString::number(it.key())] = grades;
    }
    return result;
}

static QString numberText(double x) { return QString::number(x, 'g', 5); }

static QStringList basicHeader(const Session& s, const Analysis& a) {
    QStringList lines;
    const auto when = s.options["started"].toString();
    if (!when.isEmpty())
        lines << "<-------------检测时间: " + when + "------------->";
    lines << "Hub频率: " + numberText(s.hz) + "Hz";
    auto voltages = s.options["voltage"].toObject();
    auto volts = [&](QString addr) {
        const auto v = voltages.value(addr);
        return v.isDouble() ? numberText(v.toDouble()) + "V" : QString("未读取");
    };
    if (!voltages.isEmpty()) {
        if (s.model == SuitType::mHandPro || s.model == SuitType::DreamsCapX1) {
            QString power = "电池电压 ";
            if (s.model == SuitType::DreamsCapX1)
                power += "身体: " + volts("255") + " ,  ";
            lines << power + "右手: " + volts("5") + " ,  左手: " + volts("8");
        } else
            lines << "电池电压: " + volts("255");
    }
    QStringList online, offline, unknown;
    std::array<QStringList, 3> retry;
    const auto grades = s.options["parameterGrades"].toObject();
    for (int id : s.nodes) {
        const auto label = sensorName(s.model, id);
        const auto value = a.extra.constFind(id);
        if (value == a.extra.cend() || (*value)(0) == 3) {
            offline << label;
            continue;
        }
        online << label;
        auto g = grades[QString::number(id)].toArray();
        if (g.size() != 3 || !std::all_of(g.cbegin(), g.cend(), [](QJsonValue v) {
                return v.toInt(-1) >= 0 && v.toInt(-1) <= 2;
            })) {
            unknown << label;
            continue;
        }
        for (int j = 0; j < 3; ++j)
            if (g.at(j).toInt() != 0)
                retry[j] << label;
    }
    lines << "节点个数: " + QString::number(online.size()) << "存在节点: " + online.join(", ")
          << "空缺节点: " + offline.join(", ");
    if (online.isEmpty())
        return lines << "检测无传感器信息,请检查连接是否异常";
    if (!offline.isEmpty())
        lines << QString("*** 检测到缺少%1个传感器,请检查线路连接以及传感器状态是否异常 ***")
                     .arg(offline.size());
    if (!unknown.isEmpty()) {
        lines << (unknown.size() == online.size()
                      ? "未读取校准参数，无法判断参数状态"
                      : "未读取校准参数的传感器: " + unknown.join(", "));
        if (s.options.contains("parameterError"))
            lines << s.options["parameterError"].toString();
    }
    if (retry[0].empty() && retry[1].empty() && retry[2].empty()) {
        if (unknown.isEmpty())
            lines << "*** 传感器校准参数无异常 ***";
    } else {
        lines << "*** 传感器校准参数存在异常,得到如下结论: ***";
        for (int j = 0; j < 3; ++j)
            if (!retry[j].empty())
                lines << "*** *** " + QStringList{"力速度", "角速度", "磁感应"}[j] +
                             "需要重新校准的传感器: " + retry[j].join(", ") + " ***";
    }
    return lines;
}

QString detectionText(const Session& s, const Analysis& a) {
    const bool basic = s.task == "basic", dynamic = s.task == "detectDynamic";
    if (!basic && !dynamic && s.task != "detectStatic")
        return {};
    if (!replayComplete(s, a.selection) || a.extra.isEmpty())
        return "检测未完成，无法评级";
    QStringList lines = basic ? basicHeader(s, a) : QStringList{};
    QStringList details, bad;
    for (int j = 0; j < 3; ++j) {
        QStringList low, abnormal;
        for (int id : s.nodes) {
            auto it = a.extra.constFind(id);
            if (it == a.extra.cend())
                continue;
            const auto name = sensorName(s.model, id);
            if ((*it)(j) == 1)
                low << name;
            if ((*it)(j) == 2) {
                abnormal << name;
                if (!bad.contains(name))
                    bad << name;
            }
        }
        const auto label = "*** *** " + QStringList{"力速度", "角速度", "磁感应"}[j];
        if (!low.empty())
            details << label + "性能下降的传感器: " + low.join(", ") + " ***";
        if (!abnormal.empty())
            details << label + (basic ? "数据异常的传感器: " : "性能异常需要二次校准的传感器: ") +
                           abnormal.join(", ") + " ***";
    }
    if (details.isEmpty()) {
        if (!a.complete(s) || a.extra.size() != s.nodes.size())
            lines << "有节点无法评级，请检查采集记录";
        else if (basic)
            lines << "*** 传感器原始数据无异常 ***";
        else
            lines << (dynamic ? "*** 传感器磁感应性能优异 ***"
                              : "*** 传感器力速度,角速度性能优异 ***");
    } else {
        lines << (basic     ? "*** 传感器原始数据存在异常,得到如下结论: ***"
                  : dynamic ? "*** 传感器磁感应性能下降,得到如下结论: ***"
                            : "*** 传感器力速度,角速度性能下降,得到如下结论: ***");
        lines << details;
        if (basic)
            lines << "*** *** 传感器 " + bad.join(", ") +
                         " 存在硬件问题,建议返厂维修，如果设备未保持静止，请静置设备重新检测 ***";
    }
    for (auto it = a.rejected.cbegin(); it != a.rejected.cend(); ++it)
        lines << sensorName(s.model, it.key()) + " " + it.value();
    return lines.join('\n');
}
QString calibrationText(const Session& s, const Analysis& a) {
    QStringList lines;
    if (s.task == "angle" && !a.extra.empty()) {
        lines << "误差为  ";
        for (auto it = a.extra.cbegin(); it != a.extra.cend(); ++it) {
            const auto& v = it.value();
            lines << QString("%1    %2    %3    %4")
                         .arg(it.key())
                         .arg(numberText(v(0)), numberText(v(1)), numberText(v(2)));
        }
        return lines.join('\n');
    }
    const int slot = gyroSlot(s.task);
    if (slot < 0 && s.task != "gyroCombined" && s.task != "repairGyr")
        return {};
    std::array<bool, 5> flags{};
    if (slot >= 0)
        flags[slot] = true;
    else if (s.task == "repairGyr")
        flags[3] = true;
    else
        for (auto part : s.options["parts"].toArray()) {
            int i = part.toObject()["slot"].toInt(-1);
            if (i >= 0 && i < 4)
                flags[i] = true;
        }
    flags[4] = s.options["time"].toBool(slot == 3);
    const QStringList speedsText{"8000", "24000", "36000"};
    if (slot >= 0 && slot < 3 && a.selection.done)
        lines << "结束GYR " + speedsText[slot] + " 动态校准";
    QStringList values;
    for (bool flag : flags)
        values << (flag ? "1" : "0");
    const int count = int(flags[0]) + int(flags[1]) + int(flags[2]);
    int ordinal = 0;
    for (const auto& node : a.results) {
        const auto& f = node.fit;
        if (s.task != "repairGyr")
            lines << QString::number(++ordinal) << "选择的校准为  " << values.join("  ");
        lines << QString("*****%1号传感器*****").arg(node.id);
        lines << (flags[4] ? "* 进行修正时间，修正值为" + QString::number(f.rate, 'f', 7)
                           : "* 未检测到时间数据，不进行时间修正");
        if (!count)
            lines << "* 未检测到24面数据，不进行9参校准";
        else {
            lines << (count == 1 ? "* 检测到只有单份24面数据，进行单速度校准"
                                 : "* 检测到存在多份24面数据，进行多速度校准");
            for (int j = 0; j < 3; ++j)
                if (flags[j])
                    lines << "  * 检测到" + speedsText[j] + "转速数据，进行" +
                                 (count == 1 ? "单" : "多") + "速度校准";
            const double before = f.originalDeviation, after = f.fittedDeviation;
            lines << "  * 原始偏差：" + numberText(before) + "  校准偏差：" + numberText(after) +
                         "  优化" +
                         (before == 0 ? QString("未定义")
                                      : numberText((before - after) * 100 / before) + "%");
        }
        if (flags[3]) {
            QStringList xyz;
            for (int j = 0; j < 3; ++j)
                xyz << QString::number(f.staticAdjustment[j], 'f', 7);
            lines << "* 检测到静止数据，进行静止零偏修正，零偏修正值为：" + xyz.join(" ") +
                         " 零偏修正 " +
                         QString::number(f.staticAdjustment.norm() * 100 / (f.bias.norm() + 1e-16),
                                         'f', 2) +
                         "%";
        } else
            lines << "* 未检测到静止数据，不进行静止零偏修正";
    }
    return lines.join('\n');
}
QString motorText(const Session& s, const Analysis& a) {
    if (s.task != "motor" || a.extra.empty())
        return {};
    const auto& v = a.extra.first();
    const auto turns = s.options["circles"].toInt(10);
    return QString("完成电机ID= %1 的转速求解，求得参数%2 的电机真实转速为 %3 ，估计误差为 %4° "
                   "，准确性为 %5%")
        .arg(s.options["motorId"].toInt(), 2, 10, QChar('0'))
        .arg(s.options["speed"].toInt())
        .arg(numberText(v(0)), numberText(v(2)), numberText((1 - v(2) / (360. * turns)) * 100));
}
} // namespace vd
