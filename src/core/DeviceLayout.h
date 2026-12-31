#pragma once
#include "core/UiTypes.h"
#include <array>
#include <stdexcept>

namespace vd {
// Recording IDs are stable. A new model needs an explicit layout and a
// compatible wire protocol before callers may open a port for it.
struct HandLayout {
    int palm = -1;
    int firstFinger = 0;
    int fingers = 0;
    constexpr quint32 fingerMask() const {
        return fingers ? ((quint32(1) << fingers) - 1) << firstFinger : 0;
    }
    constexpr quint32 palmMask() const { return palm < 0 ? 0 : quint32(1) << palm; }
    QList<int> ids() const {
        QList<int> out;
        if (palm >= 0)
            out << palm;
        for (int k = 0; k < fingers; ++k)
            out << firstFinger + k;
        return out;
    }
};

struct DeviceLayout {
    SuitType model;
    int roots; // Addressable calibration groups; finger slots follow the roots.
    HandLayout right, left;
    bool bodyEndpoint, handEndpoints;
    constexpr int nodes() const { return roots + right.fingers + left.fingers; }
    constexpr bool valid() const {
        if (roots < 1 || nodes() > 31 || nodes() < roots || !(bodyEndpoint || handEndpoints))
            return false;
        auto validHand = [&](HandLayout h) {
            return h.fingers >= 0 && h.palm >= -1 && h.palm < roots &&
                   (h.palm >= 0 || (!h.fingers && !handEndpoints)) &&
                   (!h.fingers || (h.firstFinger >= roots && h.firstFinger + h.fingers <= nodes()));
        };
        return validHand(right) && validHand(left) && !(right.palmMask() & left.palmMask()) &&
               !(right.fingerMask() & left.fingerMask());
    }
};

inline constexpr std::array deviceLayouts{
    DeviceLayout{SuitType::VDSuit, 17, {5}, {8}, true, false},
    DeviceLayout{SuitType::VDSuitFull, 17, {5, 17, 5}, {8, 22, 5}, true, false},
    DeviceLayout{SuitType::mHandPro, 2, {0, 2, 7}, {1, 9, 7}, false, true},
    DeviceLayout{SuitType::DreamsCapX1, 17, {5, 17, 7}, {8, 24, 7}, true, true},
};
static_assert([] {
    for (const auto& a : deviceLayouts) {
        if (!a.valid())
            return false;
        for (const auto& b : deviceLayouts)
            if (&a != &b && a.model == b.model)
                return false;
    }
    return true;
}());

inline constexpr const DeviceLayout& deviceLayout(SuitType model) {
    for (const auto& entry : deviceLayouts)
        if (entry.model == model)
            return entry;
    throw std::runtime_error("未注册或不可用的设备机型");
}
} // namespace vd
