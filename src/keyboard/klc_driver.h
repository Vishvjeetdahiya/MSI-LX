#ifndef KLC_DRIVER_H
#define KLC_DRIVER_H

#include <cstddef>
#include <mutex>
#include <QByteArray>
#include <hidapi/hidapi.h>

class KlcDriver {
public:
    KlcDriver();
    ~KlcDriver();

    bool openDevice();
    void closeDevice();
    bool isConnected() const;

    bool sendFeatureReport(const unsigned char *data, size_t length);
    bool sendFeatureReport(const QByteArray &data);

    bool sendOutputReport(const unsigned char *data, size_t length);
    bool sendOutputReport(const QByteArray &data);

private:
    hid_device *m_handle = nullptr;
    mutable std::mutex m_mutex;
    static bool s_hidInitialized;
};

#endif

