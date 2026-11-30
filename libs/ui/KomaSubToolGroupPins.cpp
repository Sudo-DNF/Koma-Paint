/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaSubToolGroupPins.h"

#include <KConfigGroup>

namespace
{
const QString pinnedKey = QStringLiteral("SubToolDocker/PinnedGroups");
const QString currentKey = QStringLiteral("SubToolDocker/LastPresetTag");
// Last presets are stored as a flat list of tag URL, preset name pairs.
const QString lastPresetsKey = QStringLiteral("SubToolDocker/LastPresetInGroup");
}

Q_GLOBAL_STATIC_WITH_ARGS(KomaSubToolGroupPins, s_instance, (KSharedConfig::openConfig()))

KomaSubToolGroupPins::KomaSubToolGroupPins(KSharedConfigPtr config, QObject *parent)
    : QObject(parent)
    , m_config(config)
{
    load();
}

KomaSubToolGroupPins::~KomaSubToolGroupPins()
{
}

KomaSubToolGroupPins *KomaSubToolGroupPins::instance()
{
    return s_instance;
}

void KomaSubToolGroupPins::load()
{
    const KConfigGroup group = m_config->group(QString());
    m_pinned.clear();
    const QStringList pinned = group.readEntry(pinnedKey, QStringList());
    for (const QString &url : pinned) {
        if (!url.isEmpty() && !m_pinned.contains(url)) {
            m_pinned.append(url);
        }
    }
    m_current = group.readEntry(currentKey, QString());

    m_lastPresets.clear();
    const QStringList pairs = group.readEntry(lastPresetsKey, QStringList());
    for (int i = 0; i + 1 < pairs.size(); i += 2) {
        if (!pairs[i].isEmpty() && !pairs[i + 1].isEmpty()) {
            m_lastPresets.insert(pairs[i], pairs[i + 1]);
        }
    }
}

void KomaSubToolGroupPins::savePinned()
{
    KConfigGroup group = m_config->group(QString());
    group.writeEntry(pinnedKey, m_pinned);
    group.sync();
}

void KomaSubToolGroupPins::saveLastPresets()
{
    QStringList keys = m_lastPresets.keys();
    keys.sort();
    QStringList pairs;
    for (const QString &url : keys) {
        pairs << url << m_lastPresets.value(url);
    }
    KConfigGroup group = m_config->group(QString());
    group.writeEntry(lastPresetsKey, pairs);
}

QStringList KomaSubToolGroupPins::pinnedGroups() const
{
    return m_pinned;
}

bool KomaSubToolGroupPins::isPinned(const QString &tagUrl) const
{
    return m_pinned.contains(tagUrl);
}

void KomaSubToolGroupPins::setPinned(const QString &tagUrl, bool pinned)
{
    if (tagUrl.isEmpty() || isPinned(tagUrl) == pinned) {
        return;
    }
    if (pinned) {
        m_pinned.append(tagUrl);
    } else {
        m_pinned.removeAll(tagUrl);
    }
    savePinned();
    Q_EMIT pinnedGroupsChanged();
}

void KomaSubToolGroupPins::movePinned(const QString &tagUrl, int offset)
{
    const int from = m_pinned.indexOf(tagUrl);
    if (from < 0) {
        return;
    }
    const int to = qBound(0, from + offset, int(m_pinned.size()) - 1);
    if (to == from) {
        return;
    }
    m_pinned.move(from, to);
    savePinned();
    Q_EMIT pinnedGroupsChanged();
}

QString KomaSubToolGroupPins::currentGroup() const
{
    return m_current;
}

void KomaSubToolGroupPins::setCurrentGroup(const QString &tagUrl)
{
    if (tagUrl.isEmpty() || tagUrl == m_current) {
        return;
    }
    m_current = tagUrl;
    KConfigGroup group = m_config->group(QString());
    group.writeEntry(currentKey, m_current);
    Q_EMIT currentGroupChanged(m_current);
}

QString KomaSubToolGroupPins::lastPreset(const QString &tagUrl) const
{
    return m_lastPresets.value(tagUrl);
}

void KomaSubToolGroupPins::setLastPreset(const QString &tagUrl, const QString &presetName)
{
    if (tagUrl.isEmpty() || presetName.isEmpty() || m_lastPresets.value(tagUrl) == presetName) {
        return;
    }
    m_lastPresets.insert(tagUrl, presetName);
    saveLastPresets();
    Q_EMIT lastPresetChanged(tagUrl);
}
