/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAFRAMEFOLDER_H
#define KOMAFRAMEFOLDER_H

#include <QColor>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QString>
#include <QTransform>

#include <kis_types.h>

#include "kritaui_export.h"

class KoPathShape;
class KoShape;
class KoShapeControllerBase;
class KUndo2Command;

/**
 * Comic frame border folders, as in Clip Studio Paint.
 *
 * A frame folder is a group layer whose layers only show inside its panels.
 * It holds, besides the layers drawn in it:
 *
 * - a frame border layer on top: a vector layer whose closed outlines are
 *   the panels, stroked with the border line. This is what the user edits.
 * - a frame mask: a transparency mask with a vector selection that clips
 *   the folder to the panels and their border line. It is derived from the
 *   border layer and kept in step with it (see KomaFrameClipSync).
 *
 * Everything is in document coordinates (points), like vector shapes.
 */
namespace KomaFrameFolder
{

/// How a frame's border line looks.
struct KRITAUI_EXPORT Style {
    qreal lineWidth {2.0};       ///< Border width, document units.
    QColor color {Qt::black};

    /// The style the frame tools and dialog last used.
    static Style fromConfig();
    void saveToConfig() const;
};

/// A closed panel outline stroked with @p style, for a frame border layer.
KRITAUI_EXPORT KoPathShape *createPanelShape(const QPainterPath &panel, const Style &style);

/**
 * The area a frame folder shows: each panel's outline together with the
 * outer half of its border line, so the line itself is not cut off.
 * @param booleanSpace maps document coordinates to the space path booleans
 *        are computed in (KritaUtils::pathShapeBooleanSpaceWorkaround).
 */
KRITAUI_EXPORT QPainterPath clipOutline(const QList<KoShape*> &panels, const QTransform &booleanSpace);

/**
 * A command adding a new frame folder named @p name with the given panels
 * under @p parent, above @p above: the folder, an empty paint layer to draw
 * on, the frame border layer and the frame mask. @p createdFolder receives
 * the folder.
 */
KRITAUI_EXPORT KUndo2Command *createFrameFolderCommand(KisImageSP image,
                                                       KoShapeControllerBase *shapeController,
                                                       KisNodeSP parent, KisNodeSP above,
                                                       const QList<QPainterPath> &panels,
                                                       const Style &style, const QString &name,
                                                       KisNodeSP *createdFolder = nullptr);

/**
 * Brings the frame mask of @p frame in line with its border layer.
 * @return true if the mask changed.
 */
KRITAUI_EXPORT bool syncClip(KisNodeSP frame);

/// The panel outlines of @p frame in document coordinates.
KRITAUI_EXPORT QList<QPainterPath> panelOutlines(KisNodeSP frame);

/// The frame border folders in @p image, top to bottom.
KRITAUI_EXPORT QList<KisNodeSP> frameFolders(KisImageSP image);

/**
 * Splits @p panel along the line through @p line, leaving a gutter of
 * @p gutter between the two pieces. Returns both pieces, or nothing if the
 * line does not divide the panel.
 */
KRITAUI_EXPORT QList<QPainterPath> splitPanel(const QPainterPath &panel, const QLineF &line, qreal gutter,
                                              const QTransform &booleanSpace);

/// What dividing a frame does with its folder.
enum class DivideMode {
    KeepFolder,       ///< Both panels stay in the folder.
    DuplicateFolder,  ///< The new panel gets a copy of the folder and its layers.
    EmptyFolder,      ///< The new panel gets a new, empty frame folder.
};

/**
 * A command dividing every panel the drag from @p start to @p end crosses,
 * along the line through them, with a gutter of @p gutter. Panels of
 * locked or hidden frame folders are left alone. Document coordinates.
 * Null if no panel is divided.
 */
KRITAUI_EXPORT KUndo2Command *divideFramesCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                                  const QPointF &start, const QPointF &end, qreal gutter,
                                                  DivideMode mode);

}

#endif // KOMAFRAMEFOLDER_H
