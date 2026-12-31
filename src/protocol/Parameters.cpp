#include "protocol/Parameters.h"
#include "core/DeviceLayout.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace vd {
static QString digest(const QJsonObject& obj) {
    return QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(obj).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256)
            .toHex());
}
QJsonObject Backup::jsonObject() const {
    QJsonObject nodes;
    for (auto it = values.begin(); it != values.end(); ++it) {
        QJsonArray p;
        for (auto& nine : it->raw)
            for (double v : nine)
                p.append(v);
        p.append(it->reserved);
        p.append(it->time);
        nodes[QString::number(it.key())] = p;
    }
    return {{"version", 1}, {"device", device}, {"model", int(model)}, {"nodes", nodes}};
}
void Backup::save(QString path) const {
    auto d = jsonObject();
    d.insert("sha256", digest(d));
    require(!QFile::exists(path), "不得覆盖已有备份");
    saveFile(path, QJsonDocument(d).toJson());
    require(load(path).values == values, "备份读回校验失败");
}
Backup Backup::load(QString file) {
    QFile f(file);
    require(f.open(QIODevice::ReadOnly), "备份不可读");
    auto d = json(f.readAll());
    auto hash = d.take("sha256");
    require(hash.toString() == digest(d) && d["version"].toInt() == 1, "备份校验失败");
    Backup b{SuitType(d["model"].toInt()), d["device"].toString(), {}};
    auto nodes = d["nodes"].toObject();
    for (auto k : nodes.keys()) {
        auto a = nodes[k].toArray();
        bool valid = false;
        int id = k.toInt(&valid);
        require(valid && id >= 0 && id < nodeCount(b.model) && a.size() == 29, "节点参数长度异常");
        for (auto v : a)
            require(v.isDouble(), "备份含非法值");
        Params p;
        int i = 0;
        for (auto& nine : p.raw)
            for (double& v : nine)
                v = a[i++].toDouble();
        p.reserved = quint16(a[27].toInt());
        p.time = a[28].toDouble();
        b.values.insert(id, p);
    }
    require(!b.device.isEmpty() && !b.values.empty(), "缺少设备或节点");
    return b;
}
QList<Group> groups(SuitType model, QList<int> selected, bool right, bool left) {
    QList<Group> list;
    const auto& layout = deviceLayout(model);
    auto r = hand(model, false), l = hand(model, true);
    for (int id : selected) {
        if ((r.contains(id) && id != r.first()) || (l.contains(id) && id != l.first()))
            continue;
        bool isR = id == layout.right.palm && right, isL = id == layout.left.palm && left;
        bool glove = (isR || isL) && layout.handEndpoints;
        if (!layout.bodyEndpoint && !glove)
            continue;
        list.append({id, isR ? r : isL ? l : QList<int>{id}, glove, model});
    }
    return list;
}
int Group::address() const { return model == SuitType::mHandPro ? 5 + 3 * root : root; }
Bytes Group::read(bool time, const Profile* codec) const {
    if ((model == SuitType::DreamsCapX1 || model == SuitType::VDSuit) && !glove && !time)
        return command(false, 255, 0x8c, be(1u << root, 3), codec, model);
    return command(glove, address(), time ? (glove ? 0x8c : 0xd3) : (glove ? 0x89 : 0xd1), {},
                   codec, model);
}
static double quant(double value) {
    double q = std::round(value * 1e4);
    require(std::isfinite(q) && std::abs(q) < 32768, "数值超出可逆量程或落在 0x8000 歧义边界");
    return q / 1e4;
}
static double quantTime(double t) {
    double q = std::round(t * 1e9);
    require(q > 0 && q <= 4294967295., "时间量化越界");
    return q / 1e9;
}
Bytes Group::write(int field, const ValuesById& data, const Profile* codec) const {
    require(field >= 0 && field <= 4, "未知参数项");
    Bytes bytes;
    for (int id : ids) {
        require(data.contains(id), "缺少手套组中节点的原值");
        auto& p = data.constFind(id).value();
        if (field == 4) {
            bytes += be(quint32(std::llround(quantTime(p.time) * 1e9)), 4);
            continue;
        }
        for (int j = 0; j < 3; ++j)
            if (!field || field == j + 1) {
                for (double v : p.raw[j])
                    bytes += be(quint16(std::llround(quant(v) * 1e4)), 2);
            }
        if (!field)
            bytes += be(p.reserved, 2);
    }
    if (field == 4) {
        // 原版身体时间标量在 6 行数组中扩展；独立手套为 6 或 8 个独立值。
        if (ids.size() == 1)
            bytes = bytes.repeated(6);
        return command(glove, address(), glove ? 0x90 : 0xd2, bytes, codec, model);
    }
    if (glove)
        return command(true, address(), field ? 0x96 - field : 0x88, bytes, codec, model);
    if ((model == SuitType::DreamsCapX1 || model == SuitType::VDSuit))
        return command(false, 255, 0x8b, be(1u << root, 3) + char(field) + bytes, codec, model);
    return command(false, address(), 0xd0, char(field) + bytes, codec, model);
}
ValuesById Group::decode(const Bytes& raw, const Bytes& time) const {
    ValuesById values;
    int start = (model == SuitType::DreamsCapX1 || model == SuitType::VDSuit) && !glove ? 3 : 0;
    require(raw.size() == start + 56 * ids.size() && time.size() == 4 * ids.size(),
            "Raw/Time 分组长度错误，检查手套是否在线");
    if (start)
        require(number(raw, 0, 3) == (1u << root), "X1 应答节点不符");
    int k = 0;
    for (int id : ids) {
        Params p;
        for (auto& nine : p.raw)
            for (double& v : nine) {
                v = signedWord(quint16(number(raw, start, 2))) / 1e4;
                start += 2;
            }
        p.reserved = quint16(number(raw, start, 2));
        start += 2;
        p.time = number(time, 4 * k++, 4) / 1e9;
        values.insert(id, p);
    }
    return values;
}
ValuesById merge(const ValuesById& base, const Analysis& a, const QString& task, bool adjustTime) {
    require(!a.clockDiagnostic, "时间倒退的诊断结果不能合并写入");
    require(!a.wireReplay, "重新解码的诊断段不能合并写入");
    require(!a.selection.missing, "缺少节点或帧，不能合并写入");
    require(a.rejected.isEmpty(), "存在无效节点，不允许合并部分结果");
    require(a.lowSpeedRows.isEmpty(),"动态 GYR 选入低速数据，仅供诊断，不能合并参数");
    ValuesById values;
    int index = task.contains("acc", Qt::CaseInsensitive)   ? 0
                : task.contains("mag", Qt::CaseInsensitive) ? 2
                                                            : 1;
    for (auto& n : a.results) {
        require(base.contains(n.id), "缺少原参数");
        auto p = base[n.id];
        if (task.startsWith("repair")) {
            for (int k = 0; k < 3; ++k)
                p.raw[index][k] += n.fit.bias[k];
        } else
            p.raw[index] = n.fit.params();
        if (adjustTime && index == 1)
            p.time = n.fit.rate;
        values.insert(n.id, p);
    }
    return values;
}
Plan changes(const Backup& b, const ValuesById& proposed, const QList<Group>& targets, int fields) {
    require(fields > 0 && fields < 16 && !targets.empty(), "请选择目标节点和参数");
    Plan plan{b.device, {}};
    for (auto& g : targets) {
        require(g.model == b.model, "机型不匹配");
        ValuesById current;
        for (int id : g.ids) {
            require(b.values.contains(id), "节点备份不全");
            current[id] = b.values[id];
        }
        QList<int> order;
        if ((fields & 7) == 7)
            order << 0;
        else
            for (int i = 0; i < 3; ++i)
                if (fields & (1 << i))
                    order << i + 1;
        if (fields & 8)
            order << 4;
        for (int field : order) {
            ValuesById next = current;
            for (int id : g.ids)
                if (proposed.contains(id)) {
                    auto& p = next[id];
                    auto& q = proposed.constFind(id).value();
                    if (field == 4)
                        p.time = quantTime(q.time);
                    else
                        for (int j = 0; j < 3; ++j)
                            if (!field || field == j + 1)
                                for (int k = 0; k < 9; ++k)
                                    p.raw[j][k] = quant(q.raw[j][k]);
                }
            if (current != next) {
                g.write(field, next, nullptr);
                g.write(field, current, nullptr);
                plan.steps.append({g, field, current, next});
                current = next;
            }
        }
    }
    return plan;
}
QString Plan::preview() const {
    QString text;
    QTextStream out(&text);
    out.setRealNumberPrecision(12);
    out << "设备 " << device << "    指令数 " << steps.size() << "\n";
    for (auto& step : steps) {
        out << "组 " << step.group.root << "    影响 " << step.group.ids.size()
            << " 节点    参数项 " << step.field << "\n";
        for (int id : step.group.ids) {
            auto p = step.before[id], q = step.after[id];
            for (int j = 0; j < 3; ++j)
                for (int k = 0; k < 9; ++k)
                    if (p.raw[j][k] != q.raw[j][k])
                        out << "ID " << id << "  " << QStringList{"ACC", "GYR", "MAG"}[j] << "["
                            << k + 1 << "]  " << p.raw[j][k] << " → " << q.raw[j][k] << "\n";
            if (p.time != q.time)
                out << "ID " << id << "  时间  " << p.time << " → " << q.time << "\n";
        }
    }
    return text;
}
Receipt commitPlan(const Plan& plan, const Backup& backup, const QString& confirmedDevice,
                   Transport io) {
    Receipt receipt;
    try {
        require(!plan.steps.empty() && !confirmedDevice.isEmpty() &&
                    backup.device == confirmedDevice && plan.device == confirmedDevice,
                "无有效确认或目标设备已变更");
        auto working = backup.values;
        for (auto& change : plan.steps) {
            for (int id : change.group.ids) {
                require(working.contains(id) && working[id] == change.before[id], "备份与计划不符");
                working[id] = change.after[id];
            }
        }
        for (auto& change : plan.steps) {
            require(io.read(change.group) == change.before, "设备参数已变化，请重新备份");
            require(io.send(change), "设备拒绝或应答超时");
            ++receipt.acknowledged;
            require(io.read(change.group) == change.after, "读回不一致，停止后续写入");
            ++receipt.verified;
        }
        for (auto& change : plan.steps)
            require(io.retest(change.group), "复测失败，请检查设备");
    } catch (std::exception& e) {
        receipt.error = QString::fromUtf8(e.what());
    }
    return receipt;
}
} // namespace vd
