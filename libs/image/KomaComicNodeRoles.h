/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMACOMICNODEROLES_H
#define KOMACOMICNODEROLES_H

#include <QString>
#include <QStringList>

#include "kis_types.h"
#include "kritaimage_export.h"

class KisBaseNode;

/**
 * The part a node plays in a comic page.
 *
 * A frame border folder is a group layer (Frame) whose top child is a
 * vector layer holding the panel outlines (FrameBorder) and whose
 * transparency mask clips the folder to those panels (FrameMask). Balloons
 * are drawn on vector layers marked BalloonLayer. Speed and focus lines are
 * vector layers marked EffectLines, whose settings are kept in the node
 * property effectLinesPropertyName() so the lines can be redrawn later.
 * Screentones are fill layers marked ToneLayer; a layer's Tone effect is a
 * filter mask marked ToneEffect that turns the layer's greys into dots.
 *
 * The role is a node property, so it is copied with the node and survives
 * undo; .kra files store it as an attribute that plain Krita ignores.
 */
namespace KomaComicNodeRoles
{

enum class Role {
    None,
    Frame,
    FrameBorder,
    FrameMask,
    BalloonLayer,
    EffectLines,
    ToneLayer,
    ToneEffect,
};

/// The node property (and .kra attribute) holding the role.
KRITAIMAGE_EXPORT QString propertyName();

/// The node property (and .kra attribute) holding an effect lines layer's settings.
KRITAIMAGE_EXPORT QString effectLinesPropertyName();

/// The role's name as stored, empty for None.
KRITAIMAGE_EXPORT QString roleName(Role role);
/// The role named @p name; None for an empty or unknown name.
KRITAIMAGE_EXPORT Role roleFromName(const QString &name);

KRITAIMAGE_EXPORT Role role(const KisBaseNode *node);
KRITAIMAGE_EXPORT void setRole(KisBaseNode *node, Role role);

/**
 * A name for a new comic layer: @p baseName followed by the lowest number
 * no layer under @p root uses yet, such as "Balloon 2". Names in @p taken
 * are skipped too, for layers made together before they are added.
 */
KRITAIMAGE_EXPORT QString nextLayerName(KisNodeSP root, const QString &baseName,
                                        const QStringList &taken = QStringList());

/// The frame border layer of the frame folder @p frame, if it has one.
KRITAIMAGE_EXPORT KisNodeSP frameBorderLayer(KisNodeSP frame);
/// The clip mask of the frame folder @p frame, if it has one.
KRITAIMAGE_EXPORT KisNodeSP frameClipMask(KisNodeSP frame);
/// The frame folder @p node belongs to as its border layer or clip mask.
KRITAIMAGE_EXPORT KisNodeSP owningFrame(KisNodeSP node);

}

#endif // KOMACOMICNODEROLES_H
