/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMATONE_H
#define KOMATONE_H

#include <QColor>
#include <QString>
#include <QStringList>

#include <kis_types.h>

#include "kritaui_export.h"

class KUndo2Command;
class KUndo2MagicString;

/**
 * Comic screentones, as in Clip Studio Paint.
 *
 * - A tone layer is a fill layer drawing a dot screen, marked with
 *   KomaComicNodeRoles::Role::ToneLayer. Its tone area is the layer's
 *   selection: painting on it with any brush adds tone and erasing takes
 *   it away. Frequency, density, dot shape, angle and colour stay
 *   editable.
 * - A layer's Tone effect is a filter mask (Role::ToneEffect) that shows
 *   the layer as dots, denser where it is darker.
 *
 * Both use Krita's screentone generator and halftone filter, so files open
 * in Krita as ordinary fill layers and filter masks.
 */
namespace KomaTone
{

enum class Shape {
    Round,
    Square,
    Diamond,
    Ellipse,
    Lines,
};

/// The names of the shapes, in the order of Shape.
KRITAUI_EXPORT QStringList shapeNames();

struct KRITAUI_EXPORT Settings {
    qreal frequency {60.0};   ///< Screen lines per inch.
    qreal density {0.3};      ///< 0-1: how much of a tone layer's area the dots cover.
    Shape shape {Shape::Round};
    qreal angle {45.0};       ///< Degrees.
    QColor color {Qt::black};

    /// The settings the tone dialog last used.
    static Settings fromConfig();
    void saveToConfig() const;

    bool operator==(const Settings &other) const;
    bool operator!=(const Settings &other) const { return !(*this == other); }
};

/// A screentone generator configuration drawing @p settings for an image of @p pixelsPerInch.
KRITAUI_EXPORT KisFilterConfigurationSP layerConfiguration(const Settings &settings, qreal pixelsPerInch);
/// A halftone filter configuration showing a layer as dots with @p settings.
KRITAUI_EXPORT KisFilterConfigurationSP effectConfiguration(const Settings &settings, qreal pixelsPerInch);

/// The pixels per inch of @p image.
KRITAUI_EXPORT qreal pixelsPerInch(KisImageSP image);

/// Whether @p node is a tone layer.
KRITAUI_EXPORT bool isToneLayer(KisNodeSP node);
/// The tone settings of the tone layer @p node.
KRITAUI_EXPORT Settings layerSettings(KisNodeSP node);

/// The Tone effect of @p layer, if it has one.
KRITAUI_EXPORT KisNodeSP toneEffect(KisNodeSP layer);
/// The tone settings of the Tone effect @p mask.
KRITAUI_EXPORT Settings effectSettings(KisNodeSP mask);

/**
 * A new tone layer named @p name with @p settings, toning @p selection,
 * or the whole canvas when there is none.
 */
KRITAUI_EXPORT KisLayerSP createToneLayer(KisImageSP image, const Settings &settings, KisSelectionSP selection,
                                          const QString &name);

/// A command changing the tone layer or Tone effect @p node to @p settings. Null if nothing changes.
KRITAUI_EXPORT KUndo2Command *changeCommand(KisNodeSP node, const Settings &settings);

/// A command giving @p layer a Tone effect with @p settings.
KRITAUI_EXPORT KUndo2Command *addEffectCommand(KisImageSP image, KisNodeSP layer, const Settings &settings);
/// A command removing the Tone effect of @p layer. Null if it has none.
KRITAUI_EXPORT KUndo2Command *removeEffectCommand(KisImageSP image, KisNodeSP layer);

}

#endif // KOMATONE_H
