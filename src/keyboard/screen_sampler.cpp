#include "screen_sampler.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDebug>
#include <QGuiApplication>
#include <QMetaObject>
#include <QMutexLocker>
#include <QPixmap>
#include <QScreen>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unistd.h>
#include <sys/mman.h>

#ifdef HAVE_PIPEWIRE
#include <pipewire/pipewire.h>
#include <spa/param/buffers.h>
#include <spa/param/video/format-utils.h>
#include <spa/pod/builder.h>
#endif

namespace {

ScreenSampler::ColorGrid downsampleRawBuffer(
    const uint8_t *base,
    int width,
    int height,
    int stride,
    int bytesPerPixel,
    int rOff,
    int gOff,
    int bOff)
{
    ScreenSampler::ColorGrid grid{};
    if (!base || width <= 0 || height <= 0 || stride < width * bytesPerPixel) {
        return grid;
    }

    constexpr int SamplesX = 8;
    constexpr int SamplesY = 8;

    for (int gy = 0; gy < ScreenSampler::GridHeight; ++gy) {
        const double yStart = (static_cast<double>(gy) / ScreenSampler::GridHeight) * height;
        const double yEnd = (static_cast<double>(gy + 1) / ScreenSampler::GridHeight) * height;

        for (int gx = 0; gx < ScreenSampler::GridWidth; ++gx) {
            const double xStart = (static_cast<double>(gx) / ScreenSampler::GridWidth) * width;
            const double xEnd = (static_cast<double>(gx + 1) / ScreenSampler::GridWidth) * width;

            double sumR = 0.0;
            double sumG = 0.0;
            double sumB = 0.0;
            double sumWeight = 0.0;

            for (int sy = 0; sy < SamplesY; ++sy) {
                const int py = std::clamp(
                    static_cast<int>(yStart + ((sy + 0.5) / SamplesY) * (yEnd - yStart)),
                    0, height - 1);
                const uint8_t *rowPtr = base + static_cast<size_t>(py) * stride;

                for (int sx = 0; sx < SamplesX; ++sx) {
                    const int px = std::clamp(
                        static_cast<int>(xStart + ((sx + 0.5) / SamplesX) * (xEnd - xStart)),
                        0, width - 1);
                    const uint8_t *p = rowPtr + static_cast<size_t>(px) * bytesPerPixel;
                    const double r = p[rOff] / 255.0;
                    const double g = p[gOff] / 255.0;
                    const double b = p[bOff] / 255.0;
                    const double maxC = std::max({r, g, b});
                    const double minC = std::min({r, g, b});
                    const double chroma = maxC - minC;
                    // Favor saturated foreground colors over flat dark/gray backgrounds.
                    const double weight = 0.20 + 2.4 * chroma;
                    sumR += r * weight;
                    sumG += g * weight;
                    sumB += b * weight;
                    sumWeight += weight;
                }
            }

            const double invW = (sumWeight > 0.0) ? (1.0 / sumWeight) : 0.0;
            const size_t idx = static_cast<size_t>(gy) * ScreenSampler::GridWidth + gx;
            grid[idx] = {
                static_cast<float>(std::clamp(sumR * invW, 0.0, 1.0)),
                static_cast<float>(std::clamp(sumG * invW, 0.0, 1.0)),
                static_cast<float>(std::clamp(sumB * invW, 0.0, 1.0))
            };
        }
    }
    return grid;
}

#ifdef HAVE_PIPEWIRE
bool mapSpaFormatOffsets(uint32_t format, int &rOff, int &gOff, int &bOff) {
    switch (format) {
    case SPA_VIDEO_FORMAT_BGRx:
    case SPA_VIDEO_FORMAT_BGRA:
        rOff = 2; gOff = 1; bOff = 0;
        return true;
    case SPA_VIDEO_FORMAT_RGBx:
    case SPA_VIDEO_FORMAT_RGBA:
        rOff = 0; gOff = 1; bOff = 2;
        return true;
    case SPA_VIDEO_FORMAT_xRGB:
    case SPA_VIDEO_FORMAT_ARGB:
        rOff = 1; gOff = 2; bOff = 3;
        return true;
    case SPA_VIDEO_FORMAT_xBGR:
    case SPA_VIDEO_FORMAT_ABGR:
        rOff = 3; gOff = 2; bOff = 1;
        return true;
    default:
        return false;
    }
}

void ensurePipeWireInitialized() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() {
        pw_init(nullptr, nullptr);
    });
}
#endif

QString portalSenderIdentifier() {
    QString name = QDBusConnection::sessionBus().baseService();
    if (name.startsWith(QLatin1Char(':'))) {
        name.remove(0, 1);
    }
    name.replace(QLatin1Char('.'), QLatin1Char('_'));
    return name;
}

} // namespace

struct ScreenSampler::PipeWireState {
#ifdef HAVE_PIPEWIRE
    ScreenSampler *owner = nullptr;
    struct pw_thread_loop *loop = nullptr;
    struct pw_context *context = nullptr;
    struct pw_core *core = nullptr;
    struct pw_stream *stream = nullptr;
    struct spa_hook streamListener{};

    struct spa_video_info videoInfo{};
    bool hasFormat = false;
    int64_t lastSampleNs = 0;
    quint64 attemptId = 0;

    static void onStateChanged(void *userdata, enum pw_stream_state oldState,
                               enum pw_stream_state state, const char *error) {
        Q_UNUSED(oldState);
        auto *self = static_cast<PipeWireState *>(userdata);
        if (!self || !self->owner) return;

        if (state == PW_STREAM_STATE_STREAMING) {
            QMetaObject::invokeMethod(self->owner, [owner = self->owner]() {
                if (owner->isActive()) {
                    emit owner->statusChanged(QObject::tr("Ambient screen sync active (Wayland PipeWire)"));
                }
            }, Qt::QueuedConnection);
        } else if (state == PW_STREAM_STATE_ERROR) {
            const QString errStr = error ? QString::fromUtf8(error) : QObject::tr("PipeWire stream error");
            qWarning() << "[ScreenSampler] PipeWire stream error:" << errStr;
            QMetaObject::invokeMethod(self->owner, [owner = self->owner, errStr]() {
                if (owner->isActive()) {
                    emit owner->streamFailed(errStr);
                }
            }, Qt::QueuedConnection);
        }
    }

    static void onParamChanged(void *userdata, uint32_t id, const struct spa_pod *param) {
        auto *self = static_cast<PipeWireState *>(userdata);
        if (!self || !self->stream || !param || id != SPA_PARAM_Format) {
            return;
        }

        struct spa_video_info info{};
        if (spa_format_video_parse(param, &info) < 0) {
            return;
        }
        if (info.media_type != SPA_MEDIA_TYPE_video || info.media_subtype != SPA_MEDIA_SUBTYPE_raw) {
            return;
        }
        self->videoInfo = info;
        self->hasFormat = true;
        qInfo() << "[ScreenSampler] PipeWire format negotiated:"
                << info.info.raw.format
                << info.info.raw.size.width << "x" << info.info.raw.size.height;

        uint8_t podBuf[256];
        struct spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof(podBuf));
        struct spa_pod_frame objFrame;
        spa_pod_builder_push_object(&b, &objFrame, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers);
        spa_pod_builder_prop(&b, SPA_PARAM_BUFFERS_dataType, 0);
        {
            struct spa_pod_frame cf;
            spa_pod_builder_push_choice(&b, &cf, SPA_CHOICE_Flags, 0);
            spa_pod_builder_int(&b, (1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr));
            spa_pod_builder_pop(&b, &cf);
        }
        const auto *bufParam = static_cast<const struct spa_pod *>(spa_pod_builder_pop(&b, &objFrame));
        pw_stream_update_params(self->stream, &bufParam, 1);
    }

    static void onProcess(void *userdata) {
        auto *self = static_cast<PipeWireState *>(userdata);
        if (!self || !self->stream || !self->owner) return;

        struct pw_buffer *pwBuf = pw_stream_dequeue_buffer(self->stream);
        if (!pwBuf) return;

        auto requeue = [&]() {
            pw_stream_queue_buffer(self->stream, pwBuf);
        };

        if (!self->hasFormat || !pwBuf->buffer || pwBuf->buffer->n_datas == 0) {
            requeue();
            return;
        }

        // Throttle sampling to ~60Hz max to avoid unnecessary CPU load on 144Hz+ displays.
        const int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (nowNs - self->lastSampleNs < 16000000LL) {
            requeue();
            return;
        }

        struct spa_data &d = pwBuf->buffer->datas[0];
        if (!d.chunk || (d.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) || d.chunk->size == 0) {
            requeue();
            return;
        }

        const int w = static_cast<int>(self->videoInfo.info.raw.size.width);
        const int h = static_cast<int>(self->videoInfo.info.raw.size.height);
        int rOff = 2, gOff = 1, bOff = 0;
        if (w <= 0 || h <= 0 || !mapSpaFormatOffsets(self->videoInfo.info.raw.format, rOff, gOff, bOff)) {
            requeue();
            return;
        }

        const int stride = (d.chunk->stride > 0) ? d.chunk->stride : (w * 4);
        const size_t offset = d.chunk->offset;
        const size_t needed = offset + static_cast<size_t>(h - 1) * static_cast<size_t>(stride) + static_cast<size_t>(w) * 4;
        if (stride < w * 4 || needed > d.maxsize) {
            requeue();
            return;
        }

        const uint8_t *mappedPtr = static_cast<const uint8_t *>(d.data);
        void *tempMap = nullptr;
        if (!mappedPtr && d.type == SPA_DATA_MemFd && d.fd >= 0 && d.maxsize > 0) {
            tempMap = ::mmap(nullptr, d.maxsize, PROT_READ, MAP_SHARED, static_cast<int>(d.fd), 0);
            if (tempMap != MAP_FAILED) {
                mappedPtr = static_cast<const uint8_t *>(tempMap);
            } else {
                tempMap = nullptr;
            }
        }

        if (mappedPtr) {
            const ColorGrid grid = downsampleRawBuffer(
                mappedPtr + offset, w, h, stride, 4, rOff, gOff, bOff);
            self->owner->publishGrid(grid);
            self->lastSampleNs = nowNs;
        }

        if (tempMap) {
            ::munmap(tempMap, d.maxsize);
        }

        requeue();
    }
#endif
};

ScreenSampler::ScreenSampler(QObject *parent)
    : QObject(parent) {
    m_x11Timer.setInterval(33);
    connect(&m_x11Timer, &QTimer::timeout, this, &ScreenSampler::onX11Tick);
}

ScreenSampler::~ScreenSampler() {
    stop();
}

void ScreenSampler::setRestoreToken(const QString &token) {
    m_restoreToken = token.trimmed();
}

QString ScreenSampler::restoreToken() const {
    return m_restoreToken;
}

void ScreenSampler::publishGrid(const ColorGrid &grid) {
    QMutexLocker locker(&m_gridMutex);
    m_grid = grid;
    m_hasFrame = true;
}

bool ScreenSampler::sampleGrid(ColorGrid &outGrid) const {
    QMutexLocker locker(&m_gridMutex);
    if (!m_hasFrame) {
        return false;
    }
    outGrid = m_grid;
    return true;
}

ScreenSampler::ColorGrid ScreenSampler::downsampleImage(const QImage &image) {
    if (image.isNull()) {
        return {};
    }
    QImage rgb = (image.format() == QImage::Format_RGB888)
                     ? image
                     : image.convertToFormat(QImage::Format_RGB888);
    if (rgb.isNull()) {
        return {};
    }
    return downsampleRawBuffer(
        rgb.constBits(),
        rgb.width(),
        rgb.height(),
        static_cast<int>(rgb.bytesPerLine()),
        3,
        0, 1, 2);
}

std::array<float, 3> ScreenSampler::sampleBilinear(const ColorGrid &grid, double normX, double normY) {
    const double u = std::clamp(normX, 0.0, 1.0) * (GridWidth - 1);
    const double v = std::clamp(normY, 0.0, 1.0) * (GridHeight - 1);

    const int x0 = std::clamp(static_cast<int>(std::floor(u)), 0, GridWidth - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(v)), 0, GridHeight - 1);
    const int x1 = std::min(x0 + 1, GridWidth - 1);
    const int y1 = std::min(y0 + 1, GridHeight - 1);

    const double tx = u - x0;
    const double ty = v - y0;

    const auto &c00 = grid[static_cast<size_t>(y0) * GridWidth + x0];
    const auto &c10 = grid[static_cast<size_t>(y0) * GridWidth + x1];
    const auto &c01 = grid[static_cast<size_t>(y1) * GridWidth + x0];
    const auto &c11 = grid[static_cast<size_t>(y1) * GridWidth + x1];

    std::array<float, 3> out{};
    for (int ch = 0; ch < 3; ++ch) {
        const double top = c00[ch] + (c10[ch] - c00[ch]) * tx;
        const double bot = c01[ch] + (c11[ch] - c01[ch]) * tx;
        out[ch] = static_cast<float>(std::clamp(top + (bot - top) * ty, 0.0, 1.0));
    }
    return out;
}

void ScreenSampler::start() {
    if (m_active.load()) {
        return;
    }
    ++m_attemptId;
    m_active.store(true);
    {
        QMutexLocker locker(&m_gridMutex);
        m_hasFrame = false;
    }

    const QString platform = QGuiApplication::platformName().toLower();
    if (!platform.contains(QStringLiteral("wayland"))) {
        m_x11Timer.start();
        emit statusChanged(tr("Ambient screen sync active (X11 capture)"));
        return;
    }

#ifdef HAVE_PIPEWIRE
    startWaylandPortal();
#else
    m_active.store(false);
    emit streamFailed(tr("Wayland screen sync requires PipeWire support (not enabled at build time)."));
#endif
}

void ScreenSampler::stop() {
    const bool wasActive = m_active.exchange(false);
    ++m_attemptId;
    m_x11Timer.stop();
    unsubscribePendingRequest();
    stopPipeWire();
    stopPortalSession();
    if (wasActive) {
        QMutexLocker locker(&m_gridMutex);
        m_hasFrame = false;
    }
}

void ScreenSampler::onX11Tick() {
    if (!m_active.load()) return;
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    const QPixmap pix = screen->grabWindow(0);
    if (pix.isNull()) return;

    const QImage scaled = pix.toImage().scaled(
        GridWidth * 4, GridHeight * 4, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    publishGrid(downsampleImage(scaled));
}

QString ScreenSampler::nextToken(const char *prefix) {
    return QStringLiteral("%1_%2").arg(QLatin1String(prefix)).arg(++m_tokenCounter);
}

void ScreenSampler::unsubscribePendingRequest() {
    if (!m_pendingRequestPath.isEmpty() && m_pendingSlot) {
        QDBusConnection::sessionBus().disconnect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            m_pendingRequestPath,
            QStringLiteral("org.freedesktop.portal.Request"),
            QStringLiteral("Response"),
            this,
            m_pendingSlot);
    }
    m_pendingRequestPath.clear();
    m_pendingSlot = nullptr;
}

QString ScreenSampler::subscribePortalResponse(const QString &token, const char *slot) {
    unsubscribePendingRequest();
    const QString sender = portalSenderIdentifier();
    const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        path,
        QStringLiteral("org.freedesktop.portal.Request"),
        QStringLiteral("Response"),
        this,
        slot);
    m_pendingRequestPath = path;
    m_pendingSlot = slot;
    return path;
}

void ScreenSampler::startWaylandPortal() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_active.store(false);
        emit streamFailed(tr("Session D-Bus is unavailable for Wayland ScreenCast."));
        return;
    }

    stopPortalSession();
    m_portalAttemptId = m_attemptId;
    m_usedRestoreTokenThisAttempt = !m_restoreToken.isEmpty();

    emit statusChanged(tr("Requesting Wayland screen-capture session..."));

    const QString reqToken = nextToken("msilx_cs");
    const QString sessToken = nextToken("msilx_sess");
    subscribePortalResponse(reqToken, SLOT(onCreateSessionResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), reqToken);
    options.insert(QStringLiteral("session_handle_token"), sessToken);

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.ScreenCast"),
        QStringLiteral("CreateSession"));
    call << options;

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    const quint64 attemptSnapshot = m_attemptId;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attemptSnapshot](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (!m_active.load() || attemptSnapshot != m_attemptId) return;
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            const QString err = reply.error().message();
            qWarning() << "[ScreenSampler] CreateSession failed:" << err;
            stop();
            emit streamFailed(tr("ScreenCast portal unavailable: %1").arg(err));
        }
    });
}

void ScreenSampler::onCreateSessionResponse(uint response, const QVariantMap &results) {
    unsubscribePendingRequest();
    if (!m_active.load() || m_portalAttemptId != m_attemptId) return;

    if (response != 0) {
        stop();
        emit streamFailed(tr("ScreenCast session creation failed (code %1).").arg(response));
        return;
    }

    const QVariant sessVar = results.value(QStringLiteral("session_handle"));
    m_sessionHandle = sessVar.canConvert<QDBusObjectPath>()
                          ? sessVar.value<QDBusObjectPath>().path()
                          : sessVar.toString();
    if (m_sessionHandle.isEmpty()) {
        stop();
        emit streamFailed(tr("ScreenCast portal did not return a session handle."));
        return;
    }

    callSelectSources();
}

void ScreenSampler::callSelectSources() {
    if (!m_active.load() || m_sessionHandle.isEmpty()) return;

    const QString reqToken = nextToken("msilx_sel");
    subscribePortalResponse(reqToken, SLOT(onSelectSourcesResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), reqToken);
    options.insert(QStringLiteral("types"), static_cast<uint>(1)); // Monitor
    options.insert(QStringLiteral("multiple"), false);
    options.insert(QStringLiteral("cursor_mode"), static_cast<uint>(1)); // Hidden
    options.insert(QStringLiteral("persist_mode"), static_cast<uint>(2)); // Persist until revoked
    if (!m_restoreToken.isEmpty()) {
        options.insert(QStringLiteral("restore_token"), m_restoreToken);
    }

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.ScreenCast"),
        QStringLiteral("SelectSources"));
    call << QVariant::fromValue(QDBusObjectPath(m_sessionHandle)) << options;

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    const quint64 attemptSnapshot = m_attemptId;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attemptSnapshot](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (!m_active.load() || attemptSnapshot != m_attemptId) return;
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            const QString err = reply.error().message();
            stop();
            emit streamFailed(tr("SelectSources failed: %1").arg(err));
        }
    });
}

void ScreenSampler::onSelectSourcesResponse(uint response, const QVariantMap &results) {
    Q_UNUSED(results);
    unsubscribePendingRequest();
    if (!m_active.load() || m_portalAttemptId != m_attemptId) return;

    if (response != 0) {
        stop();
        emit streamFailed(tr("ScreenCast source selection failed (code %1).").arg(response));
        return;
    }

    callStart();
}

void ScreenSampler::callStart() {
    if (!m_active.load() || m_sessionHandle.isEmpty()) return;

    if (m_restoreToken.isEmpty()) {
        emit statusChanged(tr("Waiting for monitor permission dialog..."));
    }

    const QString reqToken = nextToken("msilx_st");
    subscribePortalResponse(reqToken, SLOT(onStartResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), reqToken);

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.ScreenCast"),
        QStringLiteral("Start"));
    call << QVariant::fromValue(QDBusObjectPath(m_sessionHandle)) << QString() << options;

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    const quint64 attemptSnapshot = m_attemptId;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attemptSnapshot](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (!m_active.load() || attemptSnapshot != m_attemptId) return;
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            const QString err = reply.error().message();
            stop();
            emit streamFailed(tr("ScreenCast Start failed: %1").arg(err));
        }
    });
}

void ScreenSampler::onStartResponse(uint response, const QVariantMap &results) {
    unsubscribePendingRequest();
    if (!m_active.load() || m_portalAttemptId != m_attemptId) return;

    if (response != 0) {
        if (response == 2 && m_usedRestoreTokenThisAttempt && !m_restoreToken.isEmpty()) {
            // Saved restore_token may have expired/been revoked; clear and re-prompt once cleanly.
            m_restoreToken.clear();
            emit restoreTokenChanged(QString());
            stopPortalSession();
            startWaylandPortal();
            return;
        }
        stop();
        emit streamFailed(response == 1
                              ? tr("Monitor capture permission was cancelled.")
                              : tr("Monitor capture failed to start (code %1).").arg(response));
        return;
    }

    const QString newToken = results.value(QStringLiteral("restore_token")).toString().trimmed();
    if (!newToken.isEmpty() && newToken != m_restoreToken) {
        m_restoreToken = newToken;
        emit restoreTokenChanged(m_restoreToken);
    }

    uint streamNodeId = 0;
    const QVariant streamsVar = results.value(QStringLiteral("streams"));
    if (streamsVar.canConvert<QDBusArgument>()) {
        const QDBusArgument arg = streamsVar.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::ArrayType) {
            arg.beginArray();
            while (!arg.atEnd()) {
                quint32 nodeId = 0;
                QVariantMap props;
                arg.beginStructure();
                arg >> nodeId >> props;
                arg.endStructure();
                if (streamNodeId == 0 && nodeId != 0) {
                    streamNodeId = nodeId;
                }
            }
            arg.endArray();
        }
    }

    if (streamNodeId == 0) {
        stop();
        emit streamFailed(tr("ScreenCast portal returned no video streams."));
        return;
    }

    openPipeWireRemote(streamNodeId);
}

void ScreenSampler::openPipeWireRemote(uint nodeId) {
#ifndef HAVE_PIPEWIRE
    Q_UNUSED(nodeId);
    stop();
    emit streamFailed(tr("PipeWire support was not compiled."));
#else
    if (!m_active.load() || m_sessionHandle.isEmpty()) return;

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.ScreenCast"),
        QStringLiteral("OpenPipeWireRemote"));
    call << QVariant::fromValue(QDBusObjectPath(m_sessionHandle)) << QVariantMap{};

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    const quint64 attemptSnapshot = m_attemptId;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attemptSnapshot, nodeId](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (!m_active.load() || attemptSnapshot != m_attemptId) return;

        QDBusPendingReply<QDBusUnixFileDescriptor> reply = *w;
        if (reply.isError() || !reply.value().isValid()) {
            stop();
            emit streamFailed(tr("Failed to open PipeWire remote fd."));
            return;
        }

        const int dupFd = ::dup(reply.value().fileDescriptor());
        if (dupFd < 0) {
            stop();
            emit streamFailed(tr("Failed to duplicate PipeWire file descriptor."));
            return;
        }

        stopPipeWire();
        ensurePipeWireInitialized();

        auto pw = std::make_unique<PipeWireState>();
        pw->owner = this;
        pw->attemptId = attemptSnapshot;
        pw->loop = pw_thread_loop_new("msilx-ambient-pw", nullptr);
        if (!pw->loop) {
            ::close(dupFd);
            stop();
            emit streamFailed(tr("Could not allocate PipeWire thread loop."));
            return;
        }

        pw->context = pw_context_new(pw_thread_loop_get_loop(pw->loop), nullptr, 0);
        if (!pw->context) {
            ::close(dupFd);
            pw_thread_loop_destroy(pw->loop);
            stop();
            emit streamFailed(tr("Could not create PipeWire context."));
            return;
        }

        pw->core = pw_context_connect_fd(pw->context, dupFd, nullptr, 0);
        if (!pw->core) {
            ::close(dupFd);
            pw_context_destroy(pw->context);
            pw_thread_loop_destroy(pw->loop);
            stop();
            emit streamFailed(tr("Could not connect PipeWire core."));
            return;
        }

        static const struct pw_stream_events streamEvents = []() {
            struct pw_stream_events ev{};
            ev.version = PW_VERSION_STREAM_EVENTS;
            ev.state_changed = &PipeWireState::onStateChanged;
            ev.param_changed = &PipeWireState::onParamChanged;
            ev.process = &PipeWireState::onProcess;
            return ev;
        }();

        struct pw_properties *props = pw_properties_new(
            PW_KEY_MEDIA_TYPE, "Video",
            PW_KEY_MEDIA_CATEGORY, "Capture",
            PW_KEY_MEDIA_ROLE, "Screen",
            nullptr);

        pw->stream = pw_stream_new(pw->core, "MSI-LX Ambient Capture", props);
        if (!pw->stream) {
            pw_core_disconnect(pw->core);
            pw_context_destroy(pw->context);
            pw_thread_loop_destroy(pw->loop);
            stop();
            emit streamFailed(tr("Could not create PipeWire video stream."));
            return;
        }

        pw_stream_add_listener(pw->stream, &pw->streamListener, &streamEvents, pw.get());

        uint8_t podBuf[1024];
        struct spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof(podBuf));
        struct spa_pod_frame objFrame;
        spa_pod_builder_push_object(&b, &objFrame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_prop(&b, SPA_FORMAT_mediaType, 0);
        spa_pod_builder_id(&b, SPA_MEDIA_TYPE_video);
        spa_pod_builder_prop(&b, SPA_FORMAT_mediaSubtype, 0);
        spa_pod_builder_id(&b, SPA_MEDIA_SUBTYPE_raw);

        spa_pod_builder_prop(&b, SPA_FORMAT_VIDEO_format, 0);
        {
            struct spa_pod_frame cf;
            spa_pod_builder_push_choice(&b, &cf, SPA_CHOICE_Enum, 0);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_BGRx);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_BGRx);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_BGRA);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_RGBx);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_RGBA);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_xRGB);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_ARGB);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_xBGR);
            spa_pod_builder_id(&b, SPA_VIDEO_FORMAT_ABGR);
            spa_pod_builder_pop(&b, &cf);
        }

        spa_pod_builder_prop(&b, SPA_FORMAT_VIDEO_size, 0);
        {
            struct spa_pod_frame cf;
            spa_pod_builder_push_choice(&b, &cf, SPA_CHOICE_Range, 0);
            spa_pod_builder_rectangle(&b, 1920, 1080);
            spa_pod_builder_rectangle(&b, 1, 1);
            spa_pod_builder_rectangle(&b, 8192, 8192);
            spa_pod_builder_pop(&b, &cf);
        }

        spa_pod_builder_prop(&b, SPA_FORMAT_VIDEO_framerate, 0);
        {
            struct spa_pod_frame cf;
            spa_pod_builder_push_choice(&b, &cf, SPA_CHOICE_Range, 0);
            spa_pod_builder_fraction(&b, 30, 1);
            spa_pod_builder_fraction(&b, 0, 1);
            spa_pod_builder_fraction(&b, 60, 1);
            spa_pod_builder_pop(&b, &cf);
        }

        const auto *formatParam = static_cast<const struct spa_pod *>(spa_pod_builder_pop(&b, &objFrame));
        const int res = pw_stream_connect(
            pw->stream,
            PW_DIRECTION_INPUT,
            nodeId,
            static_cast<enum pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS),
            &formatParam,
            1);
        if (res < 0) {
            pw_stream_destroy(pw->stream);
            pw_core_disconnect(pw->core);
            pw_context_destroy(pw->context);
            pw_thread_loop_destroy(pw->loop);
            stop();
            emit streamFailed(tr("Failed to connect PipeWire stream (err %1).").arg(res));
            return;
        }

        if (pw_thread_loop_start(pw->loop) < 0) {
            pw_stream_destroy(pw->stream);
            pw_core_disconnect(pw->core);
            pw_context_destroy(pw->context);
            pw_thread_loop_destroy(pw->loop);
            stop();
            emit streamFailed(tr("Failed to start PipeWire loop thread."));
            return;
        }

        m_pw = std::move(pw);
    });
#endif
}

void ScreenSampler::stopPipeWire() {
#ifdef HAVE_PIPEWIRE
    if (!m_pw) return;
    if (m_pw->loop) {
        pw_thread_loop_lock(m_pw->loop);
        if (m_pw->stream) {
            pw_stream_destroy(m_pw->stream);
            m_pw->stream = nullptr;
        }
        if (m_pw->core) {
            pw_core_disconnect(m_pw->core);
            m_pw->core = nullptr;
        }
        if (m_pw->context) {
            pw_context_destroy(m_pw->context);
            m_pw->context = nullptr;
        }
        pw_thread_loop_unlock(m_pw->loop);
        pw_thread_loop_stop(m_pw->loop);
        pw_thread_loop_destroy(m_pw->loop);
        m_pw->loop = nullptr;
    }
    m_pw.reset();
#endif
}

void ScreenSampler::stopPortalSession() {
    if (m_sessionHandle.isEmpty()) return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        m_sessionHandle,
        QStringLiteral("org.freedesktop.portal.Session"),
        QStringLiteral("Close"));
    QDBusConnection::sessionBus().asyncCall(msg);
    m_sessionHandle.clear();
}
