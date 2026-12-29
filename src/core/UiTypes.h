#pragma once

#include <QString>
#include <QStringList>

namespace vd {

enum class SuitType {
    VDSuit = 0,
    VDSuitMiniFlex = 1,
    VDSuitFull = 2,
    mHandPro = 3,
    DreamsCapX1 = 4,
    VDSuitMiniCore = 5,
};

enum class ViewState {
    Disconnected = 0,
    Connected = 1,
    DataView = 2,
    Calibration = 3,
    AbnormalDetect = 4,
};

enum class PrivilegeLevel {
    Normal = 0,
    Admin = 1,
    Factory = 2,
};

inline QStringList suitTypeDisplayNames() {
    return {
        QStringLiteral("VDSuit (不可用)"),
        QStringLiteral("VDSuitMini Flex (不可用)"),
        QStringLiteral("VDSuitFull"),
        QStringLiteral("mHandPro"),
        QStringLiteral("DreamsCapX1"),
        QStringLiteral("VDSuitMini Core (不可用)"),
    };
}

inline QStringList mockBodyNodeList(SuitType suit) {
    switch (suit) {
    case SuitType::VDSuit:
    case SuitType::VDSuitFull:
    case SuitType::DreamsCapX1:
        return {
            QStringLiteral("0 【腰部】"),
            QStringLiteral("1 【背部】"),
            QStringLiteral("2 【头部】"),
            QStringLiteral("3 【右大臂】"),
            QStringLiteral("4 【右前臂】"),
            QStringLiteral("5 【右手掌】"),
            QStringLiteral("6 【左大臂】"),
            QStringLiteral("7 【左前臂】"),
            QStringLiteral("8 【左手掌】"),
            QStringLiteral("9 【右大腿】"),
            QStringLiteral("10 【右小腿】"),
            QStringLiteral("11 【右脚背】"),
            QStringLiteral("12 【左大腿】"),
            QStringLiteral("13 【左小腿】"),
            QStringLiteral("14 【左脚背】"),
            QStringLiteral("15 【右肩】"),
            QStringLiteral("16 【左肩】"),
        };
    case SuitType::VDSuitMiniFlex:
        return {
            QStringLiteral("1 【背部】"),
            QStringLiteral("3 【右大臂】"),
            QStringLiteral("4 【右前臂】"),
            QStringLiteral("5 【右手掌】"),
            QStringLiteral("6 【左大臂】"),
            QStringLiteral("7 【左前臂】"),
            QStringLiteral("8 【左手掌】"),
        };
    case SuitType::mHandPro:
        return {
            QStringLiteral("0 【右手掌】"),
            QStringLiteral("1 【左手掌】"),
        };
    case SuitType::VDSuitMiniCore:
        return {};
    }
    return {};
}

}  // namespace vd
