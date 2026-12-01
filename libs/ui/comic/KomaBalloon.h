/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMABALLOON_H
#define KOMABALLOON_H

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QTransform>
#include <QVector>

#include <kundo2magicstring.h>

#include <kis_types.h>

#include "kritaui_export.h"

class KoPathShape;
class KoShapeControllerBase;
class KUndo2Command;

/**
 * Comic speech balloons, as in Clip Studio Paint.
 *
 * A balloon is a closed, filled and outlined vector shape on a balloon
 * layer (a vector layer marked with KomaComicNodeRoles::Role::BalloonLayer).
 * Text typed into it with the Text tool flows inside it, centred. Tails are
 * merged into the balloon's outline, so a balloon stays one shape and its
 * text keeps flowing inside the body.
 *
 * Everything is in document coordinates (points).
 */
namespace KomaBalloon
{

/// How a balloon looks.
struct KRITAUI_EXPORT Style {
    qreal lineWidth {1.5};          ///< Outline width, document units.
    QColor lineColor {Qt::black};
    QColor fillColor {Qt::white};

    /// The style the balloon tools last used.
    static Style fromConfig();
    void saveToConfig() const;
};

/// The outline of an ellipse balloon.
enum class Outline {
    Smooth,  ///< A plain ellipse.
    Cloud,   ///< Round bumps all around, for thoughts.
    Spiky,   ///< Sharp points all around, for shouts.
};

/// An elliptical balloon filling @p rect.
KRITAUI_EXPORT QPainterPath ellipse(const QRectF &rect);
/**
 * A cloud balloon filling @p rect: an ellipse of round bumps, each about
 * @p bump across.
 */
KRITAUI_EXPORT QPainterPath cloud(const QRectF &rect, qreal bump);
/**
 * A shout balloon filling @p rect: an ellipse of sharp points about
 * @p spike apart, reaching in to an inner ellipse.
 */
KRITAUI_EXPORT QPainterPath spiky(const QRectF &rect, qreal spike);

/// A rounded rectangle balloon filling @p rect; corners are a quarter of its smaller side.
KRITAUI_EXPORT QPainterPath rounded(const QRectF &rect);
/// A smooth closed balloon through the points of a freehand outline.
KRITAUI_EXPORT QPainterPath freehand(const QVector<QPointF> &points, qreal tolerance);

/**
 * A tail from @p base, inside a balloon, to its point @p tip, @p width wide
 * where it leaves the balloon. A curved tail bends to the side like a
 * comic speech tail.
 */
KRITAUI_EXPORT QPainterPath tail(const QPointF &base, const QPointF &tip, qreal width, bool curved);

/**
 * The bubbles of a thought balloon's tail: shrinking ellipses from the edge
 * of @p balloon, along the line from @p base to @p tip, the first one
 * @p width across. Document coordinates.
 */
KRITAUI_EXPORT QList<QPainterPath> thoughtBubbles(const QPainterPath &balloon, const QPointF &base,
                                                  const QPointF &tip, qreal width);

/// A command adding @p bubbles next to @p balloon, on its layer and with its look.
KRITAUI_EXPORT KUndo2Command *addBubblesCommand(KoPathShape *balloon, const QList<QPainterPath> &bubbles);

/// @p balloon with @p tail merged into its outline.
KRITAUI_EXPORT QPainterPath withTail(const QPainterPath &balloon, const QPainterPath &tail,
                                     const QTransform &booleanSpace);

/// A balloon shape with the outline @p outline in @p style.
KRITAUI_EXPORT KoPathShape *createShape(const QPainterPath &outline, const Style &style);

/**
 * A command adding a balloon with @p outline. It goes on the balloon layer
 * @p current is or is in; otherwise on a new balloon layer added above
 * @p current. @p createdLayer receives the new layer, if one is made.
 */
KRITAUI_EXPORT KUndo2Command *addBalloonCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                                KisNodeSP current, const QPainterPath &outline,
                                                const Style &style, KisNodeSP *createdLayer = nullptr);

/// The balloon at @p point on any visible, unlocked balloon layer of @p image, top first, or null.
KRITAUI_EXPORT KoPathShape *balloonAt(KisImageSP image, const QPointF &point);

/// A command changing @p balloon's outline to @p outline, keeping its look and text.
KRITAUI_EXPORT KUndo2Command *reshapeCommand(KoPathShape *balloon, const QPainterPath &outline,
                                             const KUndo2MagicString &text);

}

#endif // KOMABALLOON_H
