#include "StudioMetadata.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

namespace {

QStringList toStringList(const QJsonArray &arr) {
    QStringList out;
    out.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        if (v.isString()) out.append(v.toString());
    }
    return out;
}

QVariantMap toItemMap(const QJsonObject &obj) {
    QVariantMap m;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.key() == QStringLiteral("worlds")) continue;
        if (it.value().isString()) m.insert(it.key(), it.value().toString());
    }
    return m;
}

} // namespace

StudioMetadata &StudioMetadata::instance() {
    static StudioMetadata s_instance;
    return s_instance;
}

bool StudioMetadata::loadFromRoot(const QString &repoRoot) {
    if (!repoRoot.isEmpty()) {
        if (loadFile(QDir(repoRoot).filePath(QStringLiteral("data/studio_metadata.json")))) {
            return true;
        }
    }
    ensureLoaded();
    return m_loaded;
}

void StudioMetadata::ensureLoaded() {
    if (m_loaded) return;
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString cand = dir.filePath(QStringLiteral("data/studio_metadata.json"));
        if (QFile::exists(cand) && loadFile(cand)) return;
        dir.cdUp();
    }
    const QStringList fallbacks = {
        QStringLiteral("/usr/lib/lull/data/studio_metadata.json"),
        QStringLiteral("/usr/local/lib/lull/data/studio_metadata.json"),
    };
    for (const QString &cand : fallbacks) {
        if (QFile::exists(cand) && loadFile(cand)) return;
    }
}

bool StudioMetadata::loadFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    const QJsonObject root = doc.object();

    m_curatedWorlds = toStringList(root.value(QStringLiteral("curated_worlds")).toArray());

    m_moodCollections.clear();
    m_moodMembers.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("mood_collections")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(QStringLiteral("id")).toString();
        m_moodCollections.append(toItemMap(o));
        if (o.contains(QStringLiteral("worlds"))) {
            m_moodMembers.insert(id, toStringList(o.value(QStringLiteral("worlds")).toArray()));
        }
    }

    m_dayArc.clear();
    const QJsonObject dayArcObj = root.value(QStringLiteral("day_arc")).toObject();
    for (auto it = dayArcObj.begin(); it != dayArcObj.end(); ++it) {
        m_dayArc.insert(it.key(), toStringList(it.value().toArray()));
    }

    m_playlistChoices.clear();
    m_playlistMembers.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("playlists")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(QStringLiteral("id")).toString();
        m_playlistChoices.append(toItemMap(o));
        if (o.contains(QStringLiteral("worlds"))) {
            m_playlistMembers.insert(id, toStringList(o.value(QStringLiteral("worlds")).toArray()));
        }
    }

    m_soundGroups.clear();
    for (const QJsonValue &gv : root.value(QStringLiteral("sound_groups")).toArray()) {
        const QJsonObject g = gv.toObject();
        QVariantList items;
        for (const QJsonValue &iv : g.value(QStringLiteral("items")).toArray()) {
            items.append(toItemMap(iv.toObject()));
        }
        QVariantMap gm;
        gm.insert(QStringLiteral("title"), g.value(QStringLiteral("title")).toString());
        gm.insert(QStringLiteral("items"), items);
        m_soundGroups.append(gm);
    }

    m_soundAliases.clear();
    const QJsonObject aliases = root.value(QStringLiteral("sound_aliases")).toObject();
    for (auto it = aliases.begin(); it != aliases.end(); ++it) {
        m_soundAliases.insert(it.key(), it.value().toString());
    }

    m_clockAliases.clear();
    const QJsonObject caliases = root.value(QStringLiteral("clock_aliases")).toObject();
    for (auto it = caliases.begin(); it != caliases.end(); ++it) {
        m_clockAliases.insert(it.key(), it.value().toString());
    }

    m_layer2Choices.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("layer2_beds")).toArray()) {
        m_layer2Choices.append(toItemMap(v.toObject()));
    }

    m_clockStyles.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("clock_styles")).toArray()) {
        m_clockStyles.append(toItemMap(v.toObject()));
    }

    m_clockPositions.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("clock_positions")).toArray()) {
        m_clockPositions.append(toItemMap(v.toObject()));
    }

    m_worldSubtitles.clear();
    const QJsonObject subs = root.value(QStringLiteral("world_subtitles")).toObject();
    for (auto it = subs.begin(); it != subs.end(); ++it) {
        m_worldSubtitles.insert(it.key(), it.value().toString());
    }

    m_worldClockLabels.clear();
    const QJsonObject labels = root.value(QStringLiteral("world_clock_labels")).toObject();
    for (auto it = labels.begin(); it != labels.end(); ++it) {
        m_worldClockLabels.insert(it.key(), it.value().toString());
    }

    m_loaded = true;
    return true;
}

QString StudioMetadata::normalizeSoundAlias(const QString &raw) const {
    const QString k = raw.trimmed().toLower();
    return m_soundAliases.value(k, k);
}

QString StudioMetadata::normalizeClockStyleAlias(const QString &raw) const {
    const QString k = raw.trimmed().toLower();
    if (k.isEmpty() || k == QStringLiteral("signature")) return QStringLiteral("auto");
    if (k == QStringLiteral("split") || k == QStringLiteral("mono")) return QStringLiteral("modern");
    return m_clockAliases.value(k, k);
}

QStringList StudioMetadata::moodMembers(const QString &moodId) const {
    return m_moodMembers.value(moodId);
}

QStringList StudioMetadata::playlistMembers(const QString &playlistId) const {
    return m_playlistMembers.value(playlistId);
}

QStringList StudioMetadata::dayArcWorlds(int hour) const {
    if (hour >= 6 && hour < 12) return m_dayArc.value(QStringLiteral("morning"));
    if (hour >= 12 && hour < 17) return m_dayArc.value(QStringLiteral("afternoon"));
    if (hour >= 17 && hour < 21) return m_dayArc.value(QStringLiteral("evening"));
    return m_dayArc.value(QStringLiteral("night"));
}

int StudioMetadata::curatedRank(const QString &worldId) const {
    const int idx = m_curatedWorlds.indexOf(worldId);
    return idx >= 0 ? idx : 999;
}

QString StudioMetadata::sensorySubtitle(const QString &worldId, const QString &fallback) const {
    return m_worldSubtitles.value(worldId, fallback);
}

QString StudioMetadata::worldClockLabel(const QString &worldId, const QString &fallback) const {
    return m_worldClockLabels.value(worldId, fallback);
}
