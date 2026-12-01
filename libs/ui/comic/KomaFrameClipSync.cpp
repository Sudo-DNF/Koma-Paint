/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFrameClipSync.h"

#include <KomaComicNodeRoles.h>
#include <KoShape.h>
#include <kis_node.h>

#include "KomaFrameFolder.h"
#include "flake/kis_dummies_facade_base.h"
#include "flake/kis_node_dummies_graph.h"
#include "flake/kis_shape_layer.h"

using namespace KomaComicNodeRoles;

KomaFrameClipSync::KomaFrameClipSync(KisDummiesFacadeBase *dummies)
    : QObject(dummies)
{
    connect(dummies, &KisDummiesFacadeBase::sigEndInsertDummy, this, &KomaFrameClipSync::slotDummyChanged);
    connect(dummies, &KisDummiesFacadeBase::sigDummyChanged, this, &KomaFrameClipSync::slotDummyChanged);
}

void KomaFrameClipSync::slotDummyChanged(KisNodeDummy *dummy)
{
    if (dummy) {
        follow(dummy->node());
    }
}

void KomaFrameClipSync::follow(KisNodeSP node)
{
    switch (role(node.data())) {
    case Role::FrameBorder:
        if (KisShapeLayer *border = dynamic_cast<KisShapeLayer*>(node.data())) {
            connect(border, &KisShapeLayer::sigShapesChanged, this, &KomaFrameClipSync::slotBorderChanged,
                    Qt::UniqueConnection);
        }
        requestSync(owningFrame(node));
        break;
    case Role::FrameMask:
        requestSync(owningFrame(node));
        break;
    case Role::Frame:
        requestSync(node);
        break;
    case Role::EffectLines:
        // Effect lines are redrawn from their settings, so loaded ones are
        // kept from being moved with the Object tool too.
        if (KisShapeLayer *layer = dynamic_cast<KisShapeLayer*>(node.data())) {
            for (KoShape *shape : layer->shapes()) {
                shape->setSelectable(false);
            }
        }
        break;
    case Role::None:
    case Role::BalloonLayer:
    case Role::ToneLayer:
    case Role::ToneEffect:
        break;
    }
}

void KomaFrameClipSync::slotBorderChanged()
{
    if (KisShapeLayer *border = qobject_cast<KisShapeLayer*>(sender())) {
        requestSync(owningFrame(KisNodeSP(border)));
    }
}

void KomaFrameClipSync::requestSync(KisNodeSP frame)
{
    if (!frame) {
        return;
    }
    for (const KisNodeWSP &pending : std::as_const(m_pending)) {
        if (pending == frame.data()) {
            return;
        }
    }
    m_pending.append(frame);
    if (!m_syncScheduled) {
        m_syncScheduled = true;
        QMetaObject::invokeMethod(this, &KomaFrameClipSync::slotSyncPending, Qt::QueuedConnection);
    }
}

void KomaFrameClipSync::slotSyncPending()
{
    m_syncScheduled = false;
    const QVector<KisNodeWSP> frames = std::exchange(m_pending, {});
    for (const KisNodeWSP &weak : frames) {
        if (KisNodeSP frame = weak.toStrongRef()) {
            KomaFrameFolder::syncClip(frame);
        }
    }
}
