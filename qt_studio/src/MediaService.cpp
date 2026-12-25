#include "MediaService.h"
#include "LullCanvasItem.h"
#if defined(LULL_HAS_QT_DBUS)
#include <QtDBus>
#include <QtConcurrent>
#include <QNetworkReply>
#include <QCache>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>
#include <climits>

namespace {
const QString path = "/org/mpris/MediaPlayer2";
const QString root = "org.mpris.MediaPlayer2";
const QString player = root + ".Player";
const QString props = "org.freedesktop.DBus.Properties";
QDBusMessage call(QString name, QString interface, QString method, QVariantList args) {
    auto msg = QDBusMessage::createMethodCall(name, path, interface, method);
    msg.setArguments(args);
    return msg;
}
template<class T, class F>
void query(QObject *context, QDBusConnection bus, QDBusMessage msg, F done) {
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(msg), context);
    QObject::connect(watch, &QDBusPendingCallWatcher::finished, context, [watch, done] {
        QDBusPendingReply<T> reply = *watch;
        watch->deleteLater();
        if (!reply.isError()) done(reply.value());
    });
}
struct Cover { QImage image; QColor color; };
constexpr int cap = 16 * 1024 * 1024;
}
struct ArtworkStore {
    QMutex mutex;
    quint64 generation = 0;
    Cover current;
    QCache<QString, Cover> cache{24};
};
class ArtworkImageProvider : public QQuickImageProvider {
    std::shared_ptr<ArtworkStore> store;
public:
    explicit ArtworkImageProvider(std::shared_ptr<ArtworkStore> s)
        : QQuickImageProvider(Image), store(std::move(s)) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &) override {
        QMutexLocker lock(&store->mutex);
        QImage image = id.toULongLong() == store->generation ? store->current.image : QImage();
        if (size) *size = image.size();
        return image;
    }
};
QQuickImageProvider *MediaService::createImageProvider() { return new ArtworkImageProvider(store); }

MediaPlayer::MediaPlayer(QString name, MediaService *parent)
    : QObject(parent), serviceName(name), media(parent) {
    identity = name.mid(root.size()+1).section('.',0,0);
    if (!identity.isEmpty()) identity[0] = identity[0].toUpper();
    media->bus.connect(name,path,props,"PropertiesChanged",this,SLOT(properties(QString,QVariantMap,QStringList)));
    media->bus.connect(name,path,player,"Seeked",this,SLOT(seeked(qlonglong)));
    query<QDBusVariant>(this,media->bus,call(name,props,"Get",{root,"Identity"}),[this](auto value){
        QString friendly = value.variant().toString();
        if (!friendly.isEmpty()) identity = friendly;
        media->selectPlayer();
    });
    refresh();
}
void MediaPlayer::refresh() {
    auto version = revision;
    query<QVariantMap>(this,media->bus,call(serviceName,props,"GetAll",{player}),[this,version](auto values){
        if (revision != version) { refresh(); return; }
        apply(values);
    });
}
qint64 MediaPlayer::position() const {
    qint64 pos = positionUs;
    if (playbackStatus == "Playing") pos += (media->clock.elapsed()-positionUpdatedMs)*1000*rate;
    return qBound<qint64>(0,pos,lengthUs > 0 ? lengthUs : INT64_MAX);
}
void MediaPlayer::seeked(qlonglong pos) {
    ++revision;
    positionUs = pos;
    positionUpdatedMs = media->clock.elapsed();
    if (media->active == this) emit media->progressChanged();
}
void MediaPlayer::properties(QString interface,QVariantMap changed,QStringList invalid) {
    if (interface != player) return;
    ++revision;
    apply(changed);
    if (!invalid.isEmpty()) refresh();
}
void MediaPlayer::apply(const QVariantMap &v) {
    positionUs = position();
    positionUpdatedMs = media->clock.elapsed();
    if (v.contains("Metadata")) {
        auto m = qdbus_cast<QVariantMap>(v.value("Metadata"));
        title = m.value("xesam:title").toString();
        auto artists = m.value("xesam:artist").toStringList();
        if (artists.isEmpty()) artists = m.value("xesam:albumArtist").toStringList();
        artist = artists.join(", ");
        album = m.value("xesam:album").toString();
        artUrl = m.value("mpris:artUrl").toString();
        QString id = m.value("mpris:trackid").value<QDBusObjectPath>().path();
        if (id != trackId) positionUs = 0;
        trackId = id;
        lengthUs = m.value("mpris:length").toLongLong();
    }
    playbackStatus = v.value("PlaybackStatus",playbackStatus).toString();
    rate = v.value("Rate",rate).toDouble();
    positionUs = v.value("Position",positionUs).toLongLong();
    canControl = v.value("CanControl",canControl).toBool();
    canPlay = v.value("CanPlay",canPlay).toBool();
    canPause = v.value("CanPause",canPause).toBool();
    canGoNext = v.value("CanGoNext",canGoNext).toBool();
    canGoPrevious = v.value("CanGoPrevious",canGoPrevious).toBool();
    canSeek = v.value("CanSeek",canSeek).toBool();
    if (v.contains("Metadata") || v.contains("PlaybackStatus")) lastActiveMs = positionUpdatedMs;
    media->selectPlayer();
}
void MediaPlayer::checkPosition() {
    auto version = revision;
    query<QDBusVariant>(this,media->bus,call(serviceName,props,"Get",{player,"Position"}),[this,version](auto value){
        if (version == revision) seeked(value.variant().toLongLong());
    });
}
void MediaPlayer::command(QString method,QVariantList args) {
    media->bus.asyncCall(call(serviceName,player,method,args));
}
MediaService::MediaService(QObject *parent) : QObject(parent), store(std::make_shared<ArtworkStore>()) {
    clock.start();
    connect(&progressTimer,&QTimer::timeout,this,&MediaService::progressChanged);
    connect(&driftTimer,&QTimer::timeout,this,[this]{ if (active) active->checkPosition(); });
    bus.connect("org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","NameOwnerChanged",
                this,SLOT(ownerChanged(QString,QString,QString)));
    auto list = QDBusMessage::createMethodCall("org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","ListNames");
    query<QStringList>(this,bus,list,[this](auto names){
        for (const auto &name : names) if (!discoveryChanges.contains(name)) add(name);
        discovering = false;
        discoveryChanges.clear();
    });
}
void MediaService::add(QString name) {
    if (name.startsWith(root+".") && !players.contains(name)) players.insert(name,new MediaPlayer(name,this));
}
void MediaService::ownerChanged(QString name,QString,QString owner) {
    if (!name.startsWith(root+".")) return;
    if (discovering) discoveryChanges.insert(name);
    delete players.take(name);
    if (!owner.isEmpty()) add(name);
    selectPlayer();
}
void MediaService::selectPlayer() {
    active = nullptr;
    int best = 0;
    for (auto *p : std::as_const(players)) {
        if (players.size()>1 && p->serviceName == root+".playerctld") continue;
        int rank = p->playbackStatus=="Playing" ? 2 : int(p->playbackStatus=="Paused" && !p->title.isEmpty());
        if (rank && (rank>best || (rank==best && p->lastActiveMs>active->lastActiveMs))) {
            best = rank;
            active = p;
        }
    }
    if (best==2 && active->lengthUs>0) {
        if (!progressTimer.isActive()) progressTimer.start(250);
        if (!driftTimer.isActive()) driftTimer.start(4000);
    } else { progressTimer.stop(); driftTimer.stop(); }
    loadArtwork(active ? active->artUrl : QString());
    emit changed();
    emit progressChanged();
}
void MediaService::playPause() {
    if (!active || !active->canControl) return;
    bool playing = active->playbackStatus=="Playing";
    if (playing ? active->canPause : active->canPlay) active->command(playing ? "Pause" : "Play");
}
void MediaService::next() { if (active && active->canControl && active->canGoNext) active->command("Next"); }
void MediaService::previous() { if (active && active->canControl && active->canGoPrevious) active->command("Previous"); }
void MediaService::seekFraction(double f) {
    if (!active || !active->canControl || !active->canSeek || active->trackId.isEmpty() || active->lengthUs<=0 || !std::isfinite(f)) return;
    active->command("SetPosition",{QVariant::fromValue(QDBusObjectPath(active->trackId)),qint64(qBound(0.,f,1.)*active->lengthUs)});
}

static Cover decodeCover(const QString &uri, QByteArray bytes) {
    if (bytes.isEmpty()) {
        if (uri.startsWith("data:image/",Qt::CaseInsensitive)) {
            auto comma = uri.indexOf(',');
            if (comma < 0 || !uri.left(comma).endsWith(";base64",Qt::CaseInsensitive)
                || uri.size()-comma-1 > 4*((cap+2)/3)) return {};
            bytes = QByteArray::fromBase64(uri.mid(comma+1).toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        } else {
            QString path = uri.startsWith('/') ? uri : QUrl(uri).toLocalFile();
            QFile file(path);
            if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) return {};
            bytes = file.read(cap+1);
        }
    }
    if (bytes.size()>cap) return {};
    QImage source = QImage::fromData(bytes);
    if (source.isNull()) return {};
    int side = qMin(source.width(),source.height());
    Cover cover;
    cover.image = source.copy((source.width()-side)/2,(source.height()-side)/2,side,side)
        .scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    double red=0, green=0, blue=0, weight=0;
    for (int y=0;y<256;y+=4) for (int x=0;x<256;x+=4) {
        auto c = cover.image.pixelColor(x,y);
        double w = (0.1+c.hslSaturationF())*c.alphaF();
        red+=c.redF()*w; green+=c.greenF()*w; blue+=c.blueF()*w; weight+=w;
    }
    QColor c = weight ? QColor::fromRgbF(red/weight,green/weight,blue/weight) : QColor(Qt::gray);
    cover.color = QColor::fromHslF(qMax(0.f,c.hslHueF()),qBound(.35f,c.hslSaturationF(),.75f),qBound(.55f,c.lightnessF(),.72f));
    return cover;
}
void MediaService::loadArtwork(QString uri) {
    if (uri == artSource) return;
    artSource = uri;
    auto generation = ++artGeneration;
    artwork.clear();
    accent = QColor("#b7b5ac");
    Cover cached;
    {
        QMutexLocker lock(&store->mutex);
        LullCanvasItem::setStudioArtRevision(0);
        store->generation = generation;
        store->current = {};
        if (auto *hit = store->cache.object(uri)) cached = *hit;
    }
    auto publish = [this,generation,uri](Cover cover) {
        if (artGeneration != generation || cover.image.isNull()) return;
        {
            QMutexLocker lock(&store->mutex);
            store->current = cover;
            store->cache.insert(uri,new Cover(cover));
        }
        artwork = QString("image://lull-art/%1").arg(generation);
        accent = cover.color;
        LullCanvasItem::setStudioMediaAccent(accent);
        (void)QtConcurrent::run([shared=store,generation,image=cover.image]{
            QDir dir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation));
            if (!dir.mkpath("lull")) return;
            QSaveFile out(dir.filePath("lull/album_art.png"));
            if (!out.open(QIODevice::WriteOnly) || !image.save(&out,"PNG")) return;
            QMutexLocker lock(&shared->mutex);
            if (generation == shared->generation && out.commit())
                LullCanvasItem::setStudioArtRevision(int(generation % INT_MAX) + 1);
        });
        emit changed();
    };
    if (!cached.image.isNull()) { publish(cached); return; }
    auto decode = [this,uri,publish](QByteArray bytes){
        auto *watch = new QFutureWatcher<Cover>(this);
        connect(watch,&QFutureWatcher<Cover>::finished,this,[watch,publish]{
            publish(watch->result());
            watch->deleteLater();
        });
        watch->setFuture(QtConcurrent::run(decodeCover,uri,bytes));
    };
    if (uri.startsWith('/') || uri.startsWith("file:") || uri.startsWith("data:image/",Qt::CaseInsensitive)) {
        decode({});
        return;
    }
    const auto offline = qEnvironmentVariable("LULL_OFFLINE").trimmed().toLower();
    if (offline == "1" || offline == "true" || offline == "yes") return;
    QUrl url(uri);
    if (url.scheme()!="https" && url.scheme()!="http") return;
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(6000);
    req.setRawHeader("User-Agent","LullStudio/1.0");
    auto *reply = network.get(req);
    reply->setReadBufferSize(cap+1);
    auto bytes = std::make_shared<QByteArray>();
    connect(reply,&QNetworkReply::readyRead,this,[reply,bytes]{
        bytes->append(reply->read(cap+1-bytes->size()));
        if (bytes->size()>cap) reply->abort();
    });
    QTimer::singleShot(6000,reply,[reply]{ if (reply->isRunning()) reply->abort(); });
    connect(reply,&QNetworkReply::finished,this,[this,generation,reply,bytes,decode]{
        if (generation==artGeneration && reply->error()==QNetworkReply::NoError && !bytes->isEmpty() && bytes->size()<=cap)
            decode(*bytes);
        reply->deleteLater();
    });
}
#else
// Non-DBus platforms (Windows / macOS): clean lightweight stub keeping QML API intact
struct ArtworkStore {};
class NullArtworkProvider : public QQuickImageProvider {
public:
    NullArtworkProvider() : QQuickImageProvider(Image) {}
    QImage requestImage(const QString &, QSize *size, const QSize &) override {
        if (size) *size = QSize();
        return {};
    }
};
MediaPlayer::MediaPlayer(QString name, MediaService *parent) : QObject(parent), serviceName(std::move(name)), media(parent) {}
qint64 MediaPlayer::position() const { return 0; }
void MediaPlayer::checkPosition() {}
void MediaPlayer::command(QString, QVariantList) {}
void MediaPlayer::properties(QString, QVariantMap, QStringList) {}
void MediaPlayer::seeked(qlonglong) {}
void MediaPlayer::refresh() {}
void MediaPlayer::apply(const QVariantMap &) {}

MediaService::MediaService(QObject *parent) : QObject(parent), store(std::make_shared<ArtworkStore>()) { clock.start(); }
QQuickImageProvider *MediaService::createImageProvider() { return new NullArtworkProvider(); }
void MediaService::selectPlayer() {}
void MediaService::playPause() {}
void MediaService::next() {}
void MediaService::previous() {}
void MediaService::seekFraction(double) {}
void MediaService::ownerChanged(QString, QString, QString) {}
void MediaService::add(QString) {}
void MediaService::loadArtwork(QString) {}
#endif
