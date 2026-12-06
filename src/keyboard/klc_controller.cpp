#include "klc_controller.h"
#include "klc_keymap.h"
#include "klc_protocol.h"

#include <QDebug>
#include <QProcess>
#include <QDir>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <deque>
#include <fcntl.h>
#include <random>
#include <unistd.h>
#include <poll.h>
#include <dirent.h>
#include <linux/input.h>
#include <string>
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

struct RainStream {
    double x;
    double y;
    double speedMul;
    double tailLen;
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

KeyPos2D keyNormalizedPos(const char *name) {
    static const std::unordered_map<std::string, KeyPos2D> map = {
        {"esc", {0.5 / 19.0, 0.0}}, {"f1", {1.5 / 19.0, 0.0}}, {"f2", {2.5 / 19.0, 0.0}},
        {"f3", {3.5 / 19.0, 0.0}}, {"f4", {4.5 / 19.0, 0.0}}, {"f5", {5.5 / 19.0, 0.0}},
        {"f6", {6.5 / 19.0, 0.0}}, {"f7", {7.5 / 19.0, 0.0}}, {"f8", {8.5 / 19.0, 0.0}},
        {"f9", {9.5 / 19.0, 0.0}}, {"f10", {10.5 / 19.0, 0.0}}, {"f11", {11.5 / 19.0, 0.0}},
        {"f12", {12.5 / 19.0, 0.0}}, {"prtsc", {13.5 / 19.0, 0.0}}, {"scrlk", {14.5 / 19.0, 0.0}},
        {"del", {15.5 / 19.0, 0.0}}, {"pgup", {16.5 / 19.0, 0.0}}, {"pgdn", {17.5 / 19.0, 0.0}},
        {"power", {18.5 / 19.0, 0.0}},

        {"grave", {0.5 / 15.0, 0.2}}, {"1", {1.5 / 15.0, 0.2}}, {"2", {2.5 / 15.0, 0.2}},
        {"3", {3.5 / 15.0, 0.2}}, {"4", {4.5 / 15.0, 0.2}}, {"5", {5.5 / 15.0, 0.2}},
        {"6", {6.5 / 15.0, 0.2}}, {"7", {7.5 / 15.0, 0.2}}, {"8", {8.5 / 15.0, 0.2}},
        {"9", {9.5 / 15.0, 0.2}}, {"0", {10.5 / 15.0, 0.2}}, {"minus", {11.5 / 15.0, 0.2}},
        {"equal", {12.5 / 15.0, 0.2}}, {"backspace", {14.0 / 15.0, 0.2}},

        {"tab", {0.75 / 15.0, 0.4}}, {"q", {2.0 / 15.0, 0.4}}, {"w", {3.0 / 15.0, 0.4}},
        {"e", {4.0 / 15.0, 0.4}}, {"r", {5.0 / 15.0, 0.4}}, {"t", {6.0 / 15.0, 0.4}},
        {"y", {7.0 / 15.0, 0.4}}, {"u", {8.0 / 15.0, 0.4}}, {"i", {9.0 / 15.0, 0.4}},
        {"o", {10.0 / 15.0, 0.4}}, {"p", {11.0 / 15.0, 0.4}}, {"lbracket", {12.0 / 15.0, 0.4}},
        {"rbracket", {13.0 / 15.0, 0.4}}, {"backslash", {14.25 / 15.0, 0.4}},

        {"caps", {0.875 / 15.0, 0.6}}, {"a", {2.25 / 15.0, 0.6}}, {"s", {3.25 / 15.0, 0.6}},
        {"d", {4.25 / 15.0, 0.6}}, {"f", {5.25 / 15.0, 0.6}}, {"g", {6.25 / 15.0, 0.6}},
        {"h", {7.25 / 15.0, 0.6}}, {"j", {8.25 / 15.0, 0.6}}, {"k", {9.25 / 15.0, 0.6}},
        {"l", {10.25 / 15.0, 0.6}}, {"semicolon", {11.25 / 15.0, 0.6}},
        {"apostrophe", {12.25 / 15.0, 0.6}}, {"enter", {13.875 / 15.0, 0.6}},

        {"lshift", {1.125 / 15.0, 0.8}}, {"102nd", {1.8 / 15.0, 0.8}}, {"z", {2.75 / 15.0, 0.8}},
        {"x", {3.75 / 15.0, 0.8}}, {"c", {4.75 / 15.0, 0.8}}, {"v", {5.75 / 15.0, 0.8}},
        {"b", {6.75 / 15.0, 0.8}}, {"n", {7.75 / 15.0, 0.8}}, {"m", {8.75 / 15.0, 0.8}},
        {"comma", {9.75 / 15.0, 0.8}}, {"period", {10.75 / 15.0, 0.8}}, {"slash", {11.75 / 15.0, 0.8}},
        {"rshift", {13.125 / 15.0, 0.8}}, {"up", {14.5 / 15.0, 0.8}},

        {"lctrl", {0.625 / 15.25, 1.0}}, {"lwin", {1.875 / 15.25, 1.0}},
        {"lalt", {3.125 / 15.25, 1.0}}, {"space", {6.375 / 15.25, 1.0}},
        {"ralt", {9.625 / 15.25, 1.0}}, {"fn", {10.75 / 15.25, 1.0}},
        {"copilot", {11.75 / 15.25, 1.0}}, {"rctrl", {11.75 / 15.25, 1.0}},
        {"left", {12.75 / 15.25, 1.0}}, {"down", {13.75 / 15.25, 1.0}},
        {"right", {14.75 / 15.25, 1.0}}
    };
    auto it = map.find(name);
    return (it != map.end()) ? it->second : KeyPos2D{0.5, 0.5};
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

    int lshiftIdx = -1, lwinIdx = -1;
    for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
        if (strcmp(KLC::ALL_KEYS[i].name, "lshift") == 0) lshiftIdx = static_cast<int>(i);
        if (strcmp(KLC::ALL_KEYS[i].name, "lwin") == 0) lwinIdx = static_cast<int>(i);
    }

    std::vector<int> fds = openKeyboardFds();
    std::vector<KeyState> keyStates(KLC::ALL_KEYS.size());
    std::vector<QColor> lastColors(KLC::ALL_KEYS.size(), QColor(0, 0, 0));
    std::vector<KeyPos2D> keyPositions(KLC::ALL_KEYS.size());
    for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
        keyPositions[i] = keyNormalizedPos(KLC::ALL_KEYS[i].name);
    }

    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<double> rand01(0.0, 1.0);
    std::uniform_int_distribution<size_t> randKeyIdx(0, KLC::ALL_KEYS.size() - 1);

    std::deque<RippleWave> ripples;
    std::vector<double> starEnergy(KLC::ALL_KEYS.size(), 0.0);
    std::vector<double> starHue(KLC::ALL_KEYS.size(), 0.0);
    std::vector<RainStream> rainStreams(18);
    for (size_t s = 0; s < rainStreams.size(); ++s) {
        rainStreams[s].x = (static_cast<double>(s) + 0.5) / static_cast<double>(rainStreams.size());
        rainStreams[s].y = -rand01(rng) * 1.4;
        rainStreams[s].speedMul = 0.65 + 0.85 * rand01(rng);
        rainStreams[s].tailLen = 0.35 + 0.45 * rand01(rng);
    }

    auto startTime = std::chrono::steady_clock::now();
    auto lastFrameTime = startTime;
    double lastBrightnessTime = 0.0;
    double animTime = 0.0;
    double wavePhase = 0.0;
    double vortexPhase = 0.0;
    double starSpawnAccum = 0.0;
    KeyboardLightingMode prevMode = KeyboardLightingMode::Off;

    while (m_running) {
        KeyboardLightingMode mode;
        QColor primary, secondary;
        int brightness;
        double speed;

        {
            QMutexLocker locker(&m_configMutex);
            mode = m_mode;
            primary = m_primaryColor;
            secondary = m_secondaryColor;
            brightness = m_brightness;
            speed = m_speed;
        }

        double nowSecLoop = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
        if (mode != prevMode) {
            if (mode == KeyboardLightingMode::ReactiveRipple) {
                ripples.clear();
                ripples.push_back({0.5, 0.5, nowSecLoop});
            } else if (mode == KeyboardLightingMode::Starlight) {
                std::fill(starEnergy.begin(), starEnergy.end(), 0.0);
                for (int k = 0; k < 8; ++k) {
                    size_t idx = randKeyIdx(rng);
                    starEnergy[idx] = 0.4 + 0.6 * rand01(rng);
                    starHue[idx] = rand01(rng);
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
                            } else if (mode == KeyboardLightingMode::Starlight && ev.value == 1) {
                                if (it != evdevToKeyIdx.end()) {
                                    size_t idx = it->second;
                                    starEnergy[idx] = 1.0;
                                    starHue[idx] = rand01(rng);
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
                double dx = (keyPositions[i].x - 0.5) * 2.2;
                double dy = keyPositions[i].y - 0.5;
                double angle = std::atan2(dy, dx) / (2.0 * M_PI);
                double dist = std::hypot(dx, dy);
                double hue = wrap01(angle + dist * 0.38 - vortexPhase);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(QColor::fromHsvF(hue, 1.0, 1.0), brightness));
            }
            QColor fallbackColor = scaleBrightness(QColor::fromHsvF(vortexPhase, 1.0, 1.0), brightness);
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, fallbackColor));
            msleep(14);
        } else if (mode == KeyboardLightingMode::PlasmaSwirl) {
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &p = keyPositions[i];
                double v1 = std::sin(p.x * 6.5 + animTime * 1.4);
                double v2 = std::sin(p.y * 5.2 - animTime * 1.7);
                double v3 = std::sin((p.x * 4.5 + p.y * 3.5) + animTime * 1.1);
                double r = std::hypot((p.x - 0.5) * 2.0, p.y - 0.5);
                double v4 = std::sin(r * 7.0 - animTime * 2.0);
                double mix = (v1 + v2 + v3 + v4) * 0.25;
                double hue = wrap01(mix * 0.70 + animTime * 0.08);
                double val = std::clamp(0.72 + 0.28 * std::cos(mix * M_PI), 0.35, 1.0);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(QColor::fromHsvF(hue, 1.0, val), brightness));
            }
            QColor fallbackColor = scaleBrightness(QColor::fromHsvF(wrap01(animTime * 0.08), 1.0, 0.75), brightness);
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, fallbackColor));
            msleep(16);
        } else if (mode == KeyboardLightingMode::ReactiveRipple) {
            while (!ripples.empty() && (nowSec - ripples.front().startTime) > 2.2) {
                ripples.pop_front();
            }

            QColor idleBase = scaleBrightness(gammaLerp(QColor(0, 0, 0), primary, 0.22), brightness);
            QColor ringCore = scaleBrightness(secondary, brightness);
            QColor hotWhite = scaleBrightness(QColor(255, 255, 255), brightness);

            double waveSpeed = 1.75 * speedRate;
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double peak = 0.0;
                for (const auto &rip : ripples) {
                    double age = nowSec - rip.startTime;
                    if (age < 0.0) continue;
                    double radius = age * waveSpeed;
                    double dist = std::hypot((kp.x - rip.x) * 2.4, kp.y - rip.y);
                    double ringDelta = std::abs(dist - radius);
                    double ring = std::exp(-(ringDelta * ringDelta) / (2.0 * 0.20 * 0.20));
                    double fade = std::exp(-0.95 * age);
                    double originFlash = (dist < 0.14 && age < 0.22) ? (1.0 - age / 0.22) * 0.8 : 0.0;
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
                double n1 = std::sin(kp.x * 11.0 + kp.y * 4.5 + upT * 1.4);
                double n2 = std::sin(kp.x * 19.0 - kp.y * 7.0 + upT * 2.1 + 1.3);
                double n3 = std::cos(kp.x * 7.0 + upT * 0.9 + std::sin(kp.y * 5.0 + upT));
                double flicker = 0.5 + 0.5 * (n1 * 0.45 + n2 * 0.35 + n3 * 0.20);
                double baseHeat = 0.32 + 0.68 * kp.y;
                double heat = std::clamp(baseHeat * (0.48 + 0.64 * flicker) - (1.0 - kp.y) * 0.16, 0.0, 1.0);
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, scaleBrightness(fireRamp(heat), brightness));
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, scaleBrightness(QColor(80, 10, 0), brightness)));
            msleep(16);
        } else if (mode == KeyboardLightingMode::MatrixRain) {
            double baseDropVel = 0.72 * speedRate;
            for (auto &st : rainStreams) {
                st.y += dtSec * baseDropVel * st.speedMul;
                if (st.y - st.tailLen > 1.15) {
                    st.y = -0.1 - rand01(rng) * 0.8;
                    st.speedMul = 0.65 + 0.85 * rand01(rng);
                    st.tailLen = 0.35 + 0.45 * rand01(rng);
                }
            }

            QColor bgColor = scaleBrightness(QColor(2, 14, 5), brightness);
            QColor trailGreen = scaleBrightness(QColor(0, 255, 85), brightness);
            QColor headWhite = scaleBrightness(QColor(210, 255, 228), brightness);

            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double bestIntensity = 0.0;
                double bestDistBelowHead = 10.0;

                for (const auto &st : rainStreams) {
                    double dx = std::abs(kp.x - st.x);
                    if (dx > 0.044) continue;
                    double deltaY = st.y - kp.y;
                    if (deltaY >= -0.05 && deltaY <= st.tailLen) {
                        double horizWeight = 1.0 - (dx / 0.044) * 0.35;
                        double longitudinal = (deltaY < 0.0)
                            ? (1.0 + deltaY / 0.05)
                            : std::exp(-3.2 * (deltaY / st.tailLen));
                        double inten = horizWeight * longitudinal;
                        if (inten > bestIntensity) {
                            bestIntensity = inten;
                            bestDistBelowHead = std::max(0.0, deltaY);
                        }
                    }
                }

                QColor c = linearLerp(bgColor, trailGreen, bestIntensity);
                if (bestIntensity > 0.68 && bestDistBelowHead < 0.14) {
                    c = linearLerp(c, headWhite, (bestIntensity - 0.68) / 0.32);
                }
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, c);
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, bgColor));
            msleep(16);
        } else if (mode == KeyboardLightingMode::Aurora) {
            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                const auto &kp = keyPositions[i];
                double w = std::sin(kp.x * 5.0 + animTime * 0.8 + std::sin(kp.y * 3.0 - animTime * 0.5));
                double ribbon = 0.5 + 0.5 * std::sin(kp.y * 4.2 + kp.x * 2.5 - animTime * 1.1 + w * 1.4);
                double colorPos = 0.5 + 0.5 * std::sin(kp.x * 3.0 - animTime * 0.4 + kp.y * 1.6);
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
        } else if (mode == KeyboardLightingMode::Starlight) {
            double spawnRate = 11.0 * speedRate;
            starSpawnAccum += dtSec * spawnRate;
            while (starSpawnAccum >= 1.0) {
                starSpawnAccum -= 1.0;
                size_t idx = randKeyIdx(rng);
                starEnergy[idx] = 0.85 + 0.15 * rand01(rng);
                starHue[idx] = rand01(rng);
            }

            double decay = std::exp(-2.1 * speedRate * dtSec);
            double bgHue = wrap01(animTime * 0.03);
            QColor bgNebula = scaleBrightness(QColor::fromHsvF(bgHue, 0.85, 0.14), brightness);
            QColor hotWhite = scaleBrightness(QColor(255, 255, 255), brightness);

            QMap<int, QColor> keyColorMap;
            for (size_t i = 0; i < KLC::ALL_KEYS.size(); ++i) {
                starEnergy[i] *= decay;
                if (starEnergy[i] < 0.01) starEnergy[i] = 0.0;

                QColor starCol = scaleBrightness(QColor::fromHsvF(starHue[i], 0.90, 1.0), brightness);
                QColor c = gammaLerp(bgNebula, starCol, starEnergy[i]);
                if (starEnergy[i] > 0.78) {
                    c = gammaLerp(c, hotWhite, (starEnergy[i] - 0.78) / 0.22 * 0.65);
                }
                keyColorMap.insert(KLC::ALL_KEYS[i].msi, c);
            }
            m_driver.sendFeatureReport(KLC::Protocol::buildDirectPacket(keyColorMap, bgNebula));
            msleep(16);
        }
    }

    for (int fd : fds) {
        close(fd);
    }
}

KlcController::KlcController(QObject *parent)
    : QObject(parent), m_worker(new KlcWorker(m_driver, this)) {
    connect(m_worker, &KlcWorker::brightnessCycleRequested, this, &KlcController::cycleBrightness, Qt::QueuedConnection);
    connect(m_worker, &KlcWorker::brightnessStepRequested, this, &KlcController::stepBrightness, Qt::QueuedConnection);
}

KlcController::~KlcController() {
    if (m_worker) {
        m_worker->stop();
    }
    if (m_mode == KeyboardLightingMode::Off) {
        turnOff();
    } else {
        applyStaticFirmware();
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
    if (mode != KeyboardLightingMode::Static) {
        m_hasCustomProfile = false;
    }
}

void KlcController::setCustomProfile(const QMap<int, QColor> &keyColors) {
    m_hasCustomProfile = !keyColors.isEmpty();
    m_customKeyColors = keyColors;
    if (m_hasCustomProfile) {
        m_mode = KeyboardLightingMode::Static;
    }
}

void KlcController::clearCustomProfile() {
    m_hasCustomProfile = false;
    m_customKeyColors.clear();
}

void KlcController::setPrimaryColor(const QColor &color) {
    m_primaryColor = color;
}

void KlcController::setSecondaryColor(const QColor &color) {
    m_secondaryColor = color;
}

void KlcController::setBrightness(int brightness) {
    m_brightness = std::clamp(brightness, 0, 100);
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
}

void KlcController::turnOff() {
    checkAndStopExternalService();
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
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

    applyStaticFirmware();

    if (m_mode == KeyboardLightingMode::Static) {
        QColor effectiveColor = scaleBrightness(m_primaryColor, m_brightness);
        QMap<int, QColor> emptyMap;
        QByteArray directPkt = KLC::Protocol::buildDirectPacket(emptyMap, effectiveColor);
        m_driver.sendFeatureReport(directPkt);
    }

    m_worker->setConfig(m_mode, m_primaryColor, m_secondaryColor, m_brightness, m_speed);
    if (!m_worker->isRunning()) {
        m_worker->start();
    }
}

void KlcController::previewCustomProfile(const QMap<int, QColor> &keyColors) {
    checkAndStopExternalService();
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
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
    m_mode = KeyboardLightingMode::Static;
    if (persistentFirmware) {
        m_hasCustomProfile = true;
        m_customKeyColors = keyColors;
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
    }

    QByteArray directPkt = KLC::Protocol::buildDirectPacket(scaledColors, QColor(0, 0, 0));
    m_driver.sendFeatureReport(directPkt);
}

void KlcController::pauseForSleep() {
    if (m_worker && m_worker->isRunning()) {
        m_worker->stop();
    }
    m_driver.closeDevice();
}

void KlcController::resumeFromSleep() {
    m_driver.openDevice();
    apply();
}
