#pragma once
#include "core/Session.h"
namespace vd {
using Bytes = QByteArray;
struct Profile {
    QJsonObject config;
    static Profile local();
    PrivilegeLevel authenticate(const QString& password) const;
    Bytes scramble(Bytes data, SuitType model, bool receive) const;
    Bytes handshake(SuitType model, int address) const;
};
struct Parser {
    Bytes pending;
    int fullHandTimeAddress = -1;
    int fullStreamStride = 0; // Only for continuous Full data, never parameter replies.
    qint64 errors = 0, discarded = 0, frames = 0;
    // Full v3 参数应答在还原载荷后校验。连续上送帧则直接校验线上字节。
    QList<Bytes> feed(const Bytes& chunk, const Profile* replyCodec = nullptr,
                      SuitType model = SuitType::VDSuitFull);
};
int signedWord(quint16 w);
Bytes be(quint32 value, int count);
quint32 number(const Bytes& bytes, qsizetype i, int count = 1);
Bytes command(bool glove, int address, int opcode, const Bytes& payload = {},
              const Profile* profile = nullptr, SuitType model = SuitType::VDSuitFull);
Bytes streamCommand(SuitType model, int address, const QString& mode, const QList<int>& nodes,
                    const Profile* profile = nullptr);
struct Decoder {
    explicit Decoder(const Session& meta);
    Parser parser;
    SuitType model;
    QList<int> nodes;
    int width, opcode;
    qint64 missing = 0, bad = 0;
    std::vector<Row> decode(const Bytes& rx, double host, const Profile* codec);

  private:
    int sequence = -1;
    Row last;
    std::array<double, 31> time{}, offset{};
    Row read(const Bytes& frame, double host);
    void unwrap(std::vector<Row>& frames, quint32 gloves);
    void pairFull(std::vector<Row>& frames);
    Row project(const Row& r) const;
};
QString verifyDecode(const Session& session, const Profile* profile);
// Reproduce an earlier Full framing error from intact bytes. Never edit the source.
Session replayFullWire(Session session, const Profile* profile);
} // namespace vd
