#pragma once
#include "algo/Calibration.h"
#include "protocol/Protocol.h"
#include <functional>

namespace vd {
inline constexpr Nine identity{0, 0, 0, 1, 1, 1, 0, 0, 0};
struct Params {
    std::array<Nine, 3> raw{identity, identity, identity};
    double time = 1;
    quint16 reserved = 0;
    bool operator==(const Params&) const = default;
};
using ValuesById = QMap<int, Params>;
struct Backup {
    SuitType model = SuitType::VDSuitFull;
    QString device;
    ValuesById values;
    QJsonObject jsonObject() const;
    void save(QString file) const;
    static Backup load(QString file);
};
struct Group {
    int root;
    QList<int> ids;
    bool glove;
    SuitType model;
    int address() const;
    Bytes read(bool time, const Profile* codec) const;
    Bytes write(int field, const ValuesById& data, const Profile* codec) const;
    ValuesById decode(const Bytes& raw, const Bytes& time) const;
};
QList<Group> groups(SuitType model, QList<int> selected, bool right = true, bool left = true);
struct Change {
    Group group;
    int field; // 0=全部 raw, 1..3=ACC GYR MAG, 4=时间
    ValuesById before, after;
};
struct Plan {
    QString device;
    QList<Change> steps;
    QString preview() const;
};
Plan changes(const Backup& backup, const ValuesById& proposed, const QList<Group>& targets,
             int fields);
ValuesById merge(const ValuesById& base, const Analysis& analysis, const QString& task,
                 bool adjustTime);
struct Transport {
    std::function<ValuesById(const Group&)> read;
    std::function<bool(const Change&)> send;
    std::function<bool(const Group&)> retest;
};
struct Receipt {
    int acknowledged = 0, verified = 0;
    QString error;
};
Receipt commitPlan(const Plan& plan, const Backup& backup, const QString& confirmedDevice,
                   Transport io);
} // namespace vd
