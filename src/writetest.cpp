#include "protocol/Device.h"
#include "protocol/Probe.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSerialPortInfo>
#include <QTextStream>
using namespace vd;

// 独立、显式确认的受控写入闭环验证工具。
// 绝不隐式写入：preview 零写入并输出确认令牌；apply 与 restore 各自需要独立确认令牌与 YES。
namespace {
QString sha256File(const QString& path) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), "无法读取文件计算校验值: " + path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!f.atEnd())
        hash.addData(f.read(65536));
    return QString::fromLatin1(hash.result().toHex());
}
QString maskIdentity(const QString& id) {
    auto parts = id.split(" / ");
    if (parts.size() >= 4)
        parts[2] = "<redacted>";
    return parts.join(" / ");
}
QString argValue(const QStringList& args, const QString& key) {
    auto i = args.indexOf(key);
    require(i > 0 && i + 1 < args.size(), "缺少参数 " + key);
    return args[i + 1];
}
QString optionalArg(const QStringList& args, const QString& key) {
    auto i = args.indexOf(key);
    if (i < 0)
        return {};
    require(i + 1 < args.size(), "缺少参数值 " + key);
    return args[i + 1];
}
QString previewSummary(const Plan& plan, const QString& maskedDevice, const QString& backupHash) {
    QString text;
    QTextStream out(&text);
    out.setRealNumberPrecision(12);
    out << "设备 " << maskedDevice << "\n";
    out << "备份 SHA-256 " << backupHash << "\n";
    out << "步骤数 " << plan.steps.size() << "\n";
    for (const auto& step : plan.steps) {
        out << "组根节点 " << step.group.root << "    组内节点数 " << step.group.ids.size()
            << "    参数项 " << step.field << "\n";
        for (int id : step.group.ids) {
            const auto& p = step.before.constFind(id).value();
            const auto& q = step.after.constFind(id).value();
            bool touched = false;
            for (int j = 0; j < 3; ++j)
                for (int k = 0; k < 9; ++k)
                    if (p.raw[j][k] != q.raw[j][k]) {
                        touched = true;
                        const double lsb = (q.raw[j][k] - p.raw[j][k]) * 1e4;
                        out << "  ID " << id << "  " << QStringList{"ACC", "GYR", "MAG"}[j] << "["
                            << k + 1 << "]  " << p.raw[j][k] << " → " << q.raw[j][k] << " ("
                            << (lsb >= 0 ? "+" : "") << qRound64(lsb) << " LSB)\n";
                    }
            if (p.time != q.time) {
                touched = true;
                const double lsb = (q.time - p.time) * 1e9;
                out << "  ID " << id << "  TIME  " << p.time << " → " << q.time << " ("
                    << (lsb >= 0 ? "+" : "") << qRound64(lsb) << " LSB)\n";
            }
            if (!touched)
                out << "  ID " << id << "  保持不变\n";
        }
    }
    return text;
}
void checkPort(const QString& portName) {
    QSerialPortInfo info(portName);
    require(!info.isNull() && info.vendorIdentifier() == 0x04e2 &&
                info.productIdentifier() == 0x1410,
            "请确认目标串口为 XR21V1410 (VID 04E2 / PID 1410)");
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    auto args = app.arguments();
    try {
        require(args.size() >= 2, "vdwritetest preview|apply|verify|restore --confirmed-full COMx "
                                  "--backup FILE.vdbackup ...");
        const QString cmd = args[1];
        const QString portName = argValue(args, "--confirmed-full");
        const QString backupPath = argValue(args, "--backup");
        checkPort(portName);
        const QString backupHash = sha256File(backupPath);
        const Backup baseline = Backup::load(backupPath);
        require(baseline.model == SuitType::VDSuitFull, "仅支持 VDSuitFull 写入闭环验证");

        if (cmd == "preview") {
            bool okNode = false;
            const int nodeId = argValue(args, "--node").toInt(&okNode);
            require(okNode, "目标节点 ID 非整数");
            const QString mode = argValue(args, "--mode");
            const QString outDir = argValue(args, "--out-dir");
            require(nodeId >= 0 && nodeId <= 16, "目标根节点 ID 需在 0–16 之间");
            QDir dir(outDir);
            require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的输出目录");
            const auto path = dir.filePath("preview.json");
            const auto probe = previewProbe(baseline, backupHash, path, nodeId, mode);
            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, dir.filePath("wire.tsv"));
            require(info.role == PrivilegeLevel::Factory, "需要出厂权限才能执行参数写入验证");
            require(info.identity == baseline.device, "当前设备与备份文件不匹配，拒绝生成写入计划");
            const auto live = dev.backup({nodeId}).values;
            dev.close();
            require(live == probe.plan.steps.first().before,
                    "当前参数组与原备份不一致，请核对设备");
            const auto text = previewSummary(probe.plan, maskIdentity(info.identity), backupHash);
            saveFile(path, QJsonDocument(probe.document).toJson());
            saveFile(dir.filePath("preview.txt"), text.toUtf8());
            out << text << "PREVIEW_FILE=" << path << "\n"
                << "未写入设备（预览模式，0 字节写入指令）。\n";
            return 0;
        }

        if (cmd == "verify") {
            bool okNode = false;
            const int nodeId = argValue(args, "--node").toInt(&okNode);
            require(okNode, "节点 ID 非整数");
            const QString outFile = argValue(args, "--out-file");
            const QString expectedPath = optionalArg(args, "--expected");
            require(nodeId >= 0 && nodeId <= 16, "节点 ID 需在 0–16 之间");
            require(!QFile::exists(outFile) && !QFile::exists(outFile + ".wire.tsv"),
                    "不得覆盖已有校验报告或通信记录");
            const bool hasExpected = !expectedPath.isEmpty();
            const bool finalCheck = args.contains("--baseline");
            const auto g = groups(baseline.model, {nodeId}).first();
            ValuesById expected;
            QString probeId;
            if (hasExpected) {
                const auto probe = readProbe(baseline, backupHash, expectedPath);
                require(probe.document["node_id"].toInt(-1) == nodeId, "校验节点与预览不一致");
                expected = probe.plan.steps.first().after;
                probeId = probe.document["probe_id"].toString();
            }
            for (int id : g.ids)
                require(baseline.values.contains(id), "原始备份缺少组内节点");
            QDir dir = QFileInfo(outFile).dir();
            require(dir.exists() || QDir().mkpath(dir.absolutePath()), "无法创建输出目录");

            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, outFile + ".wire.tsv");
            require(info.identity == baseline.device, "当前设备与备份不匹配");
            const auto live = dev.backup({nodeId}).values;
            dev.close();
            require(live.size() == g.ids.size(), "实际读回的参数组大小与目标不符");
            int baseDiffNodes = 0, untouchedDiff = 0;
            QJsonArray nodeChecks;
            for (int id : g.ids) {
                require(live.contains(id), "组内节点未完整读回");
                const bool eqBase = live[id] == baseline.values[id];
                if (!eqBase)
                    ++baseDiffNodes;
                if (id != nodeId && !eqBase)
                    ++untouchedDiff;
                int diffCount = 0;
                for (int j = 0; j < 3; ++j)
                    for (int k = 0; k < 9; ++k)
                        if (live[id].raw[j][k] != baseline.values[id].raw[j][k])
                            ++diffCount;
                if (live[id].time != baseline.values[id].time)
                    ++diffCount;
                if (live[id].reserved != baseline.values[id].reserved)
                    ++diffCount;
                nodeChecks.append(QJsonObject{
                    {"id", id}, {"matches_baseline", eqBase}, {"diff_fields", diffCount}});
            }
            const bool matchesExpected = hasExpected && live == expected;
            const bool ok = (finalCheck || !hasExpected) ? baseDiffNodes == 0 : matchesExpected;
            QJsonObject reportObj{
                {"timestamp", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"probe_id", probeId},
                {"check", (finalCheck || !hasExpected) ? "baseline" : "after"},
                {"ok", ok},
                {"device_masked", maskIdentity(info.identity)},
                {"backup_sha256", backupHash},
                {"group_root", g.root},
                {"group_size", g.ids.size()},
                {"node_id", nodeId},
                {"matches_baseline_all", baseDiffNodes == 0},
                {"untouched_nodes_intact", untouchedDiff == 0},
                {"has_expected", hasExpected},
                {"matches_expected_after",
                 hasExpected ? QJsonValue(matchesExpected) : QJsonValue()},
                {"nodes", nodeChecks},
            };
            saveFile(outFile, QJsonDocument(reportObj).toJson());
            out << "READBACK_BASELINE_MATCH=" << (baseDiffNodes == 0 ? "TRUE" : "FALSE") << "\n"
                << "UNTOUCHED_NODES_INTACT=" << (untouchedDiff == 0 ? "TRUE" : "FALSE") << "\n";
            if (hasExpected)
                out << "READBACK_AFTER_MATCH=" << (matchesExpected ? "TRUE" : "FALSE") << "\n";
            out << "REPORT=" << outFile << "\n";
            return ok ? 0 : 2;
        }
        if (cmd == "apply" || cmd == "restore") {
            const bool isRestore = cmd == "restore";
            const QString planPath = argValue(args, "--plan");
            const QString token = argValue(args, "--confirm-token");
            const QString opOk = argValue(args, "--operator-confirmed");
            const QString receiptDir = argValue(args, "--receipt-dir");
            require(opOk == "YES", "未收到操作员对本次操作的明确确认 (--operator-confirmed YES)");

            const auto probe = readProbe(baseline, backupHash, planPath);
            const auto& step = probe.plan.steps.first();
            const int nodeId = step.group.root;
            const auto& srcValues = isRestore ? step.after : step.before;
            const auto& dstValues = isRestore ? step.before : step.after;
            require(token == probe.document[isRestore ? "restore_token" : "apply_token"].toString(),
                    "确认与本次预览不符");
            QDir dir(receiptDir);
            require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的回执目录");
            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, dir.filePath("wire.tsv"));
            require(info.role == PrivilegeLevel::Factory, "需要出厂权限");
            require(info.identity == baseline.device, "当前设备与备份不匹配，拒绝写入");
            auto gs = groups(SuitType::VDSuitFull, {nodeId}, info.right, info.left);
            require(gs.size() == 1 && gs.first().ids == step.group.ids,
                    "实际设备与预览参数组不一致，已停止");
            require(dev.backup({nodeId}).values == srcValues, "设备参数已变化，已停止");
            Backup stageBaseline = baseline;
            QString applyBackupPath = backupPath;
            if (isRestore) {
                // Create a separate pre-restore snapshot so original.vdbackup is never overwritten.
                for (auto it = srcValues.cbegin(); it != srcValues.cend(); ++it)
                    stageBaseline.values[it.key()] = it.value();
                applyBackupPath = dir.filePath("pre-restore-state.vdbackup");
                stageBaseline.save(applyBackupPath);
            }
            const Plan plan = changes(stageBaseline, dstValues, gs, 1 << (step.field - 1));
            require(plan.steps.size() == 1 && plan.steps.first().field == step.field &&
                        plan.steps.first().before == srcValues &&
                        plan.steps.first().after == dstValues,
                    "重建计划与预览不一致，已中止");
            require(sha256File(backupPath) == backupHash, "原始备份已变更");
            claimProbe(probe, planPath, isRestore, token);
            const Receipt receipt = dev.apply(plan, applyBackupPath, info.identity);
            dev.close();
            const bool ok =
                receipt.error.isEmpty() && receipt.acknowledged == 1 && receipt.verified == 1;
            QJsonObject recObj{
                {"action", cmd},
                {"timestamp", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"device_masked", maskIdentity(info.identity)},
                {"backup_sha256", backupHash},
                {"probe_id", probe.document["probe_id"]},
                {"group_root", step.group.root},
                {"group_size", gs.front().ids.size()},
                {"node_id", nodeId},
                {"field", step.field},
                {"acknowledged", receipt.acknowledged},
                {"verified", receipt.verified},
                {"error", receipt.error},
                {"ok", ok},
            };
            saveFile(dir.filePath("receipt.json"), QJsonDocument(recObj).toJson());
            out << "ACTION=" << cmd << " ACK=" << receipt.acknowledged
                << " VERIFIED=" << receipt.verified << " OK=" << (ok ? "TRUE" : "FALSE") << "\n";
            if (!ok) {
                QTextStream(stderr)
                    << "写入/恢复失败，已立即停止并保留备份: " << receipt.error << Qt::endl;
                return 2;
            }
            return 0;
        }
        throw std::runtime_error("未知子命令，仅支持 preview | apply | verify | restore");
    } catch (std::exception& e) {
        QTextStream(stderr) << e.what() << Qt::endl;
        return 1;
    }
}
