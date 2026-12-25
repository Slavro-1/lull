#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>

class StudioMetadata {
public:
    static StudioMetadata &instance();

    bool loadFromRoot(const QString &repoRoot);
    void ensureLoaded();

    const QVariantList &moodCollections() const { return m_moodCollections; }
    const QVariantList &soundGroups() const { return m_soundGroups; }
    const QVariantList &layer2Choices() const { return m_layer2Choices; }
    const QVariantList &clockStyles() const { return m_clockStyles; }
    const QVariantList &clockPositions() const { return m_clockPositions; }
    const QVariantList &playlistChoices() const { return m_playlistChoices; }

    QString normalizeSoundAlias(const QString &raw) const;
    QString normalizeClockStyleAlias(const QString &raw) const;
    QStringList moodMembers(const QString &moodId) const;
    QStringList playlistMembers(const QString &playlistId) const;
    QStringList dayArcWorlds(int hour) const;
    int curatedRank(const QString &worldId) const;
    QString sensorySubtitle(const QString &worldId, const QString &fallback) const;
    QString worldClockLabel(const QString &worldId, const QString &fallback) const;

private:
    StudioMetadata() = default;
    bool loadFile(const QString &path);

    bool m_loaded = false;
    QStringList m_curatedWorlds;
    QVariantList m_moodCollections;
    QHash<QString, QStringList> m_moodMembers;
    QHash<QString, QStringList> m_dayArc;
    QVariantList m_playlistChoices;
    QHash<QString, QStringList> m_playlistMembers;
    QVariantList m_soundGroups;
    QHash<QString, QString> m_soundAliases;
    QHash<QString, QString> m_clockAliases;
    QVariantList m_layer2Choices;
    QVariantList m_clockStyles;
    QVariantList m_clockPositions;
    QHash<QString, QString> m_worldSubtitles;
    QHash<QString, QString> m_worldClockLabels;
};
