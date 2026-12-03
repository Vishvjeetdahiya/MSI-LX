#ifndef KLC_PROTOCOL_H
#define KLC_PROTOCOL_H

#include <QByteArray>
#include <QColor>
#include <QMap>
#include <vector>

namespace KLC {

class Protocol {
public:
    static QByteArray buildDirectPacket(const QMap<int, QColor> &keyColors, const QColor &baseColor);
    static QByteArray buildFirmwareColorPacket(uint8_t regionId, const std::vector<int> &msiCodes, const QColor &color);
    static QByteArray buildFirmwarePerKeyPacket(uint8_t regionId, const std::vector<int> &msiCodes, const QMap<int, QColor> &keyColors, const QColor &fallbackColor = QColor(0, 0, 0));
    static QByteArray buildCommitPacket();
};

}

#endif
