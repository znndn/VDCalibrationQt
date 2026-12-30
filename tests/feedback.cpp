#include "core/Feedback.h"
#include <QJsonArray>
#include <iostream>

using namespace vd;
static void contains(const QString& text, const QString& needle) {
    require(text.contains(needle), "缺少反馈 " + needle + "\n" + text);
}
int main() {
    try {
        require(sensorName(SuitType::VDSuitFull, 1) == "【背部】" &&
                    sensorName(SuitType::VDSuitFull, 26) == "【左小拇指】" &&
                    sensorName(SuitType::mHandPro, 8) == "【右食指中】" &&
                    sensorName(SuitType::DreamsCapX1, 30) == "【左食指中】",
                "节点名称");
        auto b = example("basic");
        auto a = analyze(b);
        contains(detectionText(b, a), "未读取校准参数");
        b.options["started"] = "2026/12/30 10:00:00";
        b.options["voltage"] = QJsonObject{{"255", 4.03}};
        Backup backup;
        for (int id : b.nodes) {
            Params p;
            for (auto& raw : p.raw)
                raw[0] = .01;
            backup.values[id] = p;
        }
        b.options["parameterGrades"] = parameterGrades(backup);
        auto text = detectionText(b, a);
        contains(text, "检测时间: 2026/12/30 10:00:00");
        contains(text, "电池电压: 4.03V");
        contains(text, "存在节点: 【背部】, 【右前臂】");
        contains(text, "*** 传感器校准参数无异常 ***");
        contains(text, "磁感应数据异常的传感器: 【右前臂】");
        backup.values[1].raw[0][3] = 2;
        b.options["parameterGrades"] = parameterGrades(backup);
        contains(detectionText(b, a), "力速度需要重新校准的传感器: 【背部】");
        a.rejected[4] = "缺失";
        a.extra[4].setConstant(3);
        text = detectionText(b, a);
        contains(text, "空缺节点: 【右前臂】");
        require(!text.contains("原始数据无异常"), "漏报缺失节点");
        for (QString task : {"detectStatic", "detectDynamic"}) {
            auto s = example(task);
            auto result = analyze(s);
            contains(detectionText(s, result), task == "detectStatic" ? "力速度" : "磁感应");
            result.selection.done = false;
            contains(detectionText(s, result), "无法评级");
        }
        auto acc = example();
        Selector selector(acc);
        bool point = false, init = false, face = false;
        for (const auto& batch : acc.batches) {
            selector.add(batch);
            auto message = selector.result().message;
            point |= message.startsWith("已收集点【") && message.endsWith("%静止数据");
            init |= message.startsWith("已收集") && message.endsWith("%静止数据") &&
                    !message.contains("点");
            face |= message.contains("附近数据已收集完成,完成面数:");
        }
        require(point && init && face && selector.result().message == "24面数据收集完成!",
                "24面进度");
        auto m = example("mag");
        Selector mag(m);
        mag.add(m.batches.front());
        contains(mag.result().message, "开始倒计时: 5 s");
        for (QString task : {"static", "repairGyr", "gyr24000"}) {
            auto s = example(task);
            auto result = analyze(s);
            auto feedback = calibrationText(s, result);
            if (task == "gyr24000") {
                const auto& directions = result.selection.directions;
                require(directions.size() == 24 && result.selection.counts.back() == 50 &&
                            std::all_of(directions.begin(), directions.end(),
                                        [](const DirectionSpeed& d) {
                                            return !d.low && d.minimum > .4 && d.maximum < .6 &&
                                                   d.sum > 20;
                                        }),
                        "动态方向与采集速度");
            }
            contains(feedback, "*****1号传感器*****");
            if (task == "gyr24000")
                contains(feedback, "检测到24000转速数据，进行单速度校准");
            else {
                contains(feedback, "进行静止零偏修正");
                require(result.selection.message == "静止数据收集完成!", "静止反馈");
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what();
        return 1;
    }
}
