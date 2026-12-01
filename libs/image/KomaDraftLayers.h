/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMADRAFTLAYERS_H
#define KOMADRAFTLAYERS_H

#include "kis_types.h"
#include "kritaimage_export.h"

/**
 * Draft layers (KisLayer::isDraft()) show on the canvas but are left out
 * of exported and rendered images.
 */
namespace KomaDraftLayers
{

/// Whether @p image has a draft layer that is visible.
KRITAIMAGE_EXPORT bool hasVisibleDraftLayers(KisImageSP image);

/**
 * Hides the visible draft layers of @p image. Only ever call it on an
 * image cloned for exporting or rendering: the change is not undoable.
 * Returns true if a layer was hidden; the caller then has to wait for the
 * image to regenerate its projection.
 */
KRITAIMAGE_EXPORT bool hideDraftLayers(KisImageSP image);

}

#endif // KOMADRAFTLAYERS_H
