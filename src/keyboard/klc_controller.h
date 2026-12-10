#ifndef KLC_CONTROLLER_H
#define KLC_CONTROLLER_H

#include <QObject>
#include <QColor>
#include <QMap>
#include <QThread>
#include <QMutex>
#include <atomic>
#include "klc_driver.h"

class ScreenSampler;

enum class KeyboardLightingMode {
    Static = 0,
    Reactive,
    RainbowWave,
    RainbowVortex,
    ReactiveRipple,
    Firestorm,
    Aurora,
    Off,
    Ambient
};

class KlcWorker : public QThread {
    Q_OBJECT
public:
    explicit KlcWorker(KlcDriver &driver, QObject *parent = nullptr);
    ~KlcWorker() override;

    void setConfig(KeyboardLightingMode mode, const QColor &primary, const QColor &secondary, int brightness, double speed);
    void setScreenSampler(ScreenSampler *sampler);
    void stop();

signals:
    void brightnessCycleRequested();
    void brightnessStepRequested(int delta);

protected:
    void run() override;

private:
    KlcDriver &m_driver;
    std::atomic<bool> m_running{false};
    QMutex m_configMutex;

    KeyboardLightingMode m_mode = KeyboardLightingMode::Static;
    QColor m_primaryColor = QColor(245, 39, 197);
    QColor m_secondaryColor = QColor(237, 163, 255);
    int m_brightness = 100;
    double m_speed = 1.5;
    ScreenSampler *m_screenSampler = nullptr;
    bool m_hasCustomProfile = false;
    bool m_firmwareInSync = false;
    QMap<int, QColor> m_customKeyColors;

    bool m_hasLastStatic = false;
    bool m_lastStaticWasCustom = false;
    QColor m_lastStaticPrimaryColor = QColor(245, 39, 197);
    QMap<int, QColor> m_lastStaticKeyColors;
};

class KlcController : public QObject {
    Q_OBJECT
public:
    explicit KlcController(QObject *parent = nullptr);
    ~KlcController() override;

    bool initialize();
    bool isConnected() const;

    void setLightingMode(KeyboardLightingMode mode);
    KeyboardLightingMode getLightingMode() const { return m_mode; }

    void setPrimaryColor(const QColor &color);
    QColor getPrimaryColor() const { return m_primaryColor; }

    void setSecondaryColor(const QColor &color);
    QColor getSecondaryColor() const { return m_secondaryColor; }

    void setBrightness(int brightness);
    int getBrightness() const { return m_brightness; }

    void setSpeed(double speed);
    double getSpeed() const { return m_speed; }

    void apply();
    void turnOff();

    void applyCustomProfile(const QMap<int, QColor> &keyColors, bool persistentFirmware = true);
    void previewCustomProfile(const QMap<int, QColor> &keyColors);
    void setCustomProfile(const QMap<int, QColor> &keyColors);
    void clearCustomProfile();
    bool hasCustomProfile() const { return m_hasCustomProfile; }

    void checkAndStopExternalService();

    void pauseForSleep();
    void resumeFromSleep();

    void setScreenCastRestoreToken(const QString &token);
    QString screenCastRestoreToken() const;

signals:
    void brightnessChanged(int newBrightness);
    void screenCastRestoreTokenChanged(const QString &token);
    void ambientStatusChanged(const QString &status);
    void ambientFailed(const QString &reason);

public slots:
    void cycleBrightness();
    void stepBrightness(int delta);

private:
    void applyStaticFirmware();

    KlcDriver m_driver;
    KlcWorker *m_worker = nullptr;
    ScreenSampler *m_screenSampler = nullptr;

    KeyboardLightingMode m_mode = KeyboardLightingMode::Static;
    QColor m_primaryColor = QColor(245, 39, 197);
    QColor m_secondaryColor = QColor(237, 163, 255);
    int m_brightness = 100;
    double m_speed = 1.5;
    bool m_hasCustomProfile = false;
    bool m_firmwareInSync = false;
    QMap<int, QColor> m_customKeyColors;

    bool m_hasLastStatic = false;
    bool m_lastStaticWasCustom = false;
    QColor m_lastStaticPrimaryColor = QColor(245, 39, 197);
    QMap<int, QColor> m_lastStaticKeyColors;
};

#endif
