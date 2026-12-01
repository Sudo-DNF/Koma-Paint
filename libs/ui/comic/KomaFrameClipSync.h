/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAFRAMECLIPSYNC_H
#define KOMAFRAMECLIPSYNC_H

#include <QObject>
#include <QVector>

#include <kis_types.h>

#include "kritaui_export.h"

class KisDummiesFacadeBase;
class KisNodeDummy;

/**
 * Keeps the frame masks of a document's frame border folders in step with
 * their border layers.
 *
 * It follows the document's nodes as they are added (also when a file is
 * loaded or a removal is undone) and listens to every frame border layer.
 * When panels change, the affected frames are synced once the current
 * event has been handled, so a drag or an undo step syncs each frame once.
 * It also keeps the shapes of effect lines layers from being moved, since
 * they are redrawn from the layer's settings.
 */
class KRITAUI_EXPORT KomaFrameClipSync : public QObject
{
    Q_OBJECT
public:
    explicit KomaFrameClipSync(KisDummiesFacadeBase *dummies);

private Q_SLOTS:
    void slotDummyChanged(KisNodeDummy *dummy);
    void slotBorderChanged();
    void slotSyncPending();

private:
    void follow(KisNodeSP node);
    void requestSync(KisNodeSP frame);

    QVector<KisNodeWSP> m_pending;
    bool m_syncScheduled {false};
};

#endif // KOMAFRAMECLIPSYNC_H
