/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFrameFolder.h"

#include <QPainterPathStroker>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2command.h>
#include <kis_command_utils.h>

#include <KoPathShape.h>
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
    QRectF changed = wanted.boundingRect();
    const QList<KoShape*> old = clip->shapes();
    for (KoShape *shape : old) {
        changed |= shape->absoluteOutlineRect();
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
    const QRect dirty = image->documentToPixel(changed).toAlignedRect().adjusted(-1, -1, 1, 1);
    mask->selection()->updateProjection(dirty);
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

}
