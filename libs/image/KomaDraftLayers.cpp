/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaDraftLayers.h"

#include "kis_image.h"
#include "kis_layer.h"
#include "kis_layer_utils.h"

namespace KomaDraftLayers
{

namespace
{
bool isVisibleDraftLayer(KisNodeSP node)
{
    const KisLayer *layer = qobject_cast<const KisLayer*>(node.data());
    return layer && layer->isDraft() && layer->visible();
}
}

bool hasVisibleDraftLayers(KisImageSP image)
{
    return image && KisLayerUtils::recursiveFindNode(image->root(), isVisibleDraftLayer);
}

bool hideDraftLayers(KisImageSP image)
{
    if (!image) {
        return false;
    }
    bool hid = false;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&hid](KisNodeSP node) {
        if (isVisibleDraftLayer(node)) {
            node->setVisible(false);
            hid = true;
        }
    });
    if (hid) {
        image->refreshGraphAsync();
    }
    return hid;
}

}
