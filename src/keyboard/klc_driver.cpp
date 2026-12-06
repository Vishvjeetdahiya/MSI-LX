#include "klc_driver.h"
#include "klc_keymap.h"
#include <QDebug>
#include <thread>
#include <chrono>

bool KlcDriver::s_hidInitialized = false;

KlcDriver::KlcDriver() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!s_hidInitialized) {
        if (hid_init() == 0) {
            s_hidInitialized = true;
        } else {
            qWarning() << "[KlcDriver] hid_init failed";
        }
    }
}

KlcDriver::~KlcDriver() {
    closeDevice();
}

namespace {

hid_device *openKlcControlInterface() {
    hid_device_info *devs = hid_enumerate(KLC::VENDOR_ID, KLC::PRODUCT_ID);
    hid_device *handle = nullptr;
    const char *fallbackPath = nullptr;
    for (hid_device_info *cur = devs; cur != nullptr; cur = cur->next) {
        if (cur->interface_number == 0 || cur->usage_page == 0xFFC0) {
            handle = hid_open_path(cur->path);
            if (handle) {
                break;
            }
        }
        if (!fallbackPath) {
            fallbackPath = cur->path;
        }
    }
    if (!handle && fallbackPath) {
        handle = hid_open_path(fallbackPath);
    }
    if (devs) {
        hid_free_enumeration(devs);
    }
    return handle ? handle : hid_open(KLC::VENDOR_ID, KLC::PRODUCT_ID, nullptr);
}

} // namespace

bool KlcDriver::openDevice() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle) {
        return true;
    }
    m_handle = openKlcControlInterface();
    return m_handle != nullptr;
}

void KlcDriver::closeDevice() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle) {
        hid_close(m_handle);
        m_handle = nullptr;
    }
}

bool KlcDriver::isConnected() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_handle != nullptr;
}

bool KlcDriver::sendFeatureReport(const unsigned char *data, size_t length) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_handle) {
        m_handle = openKlcControlInterface();
        if (!m_handle) return false;
    }

    int res = hid_send_feature_report(m_handle, data, length);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));

    if (res < 0) {
        const wchar_t *err = hid_error(m_handle);
        if (err) {
            qWarning() << "[KlcDriver] send_feature_report error:" << QString::fromWCharArray(err);
        }
        hid_close(m_handle);
        m_handle = nullptr;
        return false;
    }
    return true;
}

bool KlcDriver::sendFeatureReport(const QByteArray &data) {
    return sendFeatureReport(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()));
}

bool KlcDriver::sendOutputReport(const unsigned char *data, size_t length) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_handle) {
        m_handle = openKlcControlInterface();
        if (!m_handle) return false;
    }

    int res = hid_write(m_handle, data, length);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));

    if (res < 0) {
        const wchar_t *err = hid_error(m_handle);
        if (err) {
            qWarning() << "[KlcDriver] sendOutputReport error:" << QString::fromWCharArray(err);
        }
        hid_close(m_handle);
        m_handle = nullptr;
        return false;
    }
    return true;
}

bool KlcDriver::sendOutputReport(const QByteArray &data) {
    return sendOutputReport(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()));
}

