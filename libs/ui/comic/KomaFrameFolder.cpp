/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFrameFolder.h"

#include <QRegion>

#include <QPainterPathStroker>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2command.h>
#include <kis_command_utils.h>

#include <KoAddRemoveShapeCommands.h>
#include <KoPathShape.h>
#include <kis_algebra_2d.h>
#include <kis_layer_utils.h>
#include <KoShapeStroke.h>
#include <KomaComicNodeRoles.h>
#include <commands/kis_image_layer_add_command.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_paint_layer.h>
#include <kis_selection.h>
#include <kis_transparency_mask.h>
#include <krita_utils.h>

#include "flake/kis_shape_layer.h"
#include "flake/kis_shape_selection.h"

namespace KomaFrameFolder
{

namespace
{
const char configGroup[] = "KomaFrameTools";

/// True if @p a and @p b describe the same outline, up to rounding.
bool sameOutline(const QPainterPath &a, const QPainterPath &b)
{
    if (a.elementCount() != b.elementCount()) {
        return false;
    }
    constexpr qreal tolerance = 1e-4;
    for (int i = 0; i < a.elementCount(); ++i) {
        const QPainterPath::Element ea = a.elementAt(i);
        const QPainterPath::Element eb = b.elementAt(i);
        if (ea.type != eb.type || qAbs(ea.x - eb.x) > tolerance || qAbs(ea.y - eb.y) > tolerance) {
            return false;
        }
    }
    return true;
}

KisShapeLayer *borderLayerOf(KisNodeSP frame)
{
    return dynamic_cast<KisShapeLayer*>(KomaComicNodeRoles::frameBorderLayer(frame).data());
}

/// The frame mask's vector selection; null if it is not a vector selection.
KisShapeSelection *clipShapes(KisTransparencyMask *mask)
{
    KisSelectionSP selection = mask->selection();
    if (!selection || !selection->hasShapeSelection()) {
        return nullptr;
    }
    return dynamic_cast<KisShapeSelection*>(selection->shapeSelection());
}

/**
 * The pixels that differ between the clip outlines @p before and @p after
 * (document coordinates), as a few rectangles. Moving or reshaping a panel
 * a little changes only strips along its edges, so only those are
 * re-rasterized and recomposited, not the whole panel.
 */
QVector<QRect> changedPixels(KisImageSP image, const QPainterPath &before, const QPainterPath &after)
{
    const QTransform toPixels = QTransform::fromScale(image->xRes(), image->yRes());
    const QPainterPath from = toPixels.map(before);
    const QPainterPath to = toPixels.map(after);
    const QRect bounds = (from.boundingRect() | to.boundingRect()).toAlignedRect().adjusted(-2, -2, 2, 2);
    if (from.isEmpty() || to.isEmpty()) {
        return {bounds};
    }
    const QPainterPath difference = from.subtracted(to).united(to.subtracted(from));
    QRegion region;
    for (const QPolygonF &polygon : difference.toFillPolygons()) {
        region += QRegion(polygon.toPolygon());
    }
    // Antialiased edges reach a pixel or so beyond the outline.
    QRegion grown;
    for (const QRect &rect : region) {
        grown += rect.adjusted(-2, -2, 2, 2);
    }
    QVector<QRect> rects(grown.begin(), grown.end());
    // Many thin pieces (a diagonal edge) cost more to handle one by one
    // than together.
    if (rects.isEmpty() || rects.size() > 64) {
        return {grown.isEmpty() ? bounds : grown.boundingRect()};
    }
    return rects;
}

QPainterPath currentClip(KisShapeSelection *shapes)
{
    QPainterPath clip;
    for (KoShape *shape : shapes->shapes()) {
        clip.addPath(shape->absoluteTransformation().map(shape->outline()));
    }
    return clip;
}
}

Style Style::fromConfig()
{
    const KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    Style style;
    style.lineWidth = qMax<qreal>(0.0, group.readEntry("BorderWidth", style.lineWidth));
    style.color = group.readEntry("BorderColor", style.color);
    return style;
}

void Style::saveToConfig() const
{
    KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    group.writeEntry("BorderWidth", lineWidth);
    group.writeEntry("BorderColor", color);
}

KoPathShape *createPanelShape(const QPainterPath &panel, const Style &style)
{
    KoPathShape *shape = KoPathShape::createShapeFromPainterPath(panel);
    shape->setBackground(QSharedPointer<KoShapeBackground>());
    if (style.lineWidth > 0) {
        KoShapeStrokeSP stroke(new KoShapeStroke(style.lineWidth, style.color));
        stroke->setJoinStyle(Qt::MiterJoin);
        shape->setStroke(stroke);
    } else {
        shape->setStroke(KoShapeStrokeModelSP());
    }
    shape->setName(i18nc("A comic panel outline", "Panel"));
    return shape;
}

QPainterPath clipOutline(const QList<KoShape*> &panels, const QTransform &booleanSpace)
{
    QPainterPath united;
    united.setFillRule(Qt::WindingFill);
    for (KoShape *panel : panels) {
        QPainterPath area = panel->outline();
        area.setFillRule(Qt::WindingFill);
        if (const KoShapeStroke *stroke = dynamic_cast<const KoShapeStroke*>(panel->stroke().data())) {
            if (stroke->lineWidth() > 0) {
                QPainterPathStroker stroker;
                stroker.setWidth(stroke->lineWidth());
                stroker.setJoinStyle(stroke->joinStyle());
                stroker.setMiterLimit(stroke->miterLimit());
                stroker.setCapStyle(stroke->capStyle());
                area = area.united(stroker.createStroke(panel->outline()));
            }
        }
        // Booleans are exact enough only in pixel-sized units.
        united = united.united((panel->absoluteTransformation() * booleanSpace).map(area));
    }
    return booleanSpace.inverted().map(united.simplified());
}

KUndo2Command *createFrameFolderCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                        KisNodeSP parent, KisNodeSP above,
                                        const QList<QPainterPath> &panels,
                                        const Style &style, const QString &name,
                                        KisNodeSP *createdFolder)
{
    using namespace KomaComicNodeRoles;

    KisGroupLayerSP folder = new KisGroupLayer(image, name, OPACITY_OPAQUE_U8);
    setRole(folder.data(), Role::Frame);

    KisPaintLayerSP drawing = new KisPaintLayer(image, image->nextLayerName(i18n("Paint Layer")),
                                                OPACITY_OPAQUE_U8, image->colorSpace());

    KisShapeLayerSP border = new KisShapeLayer(shapeController, image, i18nc("Comic frame layer", "Frame Border"),
                                               OPACITY_OPAQUE_U8);
    setRole(border.data(), Role::FrameBorder);
    for (const QPainterPath &panel : panels) {
        border->addShape(createPanelShape(panel, style));
    }

    KisTransparencyMaskSP mask = new KisTransparencyMask(image, i18nc("Comic frame mask", "Frame Mask"));
    setRole(mask.data(), Role::FrameMask);
    mask->initSelection(folder);
    KisShapeSelection *clip = new KisShapeSelection(shapeController, mask->selection());
    mask->selection()->convertToVectorSelectionNoUndo(clip);
    const QPainterPath outline = clipOutline(border->shapes(), KritaUtils::pathShapeBooleanSpaceWorkaround(image));
    if (clip && !outline.isEmpty()) {
        clip->addShape(KoPathShape::createShapeFromPainterPath(outline));
    }

    KisCommandUtils::CompositeCommand *command = new KisCommandUtils::CompositeCommand();
    command->setText(kundo2_i18n("New Frame Border Folder"));
    // Only the layer to draw on is activated; it is added last, at the bottom
    // of the folder, below the border.
    const KisImageLayerAddCommand::Flags quiet = KisImageLayerAddCommand::DoRedoUpdates
            | KisImageLayerAddCommand::DoUndoUpdates | KisImageLayerAddCommand::DontActivateOnAddition;
    command->addCommand(new KisImageLayerAddCommand(image, folder, parent, above, quiet));
    command->addCommand(new KisImageLayerAddCommand(image, border, folder, KisNodeSP(), quiet));
    command->addCommand(new KisImageLayerAddCommand(image, mask, folder, border, quiet));
    command->addCommand(new KisImageLayerAddCommand(image, drawing, folder, KisNodeSP()));
    if (createdFolder) {
        *createdFolder = folder;
    }
    return command;
}

bool syncClip(KisNodeSP frame)
{
    KisShapeLayer *border = borderLayerOf(frame);
    KisTransparencyMask *mask = dynamic_cast<KisTransparencyMask*>(KomaComicNodeRoles::frameClipMask(frame).data());
    KisImageSP image = frame ? frame->image().toStrongRef() : KisImageSP();
    if (!border || !mask || !image) {
        return false;
    }
    // A mask whose selection is no longer vector was replaced by hand; it is
    // left as it is.
    KisShapeSelection *clip = clipShapes(mask);
    if (!clip) {
        return false;
    }

    const QPainterPath outline = clipOutline(border->shapes(), KritaUtils::pathShapeBooleanSpaceWorkaround(image));
    // Compare as the mask stores it: building a shape normalizes the path.
    QScopedPointer<KoPathShape> candidate(outline.isEmpty() ? nullptr : KoPathShape::createShapeFromPainterPath(outline));
    const QPainterPath wanted = candidate ? candidate->absoluteTransformation().map(candidate->outline()) : QPainterPath();
    if (sameOutline(currentClip(clip), wanted)) {
        return false;
    }
    const QVector<QRect> dirty = changedPixels(image, currentClip(clip), wanted);
    const QList<KoShape*> old = clip->shapes();
    for (KoShape *shape : old) {
        clip->removeShape(shape);
        delete shape;
    }
    if (candidate) {
        clip->addShape(candidate.take());
    }
    // The folder's contents were only composited where the old clip showed
    // them, and the mask limits compositing to its selection. Bring the
    // selection's pixels up to date first (its own update is queued and
    // would come after), then composite the area the clip covers or left.
    for (const QRect &rect : dirty) {
        mask->selection()->updateProjection(rect);
    }
    frame->setDirty(dirty);
    return true;
}

QList<QPainterPath> panelOutlines(KisNodeSP frame)
{
    QList<QPainterPath> outlines;
    if (KisShapeLayer *border = borderLayerOf(frame)) {
        for (KoShape *shape : border->shapes()) {
            outlines.append(shape->absoluteTransformation().map(shape->outline()));
        }
    }
    return outlines;
}

QList<KisNodeSP> frameFolders(KisImageSP image)
{
    QList<KisNodeSP> frames;
    if (!image) {
        return frames;
    }
    KisLayerUtils::recursiveApplyNodes(image->root(), [&frames](KisNodeSP node) {
        if (KomaComicNodeRoles::role(node.data()) == KomaComicNodeRoles::Role::Frame) {
            frames.prepend(node);
        }
    });
    return frames;
}

QList<QPainterPath> splitPanel(const QPainterPath &panel, const QLineF &line, qreal gutter,
                               const QTransform &booleanSpace)
{
    if (line.length() <= 0 || panel.isEmpty()) {
        return {};
    }
    const QPainterPath outline = booleanSpace.map(panel);
    const QList<QLineF> sides = KisAlgebra2D::getParallelLines(line, qMax<qreal>(0.0, gutter) / 2);
    QLineF left = booleanSpace.map(sides[0]);
    QLineF right = booleanSpace.map(sides[1]);
    if (left.length() <= 0 || right.length() <= 0) {
        return {};
    }
    // Extend the cut across the whole panel, as the knife tool does.
    const QRect area = outline.boundingRect().adjusted(-10, -10, 10, 10).toAlignedRect();
    KisAlgebra2D::cropLineToRect(left, area, true, true);
    KisAlgebra2D::cropLineToRect(right, area, true, true);
    const QList<QPainterPath> halves = KisAlgebra2D::getPathsFromRectangleCutThrough(QRectF(area), left, right);
    if (halves.size() != 2) {
        return {};
    }

    QList<QPainterPath> pieces;
    const QTransform back = booleanSpace.inverted();
    for (const QPainterPath &half : halves) {
        QPainterPath piece = outline & half;
        if (piece.isEmpty() || piece.boundingRect().width() < 1 || piece.boundingRect().height() < 1) {
            return {};
        }
        piece.closeSubpath();
        pieces.append(back.map(piece.simplified()));
    }
    return pieces;
}

KUndo2Command *divideFramesCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                   const QPointF &start, const QPointF &end, qreal gutter,
                                   DivideMode mode)
{
    using namespace KomaComicNodeRoles;
    if (!image || QLineF(start, end).length() <= 0) {
        return nullptr;
    }
    const QTransform booleanSpace = KritaUtils::pathShapeBooleanSpaceWorkaround(image);

    // Only panels the drag itself crosses are divided.
    QPainterPath drag;
    drag.moveTo(start);
    drag.lineTo(end);
    QPainterPathStroker thin;
    thin.setWidth(qMax<qreal>(1e-3, 1.0 / qMax<qreal>(image->xRes(), 1e-6)));
    const QPainterPath dragArea = thin.createStroke(drag);

    QScopedPointer<KisCommandUtils::CompositeCommand> command(new KisCommandUtils::CompositeCommand());
    // Names of the folders this division makes, which are not in the image yet.
    QStringList newNames;
    command->setText(kundo2_i18n("Divide Frame"));
    bool divided = false;

    for (KisNodeSP frame : frameFolders(image)) {
        KisShapeLayer *border = borderLayerOf(frame);
        // Locked or hidden frames are left as they are.
        if (!border || !frame->isEditable(true) || !border->isEditable(true)) {
            continue;
        }
        for (KoShape *panel : border->shapes()) {
            const QPainterPath outline = panel->absoluteTransformation().map(panel->outline());
            if (!outline.intersects(dragArea)) {
                continue;
            }
            const QList<QPainterPath> pieces = splitPanel(outline, QLineF(start, end), gutter, booleanSpace);
            if (pieces.size() != 2) {
                continue;
            }
            divided = true;

            auto pieceShape = [panel](const QPainterPath &piece) {
                KoPathShape *shape = KoPathShape::createShapeFromPainterPath(piece);
                shape->setBackground(QSharedPointer<KoShapeBackground>());
                shape->setStroke(panel->stroke());
                shape->setName(panel->name());
                return shape;
            };

            command->addCommand(new KoRemoveShapeCommand(panel, border));
            command->addCommand(new KoAddShapeCommand(pieceShape(pieces[0]), border));

            if (mode == DivideMode::KeepFolder) {
                command->addCommand(new KoAddShapeCommand(pieceShape(pieces[1]), border));
                continue;
            }

            const QString name = KomaComicNodeRoles::nextLayerName(
                image->root(), i18nc("Comic frame border folder", "Frame"), newNames);
            newNames.append(name);
            if (mode == DivideMode::DuplicateFolder) {
                KisNodeSP copy = frame->clone();
                copy->setName(name);
                // The copy is not in the image yet, so its panels can be set directly.
                if (KisShapeLayer *copyBorder = borderLayerOf(copy)) {
                    const QList<KoShape*> copied = copyBorder->shapes();
                    for (KoShape *shape : copied) {
                        copyBorder->removeShape(shape);
                        delete shape;
                    }
                    copyBorder->addShape(pieceShape(pieces[1]));
                }
                // The layer being worked on stays active.
                command->addCommand(new KisImageLayerAddCommand(
                    image, copy, frame->parent(), frame,
                    KisImageLayerAddCommand::DoRedoUpdates | KisImageLayerAddCommand::DoUndoUpdates
                        | KisImageLayerAddCommand::DontActivateOnAddition));
            } else {
                Style style;
                if (const KoShapeStroke *stroke = dynamic_cast<const KoShapeStroke*>(panel->stroke().data())) {
                    style.lineWidth = stroke->lineWidth();
                    style.color = stroke->color();
                } else {
                    style.lineWidth = 0;
                }
                command->addCommand(createFrameFolderCommand(image, shapeController, frame->parent(), frame,
                                                             {pieces[1]}, style, name));
            }
        }
    }
    return divided ? command.take() : nullptr;
}

}

