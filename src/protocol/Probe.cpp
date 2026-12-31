#include "protocol/Probe.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QUuid>
#include <cmath>

namespace vd {
namespace {
QString confirmation(const QJsonObject& body, const QString& file, bool restore) {
    const auto path = QFileInfo(file).absoluteFilePath().toUtf8();
    const auto json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(
        QCryptographicHash::hash((restore ? "RESTORE|" : "APPLY|") + path + "|" + json,
                                 QCryptographicHash::Sha256)
            .toHex()
            .left(16));
}
Probe build(const Backup& baseline, const QString& hash, const QString& file, int node,
            const QString& mode, const QUuid& id) {
    require(baseline.model == SuitType::VDSuitFull && !baseline.device.isEmpty() &&
                !hash.isEmpty() && !id.isNull() && node >= 0 && node <= 16 &&
                baseline.values.contains(node),
            "请检查 Full 备份、根节点和预览编号");
    const auto target = groups(baseline.model, {node});
    require(target.size() == 1, "只支持单组验证");
    const auto& group = target.first();
    Params proposed = baseline.values.value(node);
    const bool time = mode == "time-1lsb";
    const int field = time ? 4 : mode == "acc-1lsb" ? 1 : mode == "gyr-1lsb" ? 2 : 0;
    require(field, "仅支持 acc-1lsb、gyr-1lsb、time-1lsb");
    const int fields = 1 << (field - 1);
    double& value = time ? proposed.time : proposed.raw[field - 1][0];
    const double scale = time ? 1e9 : 1e4;
    const double units = std::round(value * scale);
    require(units / scale == value, "原参数不在协议量化网格内");
    value = (units + (value < (time ? 4. : 3.) ? 1 : -1)) / scale;
    auto plan = changes(baseline, {{node, proposed}}, target, fields);
    require(plan.steps.size() == 1, "探针计划必须恰好包含一条指令");
    const auto& step = plan.steps.front();
    auto expected = step.before;
    expected[node] = proposed;
    require(step.field == field && step.after == expected, "探针必须仅修改指定节点的一项");
    auto nodes = [&](const ValuesById& values) {
        return Backup{baseline.model, baseline.device, values}.jsonObject().value("nodes");
    };
    QJsonObject doc{{"version", 2},
                    {"probe_id", id.toString(QUuid::WithoutBraces)},
                    {"backup_sha256", hash},
                    {"node_id", node},
                    {"mode", mode},
                    {"group_root", group.root},
                    {"group_size", group.ids.size()},
                    {"fields", fields},
                    {"step_field", field},
                    {"before", nodes(step.before)},
                    {"after", nodes(step.after)}};
    const auto apply = confirmation(doc, file, false);
    const auto restore = confirmation(doc, file, true);
    doc.insert("apply_token", apply);
    doc.insert("restore_token", restore);
    return {plan, doc};
}
} // namespace

Probe previewProbe(const Backup& baseline, const QString& hash, const QString& file, int node,
                   const QString& mode) {
    return build(baseline, hash, file, node, mode, QUuid::createUuid());
}

Probe readProbe(const Backup& baseline, const QString& hash, const QString& file) {
    QFile in(file);
    require(in.open(QIODevice::ReadOnly) && in.size() <= 65536, "预览文件无效");
    const auto doc = json(in.readAll());
    // Never take the source or destination parameter map from the preview file.
    auto probe = build(baseline, hash, file, doc["node_id"].toInt(-1), doc["mode"].toString(),
                       QUuid(doc["probe_id"].toString()));
    require(doc == probe.document, "预览与原备份、路径、目标或量化差异不符，已停止");
    return probe;
}

void claimProbe(const Probe& probe, const QString& file, bool restore, const QString& token) {
    require(!token.isEmpty() &&
                token == probe.document[restore ? "restore_token" : "apply_token"].toString(),
            "本次确认与预览或操作不符");
    const auto applyPath = file + ".apply.used";
    const auto restorePath = file + ".restore.used";
    if (restore) {
        QFile prior(applyPath);
        require(prior.open(QIODevice::ReadOnly) &&
                    prior.readAll() == probe.document["probe_id"].toString().toUtf8(),
                "缺少对应的写入记录，请人工核对");
    } else
        require(!QFileInfo::exists(restorePath), "本次验证已进入恢复阶段");
    // Claim before sending. Never retry automatically after a timeout or power loss.
    QFile marker(restore ? restorePath : applyPath);
    const auto id = probe.document["probe_id"].toString().toUtf8();
    require(marker.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
                marker.write(id) == id.size() && marker.flush(),
            "该确认已使用或无法保存操作记录，已停止");
}
} // namespace vd
