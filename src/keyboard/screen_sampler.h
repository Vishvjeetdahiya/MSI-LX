#ifndef SCREEN_SAMPLER_H
#define SCREEN_SAMPLER_H

#include <QObject>
#include <QImage>
#include <QMutex>
#include <QTimer>
#include <QVariantMap>
#include <array>
#include <atomic>
#include <memory>

class ScreenSampler : public QObject {
    Q_OBJECT
public:
    static constexpr int GridWidth = 16;
    static constexpr int GridHeight = 8;
    static constexpr int GridCells = GridWidth * GridHeight;

    using ColorGrid = std::array<std::array<float, 3>, GridCells>;

    explicit ScreenSampler(QObject *parent = nullptr);
    ~ScreenSampler() override;

    void start();
    void stop();
    bool isActive() const { return m_active.load(); }

    void setRestoreToken(const QString &token);
    QString restoreToken() const;

    // Thread-safe read of the latest downsampled screen RGB grid ([0..1] per channel).
    // Returns false if no frame has been captured yet.
    bool sampleGrid(ColorGrid &outGrid) const;

    // Downsamples an arbitrary QImage into a GridWidth x GridHeight RGB grid [0..1].
    static ColorGrid downsampleImage(const QImage &image);

    // Samples a normalized (x, y) in [0..1]^2 from a ColorGrid using bilinear interpolation.
    static std::array<float, 3> sampleBilinear(const ColorGrid &grid, double normX, double normY);

signals:
    void restoreTokenChanged(const QString &token);
    void statusChanged(const QString &status);
    void streamFailed(const QString &reason);

private slots:
    void onX11Tick();
    void onCreateSessionResponse(uint response, const QVariantMap &results);
    void onSelectSourcesResponse(uint response, const QVariantMap &results);
    void onStartResponse(uint response, const QVariantMap &results);

private:
    void startWaylandPortal();
    void callSelectSources();
    void callStart();
    void openPipeWireRemote(uint nodeId);
    void stopPortalSession();
    void stopPipeWire();
    QString nextToken(const char *prefix);
    QString subscribePortalResponse(const QString &token, const char *slot);
    void unsubscribePendingRequest();
    void publishGrid(const ColorGrid &grid);

    mutable QMutex m_gridMutex;
    ColorGrid m_grid{};
    bool m_hasFrame = false;

    std::atomic<bool> m_active{false};
    QTimer m_x11Timer;

    QString m_restoreToken;
    QString m_sessionHandle;
    QString m_pendingRequestPath;
    const char *m_pendingSlot = nullptr;
    quint64 m_tokenCounter = 0;
    quint64 m_attemptId = 0;
    quint64 m_portalAttemptId = 0;
    bool m_usedRestoreTokenThisAttempt = false;

    struct PipeWireState;
    std::unique_ptr<PipeWireState> m_pw;
};

#endif // SCREEN_SAMPLER_H
