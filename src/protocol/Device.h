#pragma once
#include "protocol/Parameters.h"
#include <QElapsedTimer>
#include <QSerialPort>
#include <atomic>

namespace vd {
struct DeviceInfo {
    SuitType model = SuitType::VDSuitFull;
    bool body = false, right = false, left = false;
    int hz = 0;
    QJsonObject voltage;
    QString identity, description;
    PrivilegeLevel role = PrivilegeLevel::Normal;
};
struct Progress {
    QString message;
    int rows = 0, selected = 0, faces = 0, initialized = 0;
    int goal = 0, active = 0;
    std::vector<int> counts;
    // Capture batches and UI updates have different boundaries.
    void snapshot(const Selection& s) {
        message = s.message;
        faces = s.faces;
        initialized = s.initialized;
        selected = s.accepted;
        active = s.active;
        goal = s.goal;
        counts = s.counts;
    }
    qint64 frames = 0, errors = 0, gaps = 0, backlog = 0;
    double ms = 0;
    Batch recent;
};
class Device : public QObject {
  public:
    Device();
    ~Device() override;
    DeviceInfo open(const QString& name, SuitType model, const QString& logPath);
    void close();
    PrivilegeLevel login(const QString& password);
    Backup backup(const QList<int>& nodes);
    QString versions(const QList<int>& nodes);
    Session collect(Session meta, QString path, std::atomic_int& stop,
                    const std::function<void(Progress)>& progress);
    Receipt apply(const Plan& plan, const QString& backupPath, const QString& confirmed);

  private:
    DeviceInfo info;
    Profile profile;
    QSerialPort* port = nullptr;
    QFile* journal = nullptr;
    QElapsedTimer clock;
    QList<int> endpoints;
    QMap<int, bool> coded;
    bool blocked = false;
    const Profile* codec(int addr) const;
    void log(const char* dir, const Bytes& bytes);
    void send(Bytes data);
    Bytes request(const Bytes& data, int address, int opcode, bool codedFrame, int timeout = 1600);
    ValuesById read(const Group& g);
    QList<int> streams(const QList<int>& nodes) const;
    void stopStreaming(QList<int> addresses);
    bool retest(const Group& group);
};
} // namespace vd
