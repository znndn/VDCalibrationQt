#include "protocol/Device.h"
#include "protocol/Parameters.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSerialPortInfo>
#include <QTemporaryFile>
#include <QTextStream>
#include <cmath>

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
QString sha256Text(const QString& s) {
    return QString::fromLatin1(
        QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString maskIdentity(const QString& id) {
    auto parts = id.split(" / ");
    if (parts.size() >= 4)
        parts[2] = "<redacted>";
    return parts.join(" / ");
}
QJsonObject paramsToJson(const ValuesById& v) {
    QJsonObject o;
    for (auto it = v.cbegin(); it != v.cend(); ++it) {
        QJsonArray arr;
        for (const auto& nine : it->raw)
            for (double x : nine)
                arr.append(x);
        arr.append(qint64(it->reserved));
        arr.append(it->time);
        o[QString::number(it.key())] = arr;
    }
    return o;
}
ValuesById jsonToParams(const QJsonObject& o) {
    ValuesById out;
    for (const auto& k : o.keys()) {
        bool ok = false;
        int id = k.toInt(&ok);
        auto a = o[k].toArray();
        require(ok && id >= 0 && id < 27 && a.size() == 29, "计划 JSON 参数格式无效");
        Params p;
        int i = 0;
        for (auto& nine : p.raw)
            for (double& x : nine)
                x = a[i++].toDouble();
        p.reserved = quint16(a[27].toInt());
        p.time = a[28].toDouble();
        out.insert(id, p);
    }
    return out;
}
QString computeToken(const QString& prefix, const QString& backupHash, int root, int field,
                     const QJsonObject& before, const QJsonObject& after) {
    const QString payload =
        prefix + "|" + backupHash + "|" + QString::number(root) + "|" + QString::number(field) +
        "|" + QString::fromUtf8(QJsonDocument(before).toJson(QJsonDocument::Compact)) + "|" +
        QString::fromUtf8(QJsonDocument(after).toJson(QJsonDocument::Compact));
    return sha256Text(payload).left(16);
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
int fieldsForMode(const QString& mode) {
    if (mode == "acc-1lsb")
        return 1;
    if (mode == "gyr-1lsb")
        return 2;
    if (mode == "time-1lsb")
        return 8;
    throw std::runtime_error("未知写入验证模式，仅支持 acc-1lsb | gyr-1lsb | time-1lsb");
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
        require(args.size() >= 2,
                "vdwritetest preview|apply|verify|restore --confirmed-full COMx "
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
            const int fields = fieldsForMode(mode);
            QDir dir(outDir);
            require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的输出目录");

            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, dir.filePath("wire.tsv"));
            require(info.role == PrivilegeLevel::Factory, "需要出厂权限才能执行参数写入验证");
            require(info.identity == baseline.device,
                    "当前设备与备份文件不匹配，拒绝生成写入计划");
            auto gs = groups(SuitType::VDSuitFull, {nodeId}, info.right, info.left);
            require(gs.size() == 1, "只能对单个参数组执行最小闭环测试");
            const auto& g = gs.front();
            auto live = dev.backup({nodeId}).values;
            dev.close();

            for (int id : g.ids) {
                require(baseline.values.contains(id) && live.contains(id) &&
                            live[id] == baseline.values[id],
                        QString("节点 %1 设备当前值与备份不一致，请重新备份").arg(id));
            }
            ValuesById proposed = live;
            auto& p = proposed[nodeId];
            if (mode == "acc-1lsb") {
                const double delta = p.raw[0][0] < 3.0 ? 0.0001 : -0.0001;
                p.raw[0][0] = std::round((p.raw[0][0] + delta) * 1e4) / 1e4;
            } else if (mode == "gyr-1lsb") {
                const double delta = p.raw[1][0] < 3.0 ? 0.0001 : -0.0001;
                p.raw[1][0] = std::round((p.raw[1][0] + delta) * 1e4) / 1e4;
            } else {
                const double delta = p.time < 4.0 ? 1e-9 : -1e-9;
                p.time = std::round((p.time + delta) * 1e9) / 1e9;
            }
            const Plan plan = changes(baseline, proposed, gs, fields);
            require(plan.steps.size() == 1, "最小探针计划应恰好包含 1 条写入指令");
            const auto& step = plan.steps.front();
            const QJsonObject beforeObj = paramsToJson(step.before);
            const QJsonObject afterObj = paramsToJson(step.after);
            const QString applyToken =
                computeToken("APPLY", backupHash, g.root, step.field, beforeObj, afterObj);
            const QString restoreToken =
                computeToken("RESTORE", backupHash, g.root, step.field, afterObj, beforeObj);
            const QString masked = maskIdentity(info.identity);
            const QString text = previewSummary(plan, masked, backupHash);
            QJsonObject jsonOut{
                {"version", 1},
                {"mode", mode},
                {"device_masked", masked},
                {"backup_sha256", backupHash},
                {"group_root", g.root},
                {"group_size", g.ids.size()},
                {"node_id", nodeId},
                {"fields", fields},
                {"step_field", step.field},
                {"before", beforeObj},
                {"after", afterObj},
                {"apply_token", applyToken},
                {"restore_token", restoreToken},
                {"created_at", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"preview_text", text},
            };
            saveFile(dir.filePath("preview.json"), QJsonDocument(jsonOut).toJson());
            saveFile(dir.filePath("preview.txt"), text.toUtf8());
            out << text << "APPLY_TOKEN=" << applyToken << "\n"
                << "RESTORE_TOKEN=" << restoreToken << "\n"
                << "PREVIEW_FILE=" << dir.filePath("preview.json") << "\n"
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
            require(!QFile::exists(outFile), "不得覆盖已有校验报告");
            QDir dir = QFileInfo(outFile).dir();
            require(dir.exists() || QDir().mkpath(dir.absolutePath()), "无法创建输出目录");

            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, outFile + ".wire.tsv");
            require(info.identity == baseline.device, "当前设备与备份不匹配");
            auto gs = groups(SuitType::VDSuitFull, {nodeId}, info.right, info.left);
            require(gs.size() == 1, "只支持单组读回校验");
            const auto& g = gs.front();
            auto live = dev.backup({nodeId}).values;
            dev.close();

            int baseDiffNodes = 0, untouchedDiff = 0;
            QJsonArray nodeChecks;
            for (int id : g.ids) {
                const bool eqBase = baseline.values.contains(id) && live[id] == baseline.values[id];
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
                nodeChecks.append(
                    QJsonObject{{"id", id}, {"matches_baseline", eqBase}, {"diff_fields", diffCount}});
            }
            bool matchesExpected = false;
            bool hasExpected = !expectedPath.isEmpty();
            if (hasExpected) {
                QFile pf(expectedPath);
                require(pf.open(QIODevice::ReadOnly), "无法读取预览文件");
                const auto po = json(pf.readAll());
                const auto after = jsonToParams(po["after"].toObject());
                matchesExpected = true;
                for (int id : g.ids)
                    if (!after.contains(id) || live[id] != after[id])
                        matchesExpected = false;
            }
            QJsonObject reportObj{
                {"timestamp", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"device_masked", maskIdentity(info.identity)},
                {"backup_sha256", backupHash},
                {"group_root", g.root},
                {"group_size", g.ids.size()},
                {"node_id", nodeId},
                {"matches_baseline_all", baseDiffNodes == 0},
                {"untouched_nodes_intact", untouchedDiff == 0},
                {"has_expected", hasExpected},
                {"matches_expected_after", hasExpected ? QJsonValue(matchesExpected) : QJsonValue()},
                {"nodes", nodeChecks},
            };
            saveFile(outFile, QJsonDocument(reportObj).toJson());
            out << "READBACK_BASELINE_MATCH=" << (baseDiffNodes == 0 ? "TRUE" : "FALSE") << "\n"
                << "UNTOUCHED_NODES_INTACT=" << (untouchedDiff == 0 ? "TRUE" : "FALSE") << "\n";
            if (hasExpected)
                out << "READBACK_AFTER_MATCH=" << (matchesExpected ? "TRUE" : "FALSE") << "\n";
            out << "REPORT=" << outFile << "\n";
            return 0;
        }

        if (cmd == "apply" || cmd == "restore") {
            const bool isRestore = cmd == "restore";
            const QString planPath = argValue(args, "--plan");
            const QString token = argValue(args, "--confirm-token");
            const QString opOk = argValue(args, "--operator-confirmed");
            const QString receiptDir = argValue(args, "--receipt-dir");
            require(opOk == "YES", "未收到操作员对本次操作的明确确认 (--operator-confirmed YES)");

            QDir dir(receiptDir);
            require(!dir.exists() && QDir().mkpath(dir.absolutePath()), "请指定新的回执目录");
            QFile pf(planPath);
            require(pf.open(QIODevice::ReadOnly), "无法读取预览计划文件");
            const auto po = json(pf.readAll());
            require(po["backup_sha256"].toString() == backupHash, "预览计划与备份 SHA-256 不一致");

            const int root = po["group_root"].toInt(-1);
            const int nodeId = po["node_id"].toInt(-1);
            const int stepField = po["step_field"].toInt(-1);
            const int fields = po["fields"].toInt(-1);
            const QJsonObject beforeObj = po["before"].toObject();
            const QJsonObject afterObj = po["after"].toObject();
            const QString expectedToken =
                isRestore ? computeToken("RESTORE", backupHash, root, stepField, afterObj, beforeObj)
                          : computeToken("APPLY", backupHash, root, stepField, beforeObj, afterObj);
            require(token == expectedToken, "确认令牌不匹配，拒绝写入设备");

            const ValuesById srcValues = jsonToParams(isRestore ? afterObj : beforeObj);
            const ValuesById dstValues = jsonToParams(isRestore ? beforeObj : afterObj);
            // Verify every changed entry is at most 1 LSB away from baseline to bound blast radius.
            int changedFields = 0;
            for (auto it = srcValues.cbegin(); it != srcValues.cend(); ++it) {
                const auto& a = it.value();
                const auto& b = dstValues.constFind(it.key()).value();
                for (int j = 0; j < 3; ++j)
                    for (int k = 0; k < 9; ++k)
                        if (a.raw[j][k] != b.raw[j][k]) {
                            require(std::abs(a.raw[j][k] - b.raw[j][k]) <= 0.0001001,
                                    "拒绝超出 ±1 LSB 探针范围的写入");
                            ++changedFields;
                        }
                if (a.time != b.time) {
                    require(std::abs(a.time - b.time) <= 1.001e-9,
                            "拒绝超出 ±1 LSB 时间探针范围的写入");
                    ++changedFields;
                }
                require(a.reserved == b.reserved, "不得修改保留字");
            }
            require(changedFields == 1, "探针写入/恢复必须恰好改动 1 个字段");

            Device dev;
            auto info = dev.open(portName, SuitType::VDSuitFull, dir.filePath("wire.tsv"));
            require(info.role == PrivilegeLevel::Factory, "需要出厂权限");
            require(info.identity == baseline.device, "当前设备与备份不匹配，拒绝写入");
            auto gs = groups(SuitType::VDSuitFull, {nodeId}, info.right, info.left);
            require(gs.size() == 1 && gs.front().root == root, "目标参数组不一致");

            Backup stageBaseline = baseline;
            QString applyBackupPath = backupPath;
            if (isRestore) {
                // Create a separate pre-restore snapshot so original.vdbackup is never overwritten.
                for (auto it = srcValues.cbegin(); it != srcValues.cend(); ++it)
                    stageBaseline.values[it.key()] = it.value();
                applyBackupPath = dir.filePath("pre-restore-state.vdbackup");
                stageBaseline.save(applyBackupPath);
            }
            const Plan plan = changes(stageBaseline, dstValues, gs, fields);
            require(plan.steps.size() == 1 && plan.steps.front().field == stepField,
                    "重建计划与预览不一致，已中止");
            const Receipt receipt = dev.apply(plan, applyBackupPath, info.identity);
            dev.close();

            QJsonObject recObj{
                {"action", cmd},
                {"timestamp", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"device_masked", maskIdentity(info.identity)},
                {"backup_sha256", backupHash},
                {"group_root", root},
                {"group_size", gs.front().ids.size()},
                {"node_id", nodeId},
                {"field", stepField},
                {"acknowledged", receipt.acknowledged},
                {"verified", receipt.verified},
                {"error", receipt.error},
                {"ok", receipt.error.isEmpty() && receipt.acknowledged == 1 && receipt.verified == 1},
            };
            saveFile(dir.filePath("receipt.json"), QJsonDocument(recObj).toJson());
            out << "ACTION=" << cmd << " ACK=" << receipt.acknowledged
                << " VERIFIED=" << receipt.verified
                << " OK=" << (receipt.error.isEmpty() ? "TRUE" : "FALSE") << "\n";
            if (!receipt.error.isEmpty()) {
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
