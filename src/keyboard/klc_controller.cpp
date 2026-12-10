#include "klc_controller.h"
#include "keyboard_layout.h"
#include "klc_keymap.h"
#include "klc_protocol.h"
#include "screen_sampler.h"

#include <QDebug>
#include <QProcess>
#include <QDir>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <deque>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <dirent.h>
#include <linux/input.h>
#include <unordered_map>
#include <vector>

namespace {

inline double wrap01(double v) {
    double r = std::fmod(v, 1.0);
    return (r < 0.0) ? (r + 1.0) : r;
}

inline double lin(double c) {
    return std::pow(c / 255.0, 2.2);
}

inline int srgb(double c) {
    return std::clamp(static_cast<int>(std::round(std::pow(c, 1.0 / 2.2) * 255.0)), 0, 255);
}

inline QColor gammaLerp(const QColor &a, const QColor &b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    double r = lin(a.red()) + (lin(b.red()) - lin(a.red())) * t;
    double g = lin(a.green()) + (lin(b.green()) - lin(a.green())) * t;
    double bl = lin(a.blue()) + (lin(b.blue()) - lin(a.blue())) * t;
    return QColor(srgb(r), srgb(g), srgb(bl));
}

inline QColor linearLerp(const QColor &a, const QColor &b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return QColor(
        std::clamp(static_cast<int>(std::round(a.red()   + (b.red()   - a.red())   * t)), 0, 255),
        std::clamp(static_cast<int>(std::round(a.green() + (b.green() - a.green()) * t)), 0, 255),
        std::clamp(static_cast<int>(std::round(a.blue()  + (b.blue()  - a.blue())  * t)), 0, 255)
    );
}

inline QColor scaleBrightness(const QColor &c, int brightness) {
    if (brightness <= 0) return QColor(0, 0, 0);
    if (brightness >= 100) return c;
    double factor = brightness / 100.0;
    return QColor(
        std::clamp(static_cast<int>(c.red() * factor), 0, 255),
        std::clamp(static_cast<int>(c.green() * factor), 0, 255),
        std::clamp(static_cast<int>(c.blue() * factor), 0, 255)
    );
}

constexpr double EXPO_K_IN = 6.0;
constexpr double EXPO_K_OUT = 4.61;

inline double expoRise(double t) {
    return 1.0 - std::exp(-EXPO_K_IN * t);
}

inline double expoDecay(double t) {
    return std::exp(-EXPO_K_OUT * t);
}

enum class KeyPhase {
    Idle = 0,
    FadeIn,
    Held,
    HoldWait,
    FadeOut
};

struct KeyState {
    KeyPhase phase = KeyPhase::Idle;
    double phaseStart = 0.0;
    double releaseTime = 0.0;
    QColor animStartColor;

    void onPress(double now, const QColor &currentColor) {
        animStartColor = currentColor;
        phase = KeyPhase::FadeIn;
        phaseStart = now;
    }

    void onRelease(double now, const QColor &currentColor) {
        if (phase == KeyPhase::FadeIn || phase == KeyPhase::Held) {
            animStartColor = currentColor;
            releaseTime = now;
            phase = KeyPhase::HoldWait;
            phaseStart = now;
        }
    }

    QColor colorAt(double now, const QColor &idleColor, const QColor &activeColor, double fadeInDuration, double fadeOutDuration, double holdDelay) {
        switch (phase) {
        case KeyPhase::Idle:
            return idleColor;
        case KeyPhase::FadeIn: {
            double t = (now - phaseStart) / (fadeInDuration > 0.0 ? fadeInDuration : 0.01);
            double factor = expoRise(std::min(t, 1.0));
            QColor color = gammaLerp(animStartColor, activeColor, factor);
            if (factor >= 0.995) {
                phase = KeyPhase::Held;
                animStartColor = activeColor;
            }
            return color;
        }
        case KeyPhase::Held:
            return activeColor;
        case KeyPhase::HoldWait: {
            if (now - releaseTime >= holdDelay) {
                animStartColor = activeColor;
                phase = KeyPhase::FadeOut;
                phaseStart = now;
            }
            return activeColor;
        }
        case KeyPhase::FadeOut: {
            double t = (now - phaseStart) / (fadeOutDuration > 0.0 ? fadeOutDuration : 0.01);
            double factor = expoDecay(t);
            QColor color = gammaLerp(idleColor, animStartColor, factor);
            if (factor < 0.008) {
                phase = KeyPhase::Idle;
            }
            return color;
        }
        }
        return idleColor;
    }

    bool isIdle() const {
        return phase == KeyPhase::Idle;
    }
};

struct KeyPos2D {
    double x;
    double y;
};

struct RippleWave {
    double x;
    double y;
    double startTime;
};

std::vector<int> openKeyboardFds() {
    std::vector<int> fds;
    DIR *dir = opendir("/dev/input");
    if (!dir) return fds;

    struct dirent *ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (strncmp(ent->d_name, "event", 5) == 0) {
            QString path = QString("/sys/class/input/%1/device/name").arg(ent->d_name);
            QFile file(path);
            if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString name = QString::fromUtf8(file.readLine()).trimmed().toLower();
                if (name.contains("kbd") || name.contains("keyboard") || name.contains("steelseries") || name.contains("ydotool")) {
                    QString devPath = QString("/dev/input/%1").arg(ent->d_name);
                    int fd = open(devPath.toUtf8().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                    if (fd >= 0) {
                        fds.push_back(fd);
                    }
                }
            }
        }
    }
    closedir(dir);
    return fds;
}

struct LayoutPositionTable {
    std::vector<KeyPos2D> positions;
    double aspect = 14.50 / 5.65;
};

LayoutPositionTable buildFinalLayoutPositions() {
    LayoutPositionTable table;
    const KeyboardLayoutPreset layout =
        KeyboardLayoutStore::builtInPreset(KeyboardLayoutStore::defaultPresetName());

    double maxR = 14.50;
    double maxB = 5.65;
    for (const auto &k : layout.keys) {
        maxR = std::max(maxR, k.x + k.unitWidth);
        maxB = std::max(maxB, k.y + k.unitHeight);
    }
    table.aspect = maxR / std::max(1.0, maxB);

    QMap<int, KeyPos2D> codeToPos;
    for (const auto &k : layout.keys) {
        codeToPos.insert(k.msiCode, KeyPos2D{
            (k.x + k.unitWidth * 0.5) / maxR,
            (k.y + k.unitHeight * 0.5) / maxB
        });
    }

    table.positions.resize(KLC::ALL_KEYS.size(), KeyPos2D{0.5, 0.5});
    for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
        if (codeToPos.contains(KLC::ALL_KEYS[i].msi)) {
            table.positions[i] = codeToPos.value(KLC::ALL_KEYS[i].msi);
        }
    }
    return table;
}

QColor fireRamp(double heat) {
    heat = std::clamp(heat, 0.0, 1.0);
    if (heat < 0.35) {
        return linearLerp(QColor(22, 2, 0), QColor(185, 24, 0), heat / 0.35);
    }
    if (heat < 0.65) {
        return linearLerp(QColor(185, 24, 0), QColor(255, 85, 0), (heat - 0.35) / 0.30);
    }
    if (heat < 0.88) {
        return linearLerp(QColor(255, 85, 0), QColor(255, 175, 0), (heat - 0.65) / 0.23);
    }
    return linearLerp(QColor(255, 175, 0), QColor(255, 242, 175), (heat - 0.88) / 0.12);
}

QColor auroraRamp(double t) {
    t = wrap01(t);
    if (t < 0.30) {
        return linearLerp(QColor(12, 28, 92), QColor(0, 255, 136), t / 0.30);
    }
    if (t < 0.58) {
        return linearLerp(QColor(0, 255, 136), QColor(0, 212, 255), (t - 0.30) / 0.28);
    }
    if (t < 0.82) {
        return linearLerp(QColor(0, 212, 255), QColor(184, 41, 255), (t - 0.58) / 0.24);
    }
    return linearLerp(QColor(184, 41, 255), QColor(12, 28, 92), (t - 0.82) / 0.18);
}

std::array<float, 3> enhanceAmbientColor(float r, float g, float b) {
    QColor c = QColor::fromRgbF(
        std::clamp(static_cast<double>(r), 0.0, 1.0),
        std::clamp(static_cast<double>(g), 0.0, 1.0),
        std::clamp(static_cast<double>(b), 0.0, 1.0));
    float h = 0.0f, s = 0.0f, v = 0.0f;
    c.getHsvF(&h, &s, &v);
    if (v < 0.025f) {
        return {0.0f, 0.0f, 0.0f};
    }

    // Smoothly boost colorful regions so screen hues pop on keyboard LEDs without tinting grays.
    double sDouble = static_cast<double>(s);
    if (sDouble > 0.05) {
        const double blend = std::clamp((sDouble - 0.05) / 0.15, 0.0, 1.0);
        const double popped = std::pow(sDouble, 0.45);
        sDouble = sDouble * (1.0 - blend) + popped * blend;
    }

    const QColor boosted = QColor::fromHsvF(
        (h < 0.0f) ? 0.0f : static_cast<double>(h),
        std::clamp(sDouble, 0.0, 1.0),
        std::clamp(static_cast<double>(v), 0.0, 1.0));

    // Convert sRGB screen values to linear LED PWM ratios (fixes yellow/greenish oranges & pale pastels)
    // while keeping mid-brightness scenes visible via a gentle luminance curve.
    constexpr double kLedGamma = 2.25;
    double lr = std::pow(boosted.redF(), kLedGamma);
    double lg = std::pow(boosted.greenF(), kLedGamma);
    double lb = std::pow(boosted.blueF(), kLedGamma);
    const double linPeak = std::max({lr, lg, lb});
    if (linPeak > 1e-6) {
        const double targetPeak = std::pow(static_cast<double>(v), 1.20);
        const double scale = targetPeak / linPeak;
        lr = std::clamp(lr * scale, 0.0, 1.0);
        lg = std::clamp(lg * scale, 0.0, 1.0);
        lb = std::clamp(lb * scale, 0.0, 1.0);
    }

    return {
        static_cast<float>(lr),
        static_cast<float>(lg),
        static_cast<float>(lb)
    };
}

}

KlcWorker::KlcWorker(KlcDriver &driver, QObject *parent)
    : QThread(parent), m_driver(driver) {}

KlcWorker::~KlcWorker() {
    stop();
}

void KlcWorker::setConfig(KeyboardLightingMode mode, const QColor &primary, const QColor &secondary, int brightness, double speed) {
    QMutexLocker locker(&m_configMutex);
    m_mode = mode;
    m_primaryColor = primary;
    m_secondaryColor = secondary;
    m_brightness = brightness;
    m_speed = speed;
}

void KlcWorker::setScreenSampler(ScreenSampler *sampler) {
    QMutexLocker locker(&m_configMutex);
    m_screenSampler = sampler;
}

void KlcWorker::stop() {
    m_running = false;
    wait(1000);
}

void KlcWorker::run() {
    m_running = true;

    std::unordered_map<int, size_t> evdevToKeyIdx;
    for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
        evdevToKeyIdx[KLC::ALL_KEYS[i].evdev] = i;
    }

    int lshiftIdx = -1, lwinIdx = -1, copilotIdx = -1;
    for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
        if (strcmp(KLC::ALL_KEYS[i].name, "left_shift") == 0) lshiftIdx = static_cast<int>(i);
        if (strcmp(KLC::ALL_KEYS[i].name, "windows") == 0) lwinIdx = static_cast<int>(i);
        if (strcmp(KLC::ALL_KEYS[i].name, "copilot") == 0) copilotIdx = static_cast<int>(i);
    }
    if (copilotIdx >= 0 && evdevToKeyIdx.find(97) == evdevToKeyIdx.end()) {
        evdevToKeyIdx[97] = static_cast<size_t>(copilotIdx);
    }

    std::vector<int> fds = openKeyboardFds();
    std::vector<KeyState> keyStates(KLC::ALL_KEYS.size());
    std::vector<QColor> lastColors(KLC::ALL_KEYS.size(), QColor(0, 0, 0));
    std::vector<std::array<float, 3>> ambientSmoothRgb(KLC::ALL_KEYS.size(), {0.0f, 0.0f, 0.0f});
    const LayoutPositionTable layoutTable = buildFinalLayoutPositions();
    const std::vector<KeyPos2D> &keyPositions = layoutTable.positions;
    const double layoutAspect = layoutTable.aspect;

    std::deque<RippleWave> ripples;

    auto startTime = std::chrono::steady_clock::now();
    auto lastFrameTime = startTime;
    double lastBrightnessTime = 0.0;
    double animTime = 0.0;
    double wavePhase = 0.0;
    double vortexPhase = 0.0;
    KeyboardLightingMode prevMode = KeyboardLightingMode::Off;

    while (m_running) {
        KeyboardLightingMode mode;
        QColor primary, secondary;
        int brightness;
        double speed;
        ScreenSampler *screenSampler = nullptr;

        {
            QMutexLocker locker(&m_configMutex);
            mode = m_mode;
            primary = m_primaryColor;
            secondary = m_secondaryColor;
            brightness = m_brightness;
            speed = m_speed;
            screenSampler = m_screenSampler;
        }

        double nowSecLoop = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
        if (mode != prevMode) {
            if (mode == KeyboardLightingMode::ReactiveRipple) {
                ripples.clear();
                ripples.push_back({0.48, 0.52, nowSecLoop});
            } else if (mode == KeyboardLightingMode::Ambient) {
                for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                    ambientSmoothRgb[i] = {
                        static_cast<float>(lastColors[i].redF()),
                        static_cast<float>(lastColors[i].greenF()),
                        static_cast<float>(lastColors[i].blueF())
                    };
                }
            }
            prevMode = mode;
        }

        int pollTimeout = 10;
        if (mode == KeyboardLightingMode::Off || mode == KeyboardLightingMode::Static) {
            pollTimeout = 60;
        } else if (mode == KeyboardLightingMode::Reactive || mode == KeyboardLightingMode::ReactiveRipple) {
            pollTimeout = 8;
        } else {
            pollTimeout = 10;
        }

        if (!fds.empty()) {
            std::vector<pollfd> pfds(fds.size());
            for (size_t i = 0; i < fds.size(); ++i) {
                pfds[i].fd = fds[i];
                pfds[i].events = POLLIN;
                pfds[i].revents = 0;
            }

            int pollRes = poll(pfds.data(), pfds.size(), pollTimeout);
            if (pollRes > 0) {
                for (const auto &pfd : pfds) {
                    if (pfd.revents & POLLIN) {
                        struct input_event ev;
                        while (read(pfd.fd, &ev, sizeof(ev)) == sizeof(ev)) {
                            if (ev.type != EV_KEY || ev.value == 2) continue;

                            double nowSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();

                            if (ev.value == 1) {
                                if (ev.code == 228) {
                                    if (nowSec - lastBrightnessTime > 0.35) {
                                        lastBrightnessTime = nowSec;
                                        emit brightnessCycleRequested();
                                    }
                                } else if (ev.code == 229) {
                                    if (nowSec - lastBrightnessTime > 0.35) {
                                        lastBrightnessTime = nowSec;
                                        emit brightnessStepRequested(-25);
                                    }
                                } else if (ev.code == 230) {
                                    if (nowSec - lastBrightnessTime > 0.35) {
                                        lastBrightnessTime = nowSec;
                                        emit brightnessStepRequested(25);
                                    }
                                }
                            }

                            auto it = evdevToKeyIdx.find(ev.code);
                            if (mode == KeyboardLightingMode::Reactive) {
                                if (ev.code == 193 && ev.value == 1) {
                                    if (lshiftIdx >= 0) keyStates[lshiftIdx].phase = KeyPhase::Idle;
                                    if (lwinIdx >= 0) keyStates[lwinIdx].phase = KeyPhase::Idle;
                                }
                                if (it != evdevToKeyIdx.end()) {
                                    size_t idx = it->second;
                                    if (ev.value == 1) {
                                        keyStates[idx].onPress(nowSec, lastColors[idx]);
                                    } else if (ev.value == 0) {
                                        keyStates[idx].onRelease(nowSec, lastColors[idx]);
                                    }
                                }
                            } else if (mode == KeyboardLightingMode::ReactiveRipple && ev.value == 1) {
                                if (it != evdevToKeyIdx.end()) {
                                    const KeyPos2D &kp = keyPositions[it->second];
                                    ripples.push_back({kp.x, kp.y, nowSec});
                                    while (ripples.size() > 16) {
                                        ripples.pop_front();
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } else {
            msleep(pollTimeout);
        }

        if (mode == KeyboardLightingMode::Off || mode == KeyboardLightingMode::Static) {
            lastFrameTime = std::chrono::steady_clock::now();
            continue;
        }

        auto now = std::chrono::steady_clock::now();
        double dtSec = std::clamp(std::chrono::duration<double>(now - lastFrameTime).count(), 0.001, 0.1);
        double nowSec = std::chrono::duration<double>(now - startTime).count();
        lastFrameTime = now;

        double speedRate = 1.5 / std::max(0.2, speed);
        animTime += dtSec * speedRate;

        if (mode == KeyboardLightingMode::Reactive) {
            QColor idleScaled = scaleBrightness(primary, brightness);
            QColor activeScaled = scaleBrightness(secondary, brightness);

            double fadeInDur = 0.06;
            double fadeOutDur = std::max(0.2, speed);
            double holdDelay = 0.15;

            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                QColor c = keyStates[i].isIdle() ? idleScaled : keyStates[i].colorAt(nowSec, idleScaled, activeScaled, fadeInDur, fadeOutDur, holdDelay);
                lastColors[i] = c;
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, c);
            }

            QByteArray packet = KLC::Protocol::buildDirectPacket(keyColorMap, idleScaled);
            m_driver.sendFeatureReport(packet);
            msleep(10);
        } else if (mode == KeyboardLightingMode::RainbowWave) {
            double period = std::max(0.6, speed * 2.0);
            wavePhase = wrap01(wavePhase + (dtSec / period));

            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                double hue = wrap01(keyPositions[i].x - wavePhase);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(QColor::fromHsvF(hue, 1.0, 1.0), brightness));
            }
            QColor fallbackColor = scaleBrightness(QColor::fromHsvF(wrap01(0.5 - wavePhase), 1.0, 1.0), brightness);
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, fallbackColor));
            msleep(14);
        } else if (mode == KeyboardLightingMode::RainbowVortex) {
            double period = std::max(0.6, speed * 2.0);
            vortexPhase = wrap01(vortexPhase + (dtSec / period));

            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                double dx = (keyPositions[i].x - 0.5) * layoutAspect;
                double dy = keyPositions[i].y - 0.52;
                double angle = std::atan2(dy, dx) / (2.0 * M_PI);
                double dist = std::hypot(dx, dy);
                double hue = wrap01(angle + dist * 0.34 - vortexPhase);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(QColor::fromHsvF(hue, 1.0, 1.0), brightness));
            }
            QColor fallbackColor = scaleBrightness(QColor::fromHsvF(vortexPhase, 1.0, 1.0), brightness);
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, fallbackColor));
            msleep(14);
        } else if (mode == KeyboardLightingMode::ReactiveRipple) {
            while (!ripples.empty() && (nowSec - ripples.front().startTime) > 2.2) {
                ripples.pop_front();
            }

            QColor idleBase = scaleBrightness(gammaLerp(QColor(0, 0, 0), primary, 0.22), brightness);
            QColor ringCore = scaleBrightness(secondary, brightness);
            QColor hotWhite = scaleBrightness(QColor(255, 255, 255), brightness);

            double waveSpeed = 1.85 * speedRate;
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double peak = 0.0;
                for (const auto &rip : ripples) {
                    double age = nowSec - rip.startTime;
                    if (age < 0.0) continue;
                    double radius = age * waveSpeed;
                    double dist = std::hypot((kp.x - rip.x) * layoutAspect, kp.y - rip.y);
                    double ringDelta = std::abs(dist - radius);
                    double ring = std::exp(-(ringDelta * ringDelta) / (2.0 * 0.22 * 0.22));
                    double fade = std::exp(-0.95 * age);
                    double originFlash = (dist < 0.16 && age < 0.22) ? (1.0 - age / 0.22) * 0.8 : 0.0;
                    peak = std::max(peak, std::clamp(ring * fade + originFlash, 0.0, 1.0));
                }

                QColor col = gammaLerp(idleBase, ringCore, peak);
                if (peak > 0.80) {
                    col = gammaLerp(col, hotWhite, (peak - 0.80) / 0.20 * 0.45);
                }
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, col);
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, idleBase));
            msleep(10);
        } else if (mode == KeyboardLightingMode::Firestorm) {
            double upT = animTime * 2.2;
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double n1 = std::sin(kp.x * 11.5 + kp.y * 4.2 + upT * 1.4);
                double n2 = std::sin(kp.x * 19.5 - kp.y * 6.8 + upT * 2.1 + 1.3);
                double n3 = std::cos(kp.x * 7.2 + upT * 0.9 + std::sin(kp.y * 4.8 + upT));
                double flicker = 0.5 + 0.5 * (n1 * 0.45 + n2 * 0.35 + n3 * 0.20);
                double baseHeat = 0.28 + 0.72 * kp.y;
                double heat = std::clamp(baseHeat * (0.48 + 0.64 * flicker) - (1.0 - kp.y) * 0.15, 0.0, 1.0);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(fireRamp(heat), brightness));
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, scaleBrightness(QColor(80, 10, 0), brightness)));
            msleep(16);
        } else if (mode == KeyboardLightingMode::Aurora) {
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double w = std::sin(kp.x * 5.4 + animTime * 0.8 + std::sin(kp.y * 3.1 - animTime * 0.5));
                double ribbon = 0.5 + 0.5 * std::sin(kp.y * 4.3 + kp.x * 2.6 - animTime * 1.1 + w * 1.4);
                double colorPos = 0.5 + 0.5 * std::sin(kp.x * 3.1 - animTime * 0.4 + kp.y * 1.7);
                QColor base = auroraRamp(colorPos * 0.85 + ribbon * 0.25);
                double lum = 0.30 + 0.70 * ribbon;
                QColor scaled(
                    std::clamp(static_cast<int>(base.red() * lum), 0, 255),
                    std::clamp(static_cast<int>(base.green() * lum), 0, 255),
                    std::clamp(static_cast<int>(base.blue() * lum), 0, 255)
                );
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(scaled, brightness));
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, scaleBrightness(QColor(8, 22, 48), brightness)));
            msleep(18);
        } else if (mode == KeyboardLightingMode::Ambient) {
            ScreenSampler::ColorGrid screenGrid{};
            if (screenSampler && screenSampler->sampleGrid(screenGrid)) {
                const double tau = std::clamp(speed * 0.08, 0.015, 0.35);
                const float alpha = static_cast<float>(std::clamp(1.0 - std::exp(-dtSec / tau), 0.0, 1.0));

                QMap<int, QColor> keyColorMap;
                double sumR = 0.0, sumG = 0.0, sumB = 0.0;

                for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                    const auto &kp = keyPositions[i];
                    const auto rawRgb = ScreenSampler::sampleBilinear(screenGrid, kp.x, kp.y);
                    const auto target = enhanceAmbientColor(rawRgb[0], rawRgb[1], rawRgb[2]);

                    for (int ch = 0; ch < 3; ++ch) {
                        ambientSmoothRgb[i][ch] += alpha * (target[ch] - ambientSmoothRgb[i][ch]);
                    }

                    QColor baseCol = QColor::fromRgbF(
                        std::clamp(static_cast<double>(ambientSmoothRgb[i][0]), 0.0, 1.0),
                        std::clamp(static_cast<double>(ambientSmoothRgb[i][1]), 0.0, 1.0),
                        std::clamp(static_cast<double>(ambientSmoothRgb[i][2]), 0.0, 1.0));
                    QColor finalCol = scaleBrightness(baseCol, brightness);
                    lastColors[i] = finalCol;
                    keyColorMap.insert(KLC::ALL_KEYS[i].msi, finalCol);

                    sumR += finalCol.red();
                    sumG += finalCol.green();
                    sumB += finalCol.blue();
                }

                const double invCount = KLC::ALL_KEYS.empty() ? 0.0 : (1.0 / KLC::ALL_KEYS.size());
                QColor fallbackColor(
                    std::clamp(static_cast<int>(std::round(sumR * invCount)), 0, 255),
                    std::clamp(static_cast<int>(std::round(sumG * invCount)), 0, 255),
                    std::clamp(static_cast<int>(std::round(sumB * invCount)), 0, 255));
                m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, fallbackColor));
                msleep(18);
            } else {
                QColor waitingCol = scaleBrightness(QColor(18, 26, 44), brightness);
                QMap<int, QColor> emptyMap;
                m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(emptyMap, waitingCol));
                msleep(40);
            }
        }
    }

    for (int fd : fds) {
        close(fd);
    }
}

KlcController::KlcController(QObject *parent)
    : QObject(parent),
      m_worker(new KlcWorker(m_driver, this)),
      m_screenSampler(new ScreenSampler(this)) {
    m_worker->setScreenSampler(m_screenSampler);
    connect(m_worker, &KlcWorker::brightnessCycleRequested, this, &KlcController::cycleBrightness, Qt::QueuedConnection);
    connect(m_worker, &KlcWorker::brightnessStepRequested, this, &KlcController::stepBrightness, Qt::QueuedConnection);
    connect(m_screenSampler, &ScreenSampler::restoreTokenChanged, this, &KlcController::screenCastRestoreTokenChanged);
    connect(m_screenSampler, &ScreenSampler::statusChanged, this, &KlcController::ambientStatusChanged);
    connect(m_screenSampler, &ScreenSampler::streamFailed, this, &KlcController::ambientFailed);
}

KlcController::~KlcController() {
    if (m_worker) {
        m_worker->stop();
    }
    if (m_screenSampler) {
        m_screenSampler->stop();
    }
    if (!m_firmwareInSync) {
        if (m_mode == KeyboardLightingMode::Off) {
            turnOff();
        } else if (m_mode == KeyboardLightingMode::Static && m_hasCustomProfile) {
            applyCustomProfile(m_customKeyColors, true);
        } else if (m_mode == KeyboardLightingMode::Static) {
            applyStaticFirmware();
        } else if (m_hasLastStatic) {
            if (m_lastStaticWasCustom && !m_lastStaticKeyColors.isEmpty()) {
                applyCustomProfile(m_lastStaticKeyColors, true);
            } else {
                m_primaryColor = m_lastStaticPrimaryColor;
                applyStaticFirmware();
            }
        } else {
            applyStaticFirmware();
        }
    }
}

bool KlcController::initialize() {
    checkAndStopExternalService();
    bool ok = m_driver.openDevice();
    if (ok && m_worker && !m_worker->isRunning()) {
        m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
        m_worker->start();
    }
    return ok;
}

bool KlcController::isConnected() const {
    return m_driver.isConnected();
}

void KlcController::checkAndStopExternalService() {
    const QStringList externalServices = {
        "reactive-rgb.service",
        "kb-reactive.service",
        "kb-passive.service"
    };
    for (const QString &svc : externalServices) {
        QProcess checkProcess;
        checkProcess.start("systemctl", {"--user", "is-active", svc});
        checkProcess.waitForFinished(300);
        QString status = QString::fromUtf8(checkProcess.readAllStandardOutput()).trimmed();
        if (status == "active") {
            qInfo() << "[KlcController] Stopping external" << svc << "to avoid device conflicts...";
            QProcess::execute("systemctl", {"--user", "stop", svc});
        }
    }
}

void KlcController::setLightingMode(KeyboardLightingMode mode) {
    m_mode = mode;
    m_firmwareInSync = false;
    if (mode != KeyboardLightingMode::Static) {
        m_hasCustomProfile = false;
    }
}

void KlcController::setCustomProfile(const QMap<int, QColor> &keyColors) {
    m_hasCustomProfile = !keyColors.isEmpty();
    m_customKeyColors = keyColors;
    m_firmwareInSync = false;
    if (m_hasCustomProfile) {
        m_mode = KeyboardLightingMode::Static;
        m_hasLastStatic = true;
        m_lastStaticWasCustom = true;
        m_lastStaticKeyColors = keyColors;
    }
}

void KlcController::clearCustomProfile() {
    m_hasCustomProfile = false;
    m_customKeyColors.clear();
    m_firmwareInSync = false;
}

void KlcController::setPrimaryColor(const QColor &color) {
    m_primaryColor = color;
    m_firmwareInSync = false;
}

void KlcController::setSecondaryColor(const QColor &color) {
    m_secondaryColor = color;
}

void KlcController::setBrightness(int brightness) {
    m_brightness = std::clamp(brightness, 0, 100);
    m_firmwareInSync = false;
    if (m_worker && m_worker->isRunning()) {
        m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
    }
}

void KlcController::cycleBrightness() {
    int next;
    if (m_mode == KeyboardLightingMode::Off || m_brightness == 0) {
        m_mode = KeyboardLightingMode::Static;
        next = 100;
    } else if (m_brightness >= 85) {
        next = 66;
    } else if (m_brightness >= 50) {
        next = 33;
    } else if (m_brightness >= 15) {
        next = 0;
    } else {
        next = 100;
    }

    setBrightness(next);
    qInfo() << "[KlcController] Brightness cycled to" << next << "%";
    if (m_mode == KeyboardLightingMode::Static && m_hasCustomProfile) {
        applyCustomProfile(m_customKeyColors, true);
    } else if (m_mode == KeyboardLightingMode::Static || m_mode == KeyboardLightingMode::Off) {
        applyStaticFirmware();
        QColor effectiveColor = scaleBrightness(m_primaryColor, m_brightness);
        QMap<int, QColor> emptyMap;
        QByteArray directPkt = KLC::Protocol::buildDirectPacket(emptyMap, effectiveColor);
        m_driver.sendFeatureReport(directPkt);
    }
    emit brightnessChanged(next);
}

void KlcController::stepBrightness(int delta) {
    int next = std::clamp(m_brightness + delta, 0, 100);
    if (m_mode == KeyboardLightingMode::Off && next > 0) {
        m_mode = KeyboardLightingMode::Static;
    }
    setBrightness(next);
    qInfo() << "[KlcController] Brightness cycled to" << next << "%";
    if (m_mode == KeyboardLightingMode::Static && m_hasCustomProfile) {
        applyCustomProfile(m_customKeyColors, true);
    } else if (m_mode == KeyboardLightingMode::Static || m_mode == KeyboardLightingMode::Off) {
        applyStaticFirmware();
        QColor effectiveColor = scaleBrightness(m_primaryColor, m_brightness);
        QMap<int, QColor> emptyMap;
        QByteArray directPkt = KLC::Protocol::buildDirectPacket(emptyMap, effectiveColor);
        m_driver.sendFeatureReport(directPkt);
    }
    emit brightnessChanged(next);
}

void KlcController::setSpeed(double speed) {
    m_speed = std::clamp(speed, 0.1, 5.0);
    if (m_worker && m_worker->isRunning()) {
        m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
    }
}

void KlcController::applyStaticFirmware() {
    QColor effectiveColor = scaleBrightness(m_primaryColor, m_brightness);

    for (const auto &region : KLC::ALL_REGIONS) {
        QByteArray packet = KLC::Protocol::buildFirmwareColorPacket(region.id, region.codes, effectiveColor);
        m_driver.sendFeatureReport(packet);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }

    QByteArray commit = KLC::Protocol::buildCommitPacket();
    m_driver.sendOutputReport(commit);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    m_firmwareInSync = (m_mode == KeyboardLightingMode::Static && !m_hasCustomProfile);
}

void KlcController::turnOff() {
    checkAndStopExternalService();
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
    if (m_screenSampler) {
        m_screenSampler->stop();
    }
    m_mode = KeyboardLightingMode::Off;
    m_hasCustomProfile = false;

    QColor black(0, 0, 0);
    for (const auto &region : KLC::ALL_REGIONS) {
        QByteArray packet = KLC::Protocol::buildFirmwareColorPacket(region.id, region.codes, black);
        m_driver.sendFeatureReport(packet);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    QByteArray commit = KLC::Protocol::buildCommitPacket();
    m_driver.sendOutputReport(commit);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    QMap<int, QColor> emptyMap;
    QByteArray directPkt = KLC::Protocol::buildDirectPacket(emptyMap, black);
    m_driver.sendFeatureReport(directPkt);
    m_firmwareInSync = true;

    if (m_worker) {
        m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
        if (!m_worker->isRunning()) {
            m_worker->start();
        }
    }
}

void KlcController::apply() {
    checkAndStopExternalService();

    if (m_mode == KeyboardLightingMode::Off) {
        turnOff();
        return;
    }

    if (m_mode == KeyboardLightingMode::Static && m_hasCustomProfile) {
        applyCustomProfile(m_customKeyColors, true);
        return;
    }

    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }

    if (m_mode == KeyboardLightingMode::Static) {
        applyStaticFirmware();
        m_hasLastStatic = true;
        m_lastStaticWasCustom = false;
        m_lastStaticPrimaryColor = m_primaryColor;
        QColor effectiveColor = scaleBrightness(m_primaryColor, m_brightness);
        QMap<int, QColor> emptyMap;
        QByteArray directPkt = KLC::Protocol::buildDirectPacket(emptyMap, effectiveColor);
        m_driver.sendFeatureReport(directPkt);
    } else {
        m_firmwareInSync = false;
    }

    m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
    if (m_screenSampler) {
        if (m_mode == KeyboardLightingMode::Ambient) {
            m_screenSampler->start();
        } else {
            m_screenSampler->stop();
        }
    }
    if (!m_worker->isRunning()) {
        m_worker->start();
    }
}

void KlcController::previewCustomProfile(const QMap<int, QColor> &keyColors) {
    checkAndStopExternalService();
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
    if (m_screenSampler) {
        m_screenSampler->stop();
    }
    m_firmwareInSync = false;
    QMap<int, QColor> scaledColors;
    for (auto it = keyColors.constBegin(); it != keyColors.constEnd(); ++it) {
        scaledColors.insert(it.key(), scaleBrightness(it.value(), m_brightness));
    }
    QByteArray directPkt = KLC::Protocol::buildDirectPacket(scaledColors, QColor(0, 0, 0));
    m_driver.sendFeatureReport(directPkt);
}

void KlcController::applyCustomProfile(const QMap<int, QColor> &keyColors, bool persistentFirmware) {
    checkAndStopExternalService();
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
    if (m_screenSampler) {
        m_screenSampler->stop();
    }
    m_mode = KeyboardLightingMode::Static;
    if (persistentFirmware) {
        m_hasCustomProfile = true;
        m_customKeyColors = keyColors;
        m_hasLastStatic = true;
        m_lastStaticWasCustom = true;
        m_lastStaticKeyColors = keyColors;
    }

    QMap<int, QColor> scaledColors;
    for (auto it = keyColors.constBegin(); it != keyColors.constEnd(); ++it) {
        scaledColors.insert(it.key(), scaleBrightness(it.value(), m_brightness));
    }

    if (persistentFirmware) {
        for (const auto &region : KLC::ALL_REGIONS) {
            QByteArray packet = KLC::Protocol::buildFirmwarePerKeyPacket(region.id, region.codes, scaledColors, QColor(0, 0, 0));
            m_driver.sendFeatureReport(packet);
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        QByteArray commit = KLC::Protocol::buildCommitPacket();
        m_driver.sendOutputReport(commit);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        m_firmwareInSync = true;
    } else {
        m_firmwareInSync = false;
    }

    QByteArray directPkt = KLC::Protocol::buildDirectPacket(scaledColors, QColor(0, 0, 0));
    m_driver.sendFeatureReport(directPkt);
}

void KlcController::pauseForSleep() {
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
    if (m_screenSampler) {
        m_screenSampler->stop();
    }
    m_driver.closeDevice();
}

void KlcController::resumeFromSleep() {
    m_driver.openDevice();
    apply();
}

void KlcController::setScreenCastRestoreToken(const QString &token) {
    if (m_screenSampler) {
        m_screenSampler->setRestoreToken(token);
    }
}

QString KlcController::screenCastRestoreToken() const {
    return m_screenSampler ? m_screenSampler->restoreToken() : QString();
}
