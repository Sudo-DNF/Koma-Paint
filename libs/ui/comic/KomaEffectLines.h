/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAEFFECTLINES_H
#define KOMAEFFECTLINES_H

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <kundo2magicstring.h>

#include <kis_types.h>

#include "kritaui_export.h"

class KoPathShape;
class KoShapeControllerBase;
class KUndo2Command;

/**
 * Comic speed lines and focus lines, as in Clip Studio Paint.
 *
 * Focus lines radiate from the edge of an area (a panel, or the canvas)
 * towards an ellipse around the point of interest, tapering to a point.
 * Speed lines run parallel across the area in one direction.
 *
 * Each effect is a vector layer (KomaComicNodeRoles::Role::EffectLines)
 * holding one filled shape made of all the lines. The layer keeps the
 * settings the lines were made from, so they can be changed and the lines
 * redrawn later. Files stay readable in Krita, which sees a vector layer.
 *
 * Everything is in document coordinates (points).
 */
namespace KomaEffectLines
{

enum class Kind {
    Focus,
    Speed,
    Flash,  ///< Spikes bursting outwards from a point.
};

/// Whether lines of @p kind radiate around a centre (focus lines and flashes).
KRITAUI_EXPORT bool isRadial(Kind kind);

/// Where speed lines sit along the area.
enum class Anchor {
    Start,   ///< From the edge the lines come from, tapering forwards.
    Middle,  ///< Anywhere along the area, pointed at both ends.
    End,     ///< Up to the edge the lines go to, tapering backwards.
};

struct KRITAUI_EXPORT Settings {
    Kind kind {Kind::Focus};

    QRectF area;            ///< The area the lines fill.
    QPointF centre;         ///< Focus lines and flashes: the centre.
    QSizeF radii;           ///< Focus lines: the clear ellipse's radii. Flashes: the outer reach of the spikes.
    qreal angle {0.0};      ///< Speed lines: direction in degrees (0 is to the right, y down).

    qreal lineWidth {2.0};      ///< Width at a line's thick end.
    qreal widthDisarray {0.5};  ///< 0-1: how much line widths vary.
    qreal gap {1.5};            ///< Focus lines and flashes: degrees between lines. Speed lines: distance.
    qreal gapDisarray {0.5};    ///< 0-1: how much the gaps vary.
    qreal length {1.0};         ///< 0-1: line length as a part of the space available (flashes: of the radius).
    qreal lengthDisarray {0.4}; ///< 0-1: how much line lengths vary.
    Anchor anchor {Anchor::Middle};

    bool grouping {false};      ///< Draw the lines in bunches with empty space between.
    int groupSize {10};         ///< Lines in a bunch.
    int groupGap {4};           ///< Missing lines between bunches.

    bool outlined {false};      ///< Flashes: one white burst with an outline instead of filled spikes.
    qreal outlineWidth {0.5};   ///< Flashes: width of the outline.

    QColor color {Qt::black};
    quint32 seed {1};           ///< Seeds the variation, so the same settings draw the same lines.

    /// The settings as stored on the layer.
    QString toString() const;
    /// Settings read from toString(); @p ok tells whether they could be read.
    static Settings fromString(const QString &text, bool *ok = nullptr);

    /**
     * The look the tool for @p kind last used, in document units for an
     * image of resolution @p resolution (pixels per point). Area, centre,
     * radii and seed are left at their defaults.
     */
    static Settings fromConfig(Kind kind, qreal resolution);
    /// Stores the look (not the placement) for the tool of this kind.
    void saveToConfig(qreal resolution) const;

    bool operator==(const Settings &other) const;
    bool operator!=(const Settings &other) const { return !(*this == other); }
};

/**
 * The lines, as one filled outline (non-zero fill). An outlined flash is
 * one burst shape, to be filled with paper and outlined in the colour.
 */
KRITAUI_EXPORT QPainterPath generate(const Settings &settings);

/// The area lines drawn on @p current fill by default: its frame's panels, or the canvas.
KRITAUI_EXPORT QRectF defaultArea(KisImageSP image, KisNodeSP current);

/// Whether @p node is an effect lines layer.
KRITAUI_EXPORT bool isEffectLinesLayer(KisNodeSP node);
/// The settings of the effect lines layer @p node.
KRITAUI_EXPORT Settings settings(KisNodeSP node, bool *ok = nullptr);
/// The shape holding the lines of the effect lines layer @p node.
KRITAUI_EXPORT KoPathShape *linesShape(KisNodeSP node);

/**
 * A command adding a new effect lines layer drawn from @p settings above
 * @p current. Inside a frame folder it goes in the folder, under the
 * frame's border, so the panel clips it. @p createdLayer receives the layer.
 */
KRITAUI_EXPORT KUndo2Command *addLayerCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                              KisNodeSP current, const Settings &settings,
                                              KisNodeSP *createdLayer = nullptr);

/**
 * A command redrawing the effect lines layer @p layer from @p settings.
 * Changes to the same layer made one after another with the same nonzero
 * @p mergeKey, such as steps of one option, merge into one undo step.
 */
KRITAUI_EXPORT KUndo2Command *changeCommand(KisNodeSP layer, const Settings &settings,
                                            const KUndo2MagicString &text, int mergeKey = 0);

/**
 * Keeps an effect lines layer's settings in step with its lines while the
 * layer is moved or transformed as a whole, as image transforms, crops and
 * their undo do: create one before changing the layer's placement; when it
 * goes, the settings take the change, so later edits redraw the lines where
 * they now are.
 */
class KRITAUI_EXPORT PlacementFollower
{
public:
    explicit PlacementFollower(KisNodeSP layer);
    ~PlacementFollower();

private:
    Q_DISABLE_COPY(PlacementFollower)
    KisNodeSP m_layer;
    QTransform m_before;
};

/// @p settings with their placement mapped by @p documentTransform.
KRITAUI_EXPORT Settings transformed(const Settings &settings, const QTransform &documentTransform);

}

#endif // KOMAEFFECTLINES_H
