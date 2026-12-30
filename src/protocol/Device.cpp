#include "protocol/Device.h"
#include "algo/Selection.h"
#include "core/RecordingQueue.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QScopeGuard>
#include <QSerialPortInfo>
#include <QThread>

namespace vd {
Device::Device() : port(new QSerialPort(this)), journal(new QFile(this)) {}
Device::~Device() { close(); }
const Profile* Device::codec(int addr) const { return coded.value(addr) ? &profile : nullptr; }
void Device::log(const char* dir, const Bytes& bytes) {
    auto line = Bytes::number(clock.nsecsElapsed()) + '\t' + dir + '\t' + bytes.toHex() + '\n';
    require(journal->write(line) == line.size() && journal->flush(), "收发日志写入失败");
}
void Device::send(Bytes data) {
    require(port->isOpen() && port->write(data) == data.size(), "串口已断开或写失败");
    while (port->bytesToWrite())
        require(port->waitForBytesWritten(500), "发送超时");
    log("tx", data);
}
Bytes Device::request(const Bytes& data, int address, int opcode, bool codedFrame, int timeout) {
    send(data);
    QElapsedTimer wait;
    wait.start();
    Parser parser;
    if (opcode == 0xd3 && info.model == SuitType::VDSuitFull)
        parser.fullHandTimeAddress = address;
    while (wait.elapsed() < timeout) {
        if (!port->bytesAvailable() && !port->waitForReadyRead(40)) {
            require(port->error() == QSerialPort::TimeoutError ||
                        port->error() == QSerialPort::NoError,
                    "串口掉线");
            continue;
        }
        auto rx = port->readAll();
        log("rx", rx);
        const auto* replyCodec = codedFrame ? codec(data.front() == '{' ? address : 255) : nullptr;
        for (auto f : parser.feed(rx, replyCodec, info.model)) {
            if (f.front() != data.front() || f.size() < 12)
                continue;
            if (number(f, 5) != quint32(address) || number(f, 6) != quint32(opcode) ||
                number(f, 7, 2) + 11 != f.size())
                continue;
            require(number(f, 9) == 1,
                    QString("设备拒绝指令 %1 地址 %2").arg(opcode, 2, 16).arg(address));
            return f;
        }
    }
    throw std::runtime_error(
        QString("应答超时 0x%1 地址 %2").arg(opcode, 2, 16).arg(address).toStdString());
}
DeviceInfo Device::open(const QString& name, SuitType model, const QString& logPath) {
    require(!port->isOpen(), "已经连接");
    nodeCount(model);
    QSerialPortInfo dev(name);
    require(!dev.isNull() && dev.portName() == name, "设备已拔出，请重新搜索");
    profile = Profile::local();
    info = {};
    info.model = model;
    journal->setFileName(logPath);
    require(journal->open(QIODevice::NewOnly | QIODevice::WriteOnly), "无法创建会话日志");
    clock.start();
    try {
        port->setPort(dev);
        require(port->setBaudRate(3000000) && port->setDataBits(QSerialPort::Data8) &&
                    port->setParity(QSerialPort::NoParity) &&
                    port->setFlowControl(QSerialPort::NoFlowControl) &&
                    port->setStopBits(QSerialPort::OneStop),
                "串口配置失败");
        require(port->open(QIODevice::ReadWrite),
                name + " 串口占用或无法打开 " + port->errorString());
        auto handshake = [&](int address) {
            bool glove = address != 255;
            Bytes reply;
            try {
                reply = request(profile.handshake(model, address), address, 0x80, false);
            } catch (const std::exception& e) {
                if (model != SuitType::VDSuitFull &&
                    QString::fromUtf8(e.what()).startsWith("应答超时"))
                    return;
                throw;
            }
            require(reply.size() >= (glove ? 49 : 42) && number(reply, 10) > 0, "无效握手应答");
            if (model == SuitType::VDSuitFull)
                require(number(reply, reply.size() - 4) == 3, "设备类型与 VDSuitFull 不符");
            int version = reply[glove ? 48 : 41] - '0';
            require(version >= 0 && version <= 9, "未识别的协议版本");
            coded[address] = version >= 2;
            if (!info.hz)
                info.hz = int(number(reply, 10));
            endpoints << address;
            if (address == 255)
                info.body = true;
            else if (address == 5)
                info.right = true;
            else
                info.left = true;
            info.voltage[QString::number(address)] = number(reply, glove ? 21 : 12, 2) / 1000.;
            info.description += QString(" %1  %2 Hz  %3 V  v%4")
                                    .arg(address == 255 ? "身体"
                                         : address == 5 ? "右手"
                                                        : "左手")
                                    .arg(number(reply, 10))
                                    .arg(number(reply, glove ? 21 : 12, 2) / 1000.)
                                    .arg(version);
        };
        if (model != SuitType::mHandPro)
            handshake(255);
        if (model == SuitType::DreamsCapX1 || model == SuitType::mHandPro) {
            handshake(5);
            handshake(8);
        }
        require(!endpoints.empty(), "未识别目标设备");
        if (model == SuitType::VDSuitFull)
            info.left = info.right = true;
        info.identity = QString("%1 / %2 / %3 / %4-%5")
                            .arg(suitTypeDisplayNames()[int(model)], name, dev.serialNumber())
                            .arg(dev.vendorIdentifier(), 4, 16)
                            .arg(dev.productIdentifier(), 4, 16);
        info.role = profile.authenticate({});
        blocked = false;
        return info;
    } catch (...) {
        close();
        throw;
    }
}
PrivilegeLevel Device::login(const QString& password) {
    return info.role = profile.authenticate(password);
}
void Device::close() {
    if (port->isOpen()) {
        for (int addr : endpoints)
            try {
                send(command(addr != 255, addr, 0x7f, {}, codec(addr), info.model));
            } catch (...) {
            }
        port->close();
    }
    journal->close();
    endpoints.clear();
    coded.clear();
    info = {};
}
ValuesById Device::read(const Group& g) {
    int addr = g.glove ? g.address() : 255;
    auto get = [&](bool time) {
        auto cmd = g.read(time, nullptr);
        auto rx = request(g.read(time, codec(addr)), int(number(cmd, 5)), int(number(cmd, 6)), true,
                          1500);
        return rx.mid(10, rx.size() - 12);
    };
    auto raw = get(false);
    auto t = get(true);
    return g.decode(raw, t);
}
Backup Device::backup(const QList<int>& ids) {
    Backup b{info.model, info.identity, {}};
    for (auto& g : groups(info.model, ids, info.right, info.left)) {
        try {
            b.values.insert(read(g));
        } catch (const std::exception& e) {
            throw std::runtime_error(QString("节点组 %1 读取失败，未建立可写备份。%2")
                                         .arg(g.root)
                                         .arg(e.what())
                                         .toStdString());
        }
    }
    require(!b.values.empty(), "未选择在线节点");
    return b;
}
QString Device::versions(const QList<int>& ids) {
    QString result = info.identity + "\n" + info.description + "\n";
    if (info.model != SuitType::VDSuitFull)
        return result;
    // Match VDWAP::ReadVersionVDSuitFull: exit scrambled mode (0x25), send the
    // version-query connect frame (0xf7, same handshake payload as 0x80), wait
    // 200 ms, then query each body/root ID (0..16) with plaintext 0xf1.
    const bool wasCoded = coded.value(255);
    const Bytes hs = profile.handshake(info.model, 255);
    const Bytes payload = hs.mid(9, hs.size() - 11);
    send(command(false, 255, 0x25));
    QElapsedTimer drain;
    drain.start();
    while (drain.elapsed() < 300) {
        if (port->bytesAvailable() || port->waitForReadyRead(40))
            log("rx", port->readAll());
    }
    coded[255] = false;
    request(command(false, 255, 0xf7, payload), 255, 0xf7, false, 1500);
    QThread::msleep(200);
    for (int id : ids)
        if (id <= 16) {
            try {
                auto f = request(command(false, id, 0xf1), id, 0xf1, false, 800);
                require(f.size() >= 19, "版本应答过短");
                result += QString("ID %1   FW %2.%3   HW %4.%5   20%6-%7-%8\n")
                              .arg(id)
                              .arg(number(f, 10))
                              .arg(number(f, 11))
                              .arg(number(f, 12))
                              .arg(number(f, 13))
                              .arg(number(f, 14))
                              .arg(number(f, 15))
                              .arg(number(f, 16));
            } catch (const std::exception& e) {
                result += QString("ID %1   未响应 (%2)\n").arg(id).arg(QString::fromUtf8(e.what()));
            }
        }
    // Restore the original handshake state so subsequent commands stay valid.
    if (wasCoded) {
        try {
            request(hs, 255, 0x80, false, 1500);
            coded[255] = true;
        } catch (...) {
            coded[255] = false;
        }
    }
    return result;
}
QList<int> Device::streams(const QList<int>& nodes) const {
    QList<int> list;
    for (auto g : groups(info.model, nodes, info.right, info.left)) {
        int addr = g.glove ? g.address() : 255;
        if (endpoints.contains(addr) && !list.contains(addr))
            list << addr;
    }
    return list;
}
void Device::stopStreaming(QList<int> addresses) {
    for (int addr : addresses)
        send(streamCommand(info.model, addr, "stop", {}, codec(addr)));
    QElapsedTimer t;
    t.start();
    while (port->bytesAvailable() || port->waitForReadyRead(150)) {
        log("rx", port->readAll());
        require(t.elapsed() < 2000, "设备未停止上送");
    }
}
Session Device::collect(Session s, QString path, std::atomic_int& stop,
                        const std::function<void(Progress)>& progress) {
    require(info.model == s.model && info.hz > 0 && port->isOpen(), "请重新连接");
    bool factory = s.mode != "after" && s.task != "basic";
    require(!factory || info.role == PrivilegeLevel::Factory, "需要出厂权限");
    s.hz = info.hz;
    s.options["device"] = info.identity;
    s.options["protocol"] = info.description;
    s.options["voltage"] = info.voltage;
    s.options["started"] = QDateTime::currentDateTime().toString("yyyy/MM/dd HH:mm:ss");
    s.options["journal"] = QFileInfo(journal->fileName()).fileName();
    auto addresses = streams(s.nodes);
    require(!addresses.empty(), "未选中可用节点");
    if (s.task == "motor") {
        auto g = groups(info.model, s.nodes, info.right, info.left).front();
        auto params = read(g);
        QJsonArray gyro;
        for (double x : params[g.root].raw[1])
            gyro.append(x);
        s.options["oldG"] = gyro;
    }
    RecordingQueue file(path, s);
    Decoder decoder(s);
    Selector selector(s);
    QElapsedTimer t;
    t.start();
    auto record = [&](Batch b) {
        file.append(b);
        s.batches.push_back(std::move(b));
    };
    auto transmit = [&](Bytes tx) {
        send(tx);
        record({t.nsecsElapsed() / 1e9, {}, tx, {}});
    };
    bool started = false;
    auto guard = qScopeGuard([&] {
        if (started)
            try {
                stopStreaming(addresses);
            } catch (...) {
                close();
            }
    });
    for (int addr : addresses)
        transmit(
            command(addr != 255, addr, addr == 255 ? 0xf0 : 0x96, {}, codec(addr), info.model));
    QThread::msleep(500);
    if (port->bytesAvailable()) {
        auto bytes = port->readAll();
        log("rx", bytes);
        record({t.nsecsElapsed() / 1e9, bytes, {}, {}});
    }
    for (int addr : addresses) {
        started = true;
        transmit(streamCommand(info.model, addr, s.mode, s.nodes, codec(addr)));
    }
    Progress p;
    qint64 last = t.elapsed(), lastUi = 0;
    QString failure;
    try {
        while (!stop.load()) {
            if (!port->bytesAvailable())
                port->waitForReadyRead(30);
            require(port->error() == QSerialPort::NoError ||
                        port->error() == QSerialPort::TimeoutError,
                    "串口断开");
            require(t.elapsed() - last < 2500, "超过 2.5 秒无有效帧，已保留记录");
            p.backlog = std::max(p.backlog, port->bytesAvailable());
            if (!port->bytesAvailable())
                continue;
            Batch b;
            b.rx = port->readAll();
            b.t = t.nsecsElapsed() / 1e9;
            QElapsedTimer elapsed;
            elapsed.start();
            b.rows = decoder.decode(b.rx, b.t, codec(addresses.front()));
            if (!b.rows.empty()) {
                last = t.elapsed();
                p.rows += int(b.rows.size());
                selector.add(b);
                p.recent.rows.insert(p.recent.rows.end(), b.rows.begin(), b.rows.end());
            }
            record(std::move(b));
            auto& state = selector.result();
            p.message = state.message;
            p.faces = state.faces;
            p.initialized = state.initialized;
            p.selected = state.accepted;
            p.frames = decoder.parser.frames;
            p.errors = decoder.parser.errors + decoder.bad;
            p.gaps = decoder.missing;
            p.ms = std::max(p.ms, elapsed.nsecsElapsed() / 1e6);
            if (t.elapsed() - lastUi >= 100 || state.done) {
                lastUi = t.elapsed();
                progress(p);
                p.recent.rows.clear();
            }
            if (state.done)
                break;
        }
    } catch (std::exception& e) {
        failure = e.what();
    }
    started = false;
    try {
        stopStreaming(addresses);
    } catch (const std::exception& e) {
        close();
        failure += " 停止上送失败，已断开 " + QString::fromUtf8(e.what());
    }
    QJsonObject stats{{"frames", p.frames},
                      {"errors", p.errors},
                      {"gaps", p.gaps},
                      {"backlogBytes", p.backlog},
                      {"queueBatches", file.peak()},
                      {"maxBatchMs", p.ms},
                      {"incomplete", !failure.isEmpty() || stop == 2}};
    file.finish(stats);
    s.options["capture"] = stats;
    require(failure.isEmpty(), failure);
    return s;
}
bool Device::retest(const Group& group) {
    int addr = group.glove ? group.address() : 255;
    auto packet = streamCommand(info.model, addr, "after", group.ids, codec(addr));
    quint32 mask = 0;
    for (int id : group.ids)
        mask |= 1u << id;
    auto guard = qScopeGuard([&] {
        try {
            stopStreaming({addr});
        } catch (...) {
            close();
        }
    });
    Session s;
    s.width = 10;
    s.model = info.model;
    s.mode = "after";
    s.nodes = group.ids;
    Decoder decoder(s);
    send(packet);
    QElapsedTimer wait;
    wait.start();
    int good = 0;
    while (wait.elapsed() < 2200 && good < 5) {
        if (!port->bytesAvailable() && !port->waitForReadyRead(40))
            continue;
        auto bytes = port->readAll();
        log("rx", bytes);
        for (auto& row : decoder.decode(bytes, wait.elapsed() / 1000., codec(addr))) {
            if ((row.present & mask) != mask)
                return false;
            for (auto& values : row.samples)
                if (std::all_of(values.begin(), values.begin() + 9,
                                [](double v) { return v == 0; }))
                    return false;
            ++good;
        }
    }
    guard.dismiss();
    stopStreaming({addr});
    return good >= 5 && !decoder.bad && !decoder.parser.errors;
}
Receipt Device::apply(const Plan& plan, const QString& path, const QString& confirmed) {
    require(!blocked && info.role == PrivilegeLevel::Factory && confirmed == info.identity &&
                port->isOpen(),
            "权限不足、设备变更或上次失败，禁止写入");
    auto baseline = Backup::load(path);
    auto result = commitPlan(
        plan, baseline, confirmed,
        {[this](auto& group) { return read(group); },
         [this](auto& c) {
             auto& g = c.group;
             auto plain = g.write(c.field, c.after, nullptr);
             auto bytes = g.write(c.field, c.after, codec(g.glove ? g.address() : 255));
             return !request(bytes, int(number(plain, 5)), int(number(plain, 6)), true).isEmpty();
         },
         [this](auto& g) { return retest(g); }});
    if (!result.error.isEmpty())
        blocked = true;
    return result;
}
} // namespace vd
