#include "RecordModes.h"
#include "algo/Motion.h"
#include "core/Feedback.h"
#include "core/Report.h"
#include "protocol/Device.h"
#include "core/DeviceLayout.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSerialPortInfo>
#include <QTextStream>

using namespace vd;
// 独立、人工启动的现场只读工具。不作为自动化测试执行，也不接受校准写入。
namespace {
QString redactIdentity(const QString& text) {
    auto parts = text.split(" / ");
    if (parts.size() >= 4)
        parts[2] = "<redacted>";
    return parts.join(" / ");
}
QList<int> parseNodeList(const QString& arg) {
    QList<int> ids;
    for (auto piece : arg.split(',', Qt::SkipEmptyParts)) {
        bool ok = false;
        int id = piece.trimmed().toInt(&ok);
        require(ok && id >= 0 && id < nodeCount(SuitType::VDSuitFull) && !ids.contains(id),
                "节点列表无效");
        ids << id;
    }
    require(!ids.isEmpty(), "节点列表为空");
    std::sort(ids.begin(), ids.end());
    return ids;
}
int parseInt(const QString& s, const char* label) {
    bool ok = false;
    int v = s.toInt(&ok);
    require(ok, QString("参数无效: %1").arg(label));
    return v;
}
void appendProgress(QFile& progress, const QString& text, QTextStream& out) {
    const auto bytes = text.toUtf8();
    if (progress.isOpen() && (progress.write(bytes) != bytes.size() || !progress.flush())) {
        progress.close();
        out << "Progress unavailable, capture continues." << Qt::endl;
    }
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    auto args = app.arguments();
    try {
        require(argc >= 5 && args[1] == "--confirmed-full" && args[3] == "--new-directory",
                "vdrecord --confirmed-full COMx --new-directory DIR "
                "[--mag-pair|--mag-only|--six-faces|--acc|--static|"
                "--gyr-8000|--gyr-24000|--gyr-36000|"
                "--motor 8000|24000|36000 --node N --circles C --motor-id M|"
                "--detect-dynamic [--nodes 1,4]|--versions]");
        const QString flag = argc >= 6 ? args[5] : QString();
        const auto magModes = argc == 6 ? magRecordingModes(flag) : QStringList{};
        const bool mag = !magModes.isEmpty();
        const bool six = argc == 6 && flag == "--six-faces";
        const bool acc = argc == 6 && flag == "--acc";
        const bool stat = argc == 6 && flag == "--static";
        const bool gyr =
            argc == 6 && (flag == "--gyr-8000" || flag == "--gyr-24000" || flag == "--gyr-36000");
        const bool versionsOnly = argc == 6 && flag == "--versions";
        const bool detectDyn = (argc == 6 || argc == 8) && flag == "--detect-dynamic";
        const bool motorMode = flag == "--motor";
        const bool defaultShort = argc == 5;
        require(defaultShort || mag || six || acc || stat || gyr || versionsOnly || detectDyn ||
                    motorMode,
                "未知或参数数量不匹配的只读采集选项");

        int motorSpeed = 24000, motorNode = 1, motorCircles = 10, motorId = 0;
        QList<int> dynNodes = {1, 4};
        if (detectDyn && argc == 8) {
            require(args[6] == "--nodes", "请使用 --nodes 1,4 指定节点");
            dynNodes = parseNodeList(args[7]);
        }
        if (motorMode) {
            require(argc == 13 && args[7] == "--node" && args[9] == "--circles" &&
                        args[11] == "--motor-id",
                    "用法: --motor 8000|24000|36000 --node N --circles C --motor-id M");
            motorSpeed = parseInt(args[6], "motor speed");
            require(motorSpeed == 8000 || motorSpeed == 24000 || motorSpeed == 36000,
                    "电机档位仅支持 8000 | 24000 | 36000");
            motorNode = parseInt(args[8], "node");
            require(motorNode >= 0 && motorNode < nodeCount(SuitType::VDSuitFull),
                    "电机测试节点需在 0–26 之间");
            motorCircles = parseInt(args[10], "circles");
            require(motorCircles > 0, "圈数须为正整数");
            motorId = parseInt(args[12], "motor-id");
            require(motorId >= 0, "电机编号须非负");
        }
        QString gyrTask;
        if (gyr) {
            gyrTask = flag == "--gyr-8000"    ? "gyr8000"
                      : flag == "--gyr-24000" ? "gyr24000"
                                              : "gyr36000";
        }
        const bool guided = mag || six || acc || stat || gyr || detectDyn || motorMode;

        QSerialPortInfo info(args[2]);
        require(!info.isNull() && info.vendorIdentifier() == 0x04e2 &&
                    info.productIdentifier() == 0x1410,
                "请重新确认设备与 XR21V1410 串口");
        QDir dir(args[4]);
        require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的记录目录");
        Device device;
        auto result = device.open(info.portName(), SuitType::VDSuitFull, dir.filePath("wire.tsv"));
        out << result.description << Qt::endl;

        QList<int> nodes;
        if (mag)
            nodes = {1, 4};
        else if (detectDyn)
            nodes = dynNodes;
        else if (motorMode)
            nodes = {motorNode};
        else
            for (int i = 0; i < deviceLayout(result.model).roots; ++i)
                nodes << i;

        if (versionsOnly) {
            const QString rawVersions = device.versions(nodes);
            const auto lines = rawVersions.split('\n');
            QStringList sanitized;
            for (int i = 0; i < lines.size(); ++i) {
                if (i == 0)
                    sanitized << redactIdentity(lines[i]);
                else
                    sanitized << lines[i];
            }
            const QString text = sanitized.join('\n');
            saveFile(dir.filePath("versions.txt"), text.toUtf8());
            out << text << Qt::endl;
            device.close();
            return 0;
        }

        auto backup = device.backup(nodes);
        backup.save(dir.filePath("original.vdbackup"));
        out << "Backup verified, nodes=" << backup.values.size() << Qt::endl;

        const auto modes = mag         ? magModes
                           : six       ? QStringList{"before", "after"}
                           : detectDyn ? QStringList{"after"}
                           : (acc || stat || gyr || motorMode)
                               ? QStringList{"qua"}
                               : QStringList{"before", "after", "qua"};

        QFile progress(dir.filePath("progress.tsv"));
        if (guided)
            require(progress.open(QIODevice::NewOnly | QIODevice::WriteOnly), "无法创建进度文件");

        for (const QString& mode : modes) {
            require(!dir.exists("stop"), "已取消本次操作");
            Session s;
            s.nodes = motorMode ? QList<int>{motorNode} : expand(result.model, nodes);
            s.mode = mode;
            s.width = mode == "qua" ? 15 : 10;
            if (mag)
                s.task = mode == "qua" ? "mag" : "repairMag";
            else if (six)
                s.task = mode == "before" ? "basic" : "repairAcc";
            else if (acc)
                s.task = "acc";
            else if (stat) {
                s.task = "static";
                s.options["time"] = true;
            } else if (gyr)
                s.task = gyrTask;
            else if (detectDyn)
                s.task = "detectDynamic";
            else if (motorMode) {
                s.task = "motor";
                s.options["speed"] = motorSpeed;
                s.options["circles"] = motorCircles;
                s.options["motorId"] = motorId;
            }
            if (s.task == "basic")
                s.options["parameterGrades"] = parameterGrades(backup);

            std::atomic_int stop = 0;
            auto path = dir.filePath(mode + ".vdr");
            auto recorded = device.collect(s, path, stop, [&](const Progress& p) {
                if (guided) {
                    QString text;
                    if (mag) {
                        text = (magModes.size() == 1 ? QString("出厂 MAG")
                                : mode == "qua"      ? QString("1/2   出厂 MAG")
                                                     : QString("2/2   修复 MAG")) +
                               "\t" + p.message + "\t" + QString::number(p.rows) + "\n";
                    } else if (six) {
                        const auto hint = mode == "before" ? QString("设备检测中...")
                                          : p.rows < 780   ? QString("请保持静止")
                                                           : p.message;
                        text =
                            QString("%1\t%2\t%3\t%4\n").arg(s.task, hint).arg(p.rows).arg(p.faces);
                        if (p.rows > 18000)
                            stop = 2;
                    } else if (acc) {
                        text = QString("acc\t%1\t%2\t%3\t%4\t%5\n")
                                   .arg(p.message)
                                   .arg(p.rows)
                                   .arg(p.faces)
                                   .arg(p.selected)
                                   .arg(p.initialized);
                        if (p.rows >= 36000 || dir.exists("finish"))
                            stop = 1;
                    } else if (stat) {
                        text = QString("static\t%1\t%2\t%3\t%4\t%5\n")
                                   .arg(p.message)
                                   .arg(p.rows)
                                   .arg(p.faces)
                                   .arg(p.selected)
                                   .arg(p.initialized);
                        if (p.rows >= 18000 || dir.exists("finish"))
                            stop = 1;
                    } else if (gyr) {
                        text = QString("%1\t%2\t%3\t%4\t%5\t%6\n")
                                   .arg(gyrTask, p.message)
                                   .arg(p.rows)
                                   .arg(p.faces)
                                   .arg(p.selected)
                                   .arg(p.initialized);
                        if (p.rows >= 36000 || dir.exists("finish"))
                            stop = 1;
                    } else if (detectDyn) {
                        text = QString("detectDynamic\t%1\t%2\t%3\n")
                                   .arg(p.message)
                                   .arg(p.rows)
                                   .arg(p.selected);
                        if (p.rows >= 6000 || dir.exists("finish"))
                            stop = 1;
                    } else if (motorMode) {
                        text = QString("motor%1\t%2\t%3\t%4\n")
                                   .arg(motorSpeed)
                                   .arg(p.message)
                                   .arg(p.rows)
                                   .arg(p.selected);
                        if (p.rows >= 60000 || dir.exists("finish"))
                            stop = 1;
                    }
                    // Windows 窗口读文件时无法原子替换。追加进度，显示失败不影响原始录制。
                    appendProgress(progress, text, out);
                    if (dir.exists("stop"))
                        stop = 2;
                } else if (p.rows >= 240) {
                    stop = 1;
                    out << mode << " rows=" << p.rows << " errors=" << p.errors
                        << " gaps=" << p.gaps << " backlog=" << p.backlog << " max_ms=" << p.ms
                        << Qt::endl;
                }
            });
            require(stop != 2, "已取消本次操作");
            const qsizetype minRows = s.task == "basic" ? 120 : motorMode ? 60 : 240;
            require(recorded.size() >= minRows, "采样帧数不足");
            if (guided) {
                out << mode << " rows=" << recorded.size() << " captureOk=" << recorded.captureOk()
                    << Qt::endl;
                require(recorded.captureOk(), "采集存在错误或缺帧，请检查记录");
                if (gyr || acc || stat) {
                    const auto selected = selectSamples(recorded);
                    out << "faces=" << selected.faces << " selected=" << selected.accepted
                        << " done=" << selected.done << " missing=" << selected.missing << Qt::endl;
                    const auto clocks = checkClocks(recorded, selected);
                    if (!clocks.raw.isEmpty() || !clocks.selected.isEmpty()) {
                        const auto detail = (clocks.raw + clocks.selected).join('\n');
                        saveFile(dir.filePath("clock-issues.txt"), detail.toUtf8());
                        out << "CLOCK_ISSUES: see clock-issues.txt" << Qt::endl;
                    }
                    if (gyr && selected.accepted) {
                        Analysis check;
                        for (int id : recorded.nodes)
                            check.checkDynamicSpeed(id, samples(recorded, selected, id, 3));
                        if (!check.lowSpeedRows.empty()) {
                            out << "LOW_SPEED_ROWS_DETECTED=" << check.lowSpeedRows.first()
                                << " (diagnosis only)" << Qt::endl;
                            saveFile(dir.filePath("low-speed"), "diagnosis only\n");
                        }
                    }
                    if (!replayComplete(recorded, selected))
                        saveFile(dir.filePath("incomplete-selection"), "diagnosis only\n");
                    else if (!stat)
                        saveFile(dir.filePath("all-faces"), "24\n");
                }
                if (motorMode) {
                    try {
                        const auto analysis = analyze(recorded);
                        const QString text = summary(recorded, analysis);
                        saveFile(dir.filePath("motor-summary.txt"), text.toUtf8());
                        out << text << Qt::endl;
                        if (analysis.motorSpeedEligible)
                            saveFile(dir.filePath("speed-eligible"), "10 turns\n");
                    } catch (const std::exception& e) {
                        const QString msg = QString::fromUtf8(e.what());
                        saveFile(dir.filePath("motor-summary.txt"),
                                 ("REJECTED: " + msg + "\n").toUtf8());
                        out << "MOTOR_DIAGNOSIS_REJECTED=" << msg << Qt::endl;
                    }
                }
                if (detectDyn) {
                    try {
                        const auto analysis = analyze(recorded);
                        const QString text = summary(recorded, analysis);
                        saveFile(dir.filePath("detect-dynamic-summary.txt"), text.toUtf8());
                        if (!analysis.complete(recorded))
                            saveFile(dir.filePath("incomplete-selection"), "diagnosis only\n");
                        out << text << Qt::endl;
                    } catch (const std::exception& e) {
                        out << "DETECT_DYNAMIC_WARN=" << QString::fromUtf8(e.what()) << Qt::endl;
                    }
                }
            }
        }
        device.close();
    } catch (std::exception& e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return 1;
    }
}
