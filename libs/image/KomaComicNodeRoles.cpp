/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaComicNodeRoles.h"

#include <KoProperties.h>

#include "kis_base_node.h"
#include "kis_layer_utils.h"
#include "kis_node.h"

#include <QSet>

namespace KomaComicNodeRoles
{

QString propertyName()
{
    return QStringLiteral("komapaint-comic-role");
}

QString effectLinesPropertyName()
{
    return QStringLiteral("komapaint-effect-lines");
}

QString roleName(Role role)
{
    switch (role) {
    case Role::None:
        return QString();
    case Role::Frame:
        return QStringLiteral("frame");
    case Role::FrameBorder:
        return QStringLiteral("frame-border");
    case Role::FrameMask:
        return QStringLiteral("frame-mask");
    case Role::BalloonLayer:
        return QStringLiteral("balloon-layer");
    case Role::EffectLines:
        return QStringLiteral("effect-lines");
    case Role::ToneLayer:
        return QStringLiteral("tone-layer");
    case Role::ToneEffect:
        return QStringLiteral("tone-effect");
    }
    return QString();
}

Role roleFromName(const QString &name)
{
    for (Role role : {Role::Frame, Role::FrameBorder, Role::FrameMask, Role::BalloonLayer, Role::EffectLines,
                      Role::ToneLayer, Role::ToneEffect}) {
        if (name == roleName(role)) {
            return role;
        }
    }
    return Role::None;
}

Role role(const KisBaseNode *node)
{
    return node ? roleFromName(node->nodeProperties().stringProperty(propertyName())) : Role::None;
}

void setRole(KisBaseNode *node, Role role)
{
    if (!node || KomaComicNodeRoles::role(node) == role) {
        return;
    }
    node->setNodeProperty(propertyName(), roleName(role));
}

QString nextLayerName(KisNodeSP root, const QString &baseName, const QStringList &taken)
{
    QSet<QString> names(taken.begin(), taken.end());
    KisLayerUtils::recursiveApplyNodes(root, [&names](KisNodeSP node) {
        names.insert(node->name());
    });
    for (int number = 1;; ++number) {
        const QString name = QStringLiteral("%1 %2").arg(baseName).arg(number);
        if (!names.contains(name)) {
            return name;
        }
    }
}

namespace
{
KisNodeSP childWithRole(KisNodeSP frame, Role wanted)
{
    if (role(frame.data()) != Role::Frame) {
        return KisNodeSP();
    }
    for (KisNodeSP child = frame->firstChild(); child; child = child->nextSibling()) {
        if (role(child.data()) == wanted) {
            return child;
        }
    }
    return KisNodeSP();
}
}

KisNodeSP frameBorderLayer(KisNodeSP frame)
{
    return childWithRole(frame, Role::FrameBorder);
}

KisNodeSP frameClipMask(KisNodeSP frame)
{
    return childWithRole(frame, Role::FrameMask);
}

KisNodeSP owningFrame(KisNodeSP node)
{
    if (!node) {
        return KisNodeSP();
    }
    const Role nodeRole = role(node.data());
    if (nodeRole != Role::FrameBorder && nodeRole != Role::FrameMask) {
        return KisNodeSP();
    }
    KisNodeSP parent = node->parent();
    return role(parent.data()) == Role::Frame ? parent : KisNodeSP();
}

}
