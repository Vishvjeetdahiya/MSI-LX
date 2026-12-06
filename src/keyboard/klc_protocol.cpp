#include "klc_protocol.h"
#include "klc_keymap.h"
#include <algorithm>
#include <unordered_set>

namespace KLC {

static inline uint8_t clampU8(int v) {
    return static_cast<uint8_t>(std::clamp(v, 0, 255));
}

QByteArray Protocol::buildDirectPacket(const QMap<int, QColor> &keyColors, const QColor &baseColor) {
    QByteArray buf(static_cast<int>(DIRECT_PACKET_SIZE), 0);
    buf[0] = 0x00;
    buf[1] = 0x0C;
    buf[2] = 0x00;
    buf[3] = 0x66;
    buf[4] = 0x00;

    const uint8_t br = clampU8(baseColor.red());
    const uint8_t bg = clampU8(baseColor.green());
    const uint8_t bb = clampU8(baseColor.blue());

    int slot = 0;
    std::unordered_set<int> usedIds;

    for (const auto &key : ALL_KEYS) {
        if (slot >= 130) break;
        if (usedIds.find(key.msi) != usedIds.end()) continue;

        QColor c = keyColors.value(key.msi, baseColor);
        int offset = 5 + (slot * 4);

        buf[offset + 0] = static_cast<char>(clampU8(key.msi));
        buf[offset + 1] = static_cast<char>(clampU8(c.red()));
        buf[offset + 2] = static_cast<char>(clampU8(c.green()));
        buf[offset + 3] = static_cast<char>(clampU8(c.blue()));

        usedIds.insert(key.msi);
        slot++;
    }

    for (auto it = keyColors.constBegin(); it != keyColors.constEnd(); ++it) {
        if (slot >= 130) break;
        int msiCode = it.key();
        if (usedIds.find(msiCode) != usedIds.end()) continue;

        const QColor &c = it.value();
        int offset = 5 + (slot * 4);

        buf[offset + 0] = static_cast<char>(clampU8(msiCode));
        buf[offset + 1] = static_cast<char>(clampU8(c.red()));
        buf[offset + 2] = static_cast<char>(clampU8(c.green()));
        buf[offset + 3] = static_cast<char>(clampU8(c.blue()));

        usedIds.insert(msiCode);
        slot++;
    }

    for (int id = 1; id <= 145 && slot < 130; ++id) {
        if (usedIds.find(id) != usedIds.end()) continue;
        int offset = 5 + (slot * 4);
        buf[offset + 0] = static_cast<char>(id);
        buf[offset + 1] = static_cast<char>(br);
        buf[offset + 2] = static_cast<char>(bg);
        buf[offset + 3] = static_cast<char>(bb);
        slot++;
    }
    for (int id = 224; id <= 240 && slot < 130; ++id) {
        if (usedIds.find(id) != usedIds.end()) continue;
        int offset = 5 + (slot * 4);
        buf[offset + 0] = static_cast<char>(id);
        buf[offset + 1] = static_cast<char>(br);
        buf[offset + 2] = static_cast<char>(bg);
        buf[offset + 3] = static_cast<char>(bb);
        slot++;
    }

    return buf;
}

QByteArray Protocol::buildFirmwareColorPacket(uint8_t regionId, const std::vector<int> &msiCodes, const QColor &color) {
    QByteArray buf(static_cast<int>(FIRMWARE_PACKET_SIZE), 0);
    buf[0] = 0x00; // HID Report ID 0x00 (required by hidapi for unnumbered descriptors)
    buf[1] = 0x0E;
    buf[2] = 0x00;
    buf[3] = static_cast<char>(regionId);
    buf[4] = 0x00;

    const uint8_t r = clampU8(color.red());
    const uint8_t g = clampU8(color.green());
    const uint8_t b = clampU8(color.blue());

    int slot = 0;
    for (int msi : msiCodes) {
        if (slot >= static_cast<int>(SLOTS_PER_FIRMWARE_PACKET)) break;
        int offset = 5 + (slot * 12);
        buf[offset + 0] = static_cast<char>(r);
        buf[offset + 1] = static_cast<char>(g);
        buf[offset + 2] = static_cast<char>(b);
        buf[offset + 3] = 0;
        buf[offset + 4] = 0;
        buf[offset + 5] = 0;
        buf[offset + 6] = 0;
        buf[offset + 7] = 0;
        buf[offset + 8] = 0;
        buf[offset + 9] = 1;
        buf[offset + 10] = 0;
        buf[offset + 11] = static_cast<char>(clampU8(msi));
        slot++;
    }

    buf[523] = 0x08;
    buf[524] = 0x39;

    return buf;
}

QByteArray Protocol::buildFirmwarePerKeyPacket(uint8_t regionId, const std::vector<int> &msiCodes, const QMap<int, QColor> &keyColors, const QColor &fallbackColor) {
    QByteArray buf(static_cast<int>(FIRMWARE_PACKET_SIZE), 0);
    buf[0] = 0x00; // HID Report ID 0x00 (required by hidapi for unnumbered descriptors)
    buf[1] = 0x0E;
    buf[2] = 0x00;
    buf[3] = static_cast<char>(regionId);
    buf[4] = 0x00;

    int slot = 0;
    for (int msi : msiCodes) {
        if (slot >= static_cast<int>(SLOTS_PER_FIRMWARE_PACKET)) break;
        QColor c = keyColors.value(msi, fallbackColor);
        int offset = 5 + (slot * 12);
        buf[offset + 0] = static_cast<char>(clampU8(c.red()));
        buf[offset + 1] = static_cast<char>(clampU8(c.green()));
        buf[offset + 2] = static_cast<char>(clampU8(c.blue()));
        buf[offset + 3] = 0;
        buf[offset + 4] = 0;
        buf[offset + 5] = 0;
        buf[offset + 6] = 0;
        buf[offset + 7] = 0;
        buf[offset + 8] = 0;
        buf[offset + 9] = 1;
        buf[offset + 10] = 0;
        buf[offset + 11] = static_cast<char>(clampU8(msi));
        slot++;
    }

    buf[523] = 0x08;
    buf[524] = 0x39;

    return buf;
}

QByteArray Protocol::buildCommitPacket() {
    QByteArray buf(static_cast<int>(COMMIT_PACKET_SIZE), 0);
    buf[0] = 0x00; // HID Report ID 0x00
    buf[1] = 0x09;
    return buf;
}

}
