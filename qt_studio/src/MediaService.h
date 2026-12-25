#pragma once
#if defined(LULL_HAS_QT_DBUS)
#include <QtDBus/QDBusConnection>
#endif
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QQuickImageProvider>
#include <QTimer>
#include <QVariantMap>
#include <memory>

struct ArtworkStore;
class MediaService;
class MediaPlayer : public QObject {
    Q_OBJECT
public:
    MediaPlayer(QString name, MediaService *parent);
    QString serviceName, identity, playbackStatus, title, artist, album, artUrl, trackId;
    qint64 lengthUs = 0, positionUs = 0, positionUpdatedMs = 0, lastActiveMs = 0;
    double rate = 1;
    bool canControl = false, canPlay = false, canPause = false, canGoNext = false,
         canGoPrevious = false, canSeek = false;
    qint64 position() const;
    void checkPosition();
    void command(QString method, QVariantList args = {});
private slots:
    void properties(QString interface, QVariantMap changed, QStringList invalid);
    void seeked(qlonglong pos);
private:
    void refresh();
    void apply(const QVariantMap &values);
    MediaService *media;
    quint64 revision = 0;
};

class MediaService : public QObject {
    Q_OBJECT
public:
    explicit MediaService(QObject *parent);
    QQuickImageProvider *createImageProvider();
#if defined(LULL_HAS_QT_DBUS)
    bool available() const { return bus.isConnected(); }
#else
    bool available() const { return false; }
#endif
    MediaPlayer *active = nullptr;
    QString artwork;
    QColor accent = QColor("#b7b5ac");
    void selectPlayer();
    void playPause();
    void next();
    void previous();
    void seekFraction(double fraction);
#if defined(LULL_HAS_QT_DBUS)
    QDBusConnection bus = QDBusConnection::sessionBus();
#endif
    QElapsedTimer clock;
signals:
    void changed();
    void progressChanged();
private slots:
    void ownerChanged(QString name, QString oldOwner, QString newOwner);
private:
    void add(QString name);
    void loadArtwork(QString uri);
    QMap<QString, MediaPlayer *> players;
    QSet<QString> discoveryChanges;
    bool discovering = true;
    QTimer progressTimer, driftTimer;
    QNetworkAccessManager network;
    std::shared_ptr<ArtworkStore> store;
    QString artSource;
    quint64 artGeneration = 0;
};
