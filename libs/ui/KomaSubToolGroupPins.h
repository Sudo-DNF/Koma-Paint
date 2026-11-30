/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMASUBTOOLGROUPPINS_H
#define KOMASUBTOOLGROUPPINS_H

#include <QHash>
#include <QObject>
#include <QStringList>

#include <KSharedConfig>

#include "kritaui_export.h"

/**
 * Brush sub tool groups (preset tags) and the tool strip.
 *
 * The Sub Tool panel shows one tab per brush preset tag. A tab can be pinned
 * to the tool strip, which then shows a button for it next to the Brush
 * button. This store keeps, for every main window:
 *  - the pinned groups, by tag URL, in tool strip order;
 *  - the current group, the tab the Sub Tool panel shows;
 *  - the last used brush preset of every group, so that a pinned button
 *    returns to it.
 *
 * Everything lives in the application configuration and is written at once,
 * so the toolbox and the Sub Tool panel of every window stay in step and the
 * pins survive restarts.
 */
class KRITAUI_EXPORT KomaSubToolGroupPins : public QObject
{
    Q_OBJECT
public:
    /// Reads and writes the default group of @p config.
    explicit KomaSubToolGroupPins(KSharedConfigPtr config, QObject *parent = nullptr);
    ~KomaSubToolGroupPins() override;

    /// The store for the application configuration, shared by all windows.
    static KomaSubToolGroupPins *instance();

    QStringList pinnedGroups() const;
    bool isPinned(const QString &tagUrl) const;
    /// Pins @p tagUrl at the end of the pinned buttons, or unpins it.
    void setPinned(const QString &tagUrl, bool pinned);
    /// Moves the pinned group @p tagUrl by @p offset places, within bounds.
    void movePinned(const QString &tagUrl, int offset);

    QString currentGroup() const;
    void setCurrentGroup(const QString &tagUrl);

    /// The name of the brush preset last used in @p tagUrl, or empty.
    QString lastPreset(const QString &tagUrl) const;
    void setLastPreset(const QString &tagUrl, const QString &presetName);

Q_SIGNALS:
    void pinnedGroupsChanged();
    void currentGroupChanged(const QString &tagUrl);
    void lastPresetChanged(const QString &tagUrl);

private:
    void load();
    void savePinned();
    void saveLastPresets();

    KSharedConfigPtr m_config;
    QStringList m_pinned;
    QString m_current;
    QHash<QString, QString> m_lastPresets;
};

#endif // KOMASUBTOOLGROUPPINS_H
