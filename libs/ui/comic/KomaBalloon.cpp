/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaBalloon.h"

#include <QLineF>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2command.h>

#include <KoAddRemoveShapeCommands.h>
#include <KoColorBackground.h>
#include <KoPathShape.h>
#include <KoShapeStroke.h>
#include <KoSvgTextShape.h>
#include <KomaComicNodeRoles.h>
#include <commands/kis_image_layer_add_command.h>
#include <kis_command_utils.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_node.h>

#include "flake/kis_shape_layer.h"

namespace KomaBalloon
{

namespace
{
const char configGroup[] = "KomaBalloonTools";

/// Ramer-Douglas-Peucker: the points of @p points that keep its shape within @p tolerance.
QVector<QPointF> simplified(const QVector<QPointF> &points, qreal tolerance)
{
    if (points.size() < 3) {
        return points;
    }
    QVector<bool> keep(points.size(), false);
    keep.first() = keep.last() = true;
    QVector<QPair<int, int>> ranges {{0, int(points.size()) - 1}};
    while (!ranges.isEmpty()) {
        const QPair<int, int> range = ranges.takeLast();
        const QLineF chord(points[range.first], points[range.second]);
        qreal farthest = -1;
        int index = -1;
        for (int i = range.first + 1; i < range.second; ++i) {
            const QPointF d = points[i] - chord.p1();
            const qreal length = chord.length();
            const qreal distance = length > 0
                ? qAbs(chord.dx() * d.y() - chord.dy() * d.x()) / length
                : QLineF(chord.p1(), points[i]).length();
            if (distance > farthest) {
                farthest = distance;
                index = i;
            }
        }
        if (index >= 0 && farthest > tolerance) {
            keep[index] = true;
            ranges.append({range.first, index});
            ranges.append({index, range.second});
        }
    }
    QVector<QPointF> result;
    for (int i = 0; i < points.size(); ++i) {
        if (keep[i]) {
            result.append(points[i]);
        }
    }
    return result;
}

/// Replaces @p shape's outline with @p outline (document coordinates).
void applyOutline(KoPathShape *shape, const QPainterPath &outline)
{
    const QPainterPath local = shape->absoluteTransformation().inverted().map(outline);
    shape->update();
    shape->clear();
    bool open = false;
    for (int i = 0; i < local.elementCount(); ++i) {
        const QPainterPath::Element e = local.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            if (open) {
                shape->closeMerge();
            }
            shape->moveTo(QPointF(e.x, e.y));
            open = true;
            break;
        case QPainterPath::LineToElement:
            shape->lineTo(QPointF(e.x, e.y));
            break;
        case QPainterPath::CurveToElement:
            if (i + 2 < local.elementCount()) {
                const QPainterPath::Element c2 = local.elementAt(i + 1);
                const QPainterPath::Element end = local.elementAt(i + 2);
                shape->curveTo(QPointF(e.x, e.y), QPointF(c2.x, c2.y), QPointF(end.x, end.y));
                i += 2;
            }
            break;
        case QPainterPath::CurveToDataElement:
            break;
        }
    }
    if (open) {
        shape->closeMerge();
    }
    // Moves the shape's origin to its new bounds and tells the text flowing
    // inside it, if any, that it changed.
    shape->normalize();
    shape->update();
}

class ReshapeCommand : public KUndo2Command
{
public:
    ReshapeCommand(KoPathShape *shape, const QPainterPath &outline, const KUndo2MagicString &text)
        : KUndo2Command(text)
        , m_shape(shape)
        , m_before(shape->absoluteTransformation().map(shape->outline()))
        , m_after(outline)
    {
    }

    void redo() override
    {
        applyOutline(m_shape, m_after);
    }

    void undo() override
    {
        applyOutline(m_shape, m_before);
    }

private:
    KoPathShape *m_shape;
    QPainterPath m_before;
    QPainterPath m_after;
};

/// Whether @p point is inside @p shape's outline.
bool contains(KoShape *shape, const QPointF &point)
{
    return shape->absoluteTransformation().map(shape->outline()).contains(point);
}
}

Style Style::fromConfig()
{
    const KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    Style style;
    style.lineWidth = qMax<qreal>(0.0, group.readEntry("LineWidth", style.lineWidth));
    style.lineColor = group.readEntry("LineColor", style.lineColor);
    style.fillColor = group.readEntry("FillColor", style.fillColor);
    return style;
}

void Style::saveToConfig() const
{
    KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    group.writeEntry("LineWidth", lineWidth);
    group.writeEntry("LineColor", lineColor);
    group.writeEntry("FillColor", fillColor);
}

QPainterPath ellipse(const QRectF &rect)
{
    QPainterPath path;
    path.addEllipse(rect.normalized());
    return path;
}

QPainterPath rounded(const QRectF &rect)
{
    const QRectF r = rect.normalized();
    const qreal radius = 0.25 * qMin(r.width(), r.height());
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    return path;
}

QPainterPath freehand(const QVector<QPointF> &points, qreal tolerance)
{
    QVector<QPointF> corners = simplified(points, tolerance);
    if (corners.size() > 3 && QLineF(corners.first(), corners.last()).length() <= tolerance) {
        corners.removeLast();
    }
    QPainterPath path;
    const int count = corners.size();
    if (count < 3) {
        return path;
    }
    // A closed curve through the midpoints of the outline's sides, bending
    // at its corners.
    auto mid = [&](int i) { return (corners[i % count] + corners[(i + 1) % count]) / 2; };
    path.moveTo(mid(0));
    for (int i = 1; i <= count; ++i) {
        path.quadTo(corners[i % count], mid(i));
    }
    path.closeSubpath();
    return path;
}

QPainterPath tail(const QPointF &base, const QPointF &tip, qreal width, bool curved)
{
    const QLineF axis(base, tip);
    QPainterPath path;
    if (axis.length() <= 0) {
        return path;
    }
    const QPointF along = (tip - base) / axis.length();
    const QPointF across(-along.y(), along.x());
    const qreal half = qMax<qreal>(0.0, width) / 2;
    const QPointF left = base + across * half;
    const QPointF right = base - across * half;
    path.moveTo(left);
    if (curved) {
        // Both sides bow the same way, so the tail sweeps to one side.
        const QPointF bow = (base + tip) / 2 + across * (axis.length() * 0.22);
        path.quadTo(bow + across * half * 0.5, tip);
        path.quadTo(bow - across * half * 0.5, right);
    } else {
        path.lineTo(tip);
        path.lineTo(right);
    }
    path.closeSubpath();
    return path;
}

QPainterPath withTail(const QPainterPath &balloon, const QPainterPath &tailPath, const QTransform &booleanSpace)
{
    QPainterPath body = booleanSpace.map(balloon);
    QPainterPath extra = booleanSpace.map(tailPath);
    body.setFillRule(Qt::WindingFill);
    extra.setFillRule(Qt::WindingFill);
    return booleanSpace.inverted().map(body.united(extra).simplified());
}

KoPathShape *createShape(const QPainterPath &outline, const Style &style)
{
    KoPathShape *shape = KoPathShape::createShapeFromPainterPath(outline);
    shape->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(style.fillColor)));
    if (style.lineWidth > 0) {
        KoShapeStrokeSP stroke(new KoShapeStroke(style.lineWidth, style.lineColor));
        stroke->setJoinStyle(Qt::RoundJoin);
        stroke->setCapStyle(Qt::RoundCap);
        shape->setStroke(stroke);
    } else {
        shape->setStroke(KoShapeStrokeModelSP());
    }
    shape->setName(i18nc("A comic speech balloon", "Balloon"));
    return shape;
}

KUndo2Command *addBalloonCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                                 KisNodeSP current, const QPainterPath &outline,
                                 const Style &style, KisNodeSP *createdLayer)
{
    using namespace KomaComicNodeRoles;
    if (!image || outline.isEmpty()) {
        return nullptr;
    }
    KoPathShape *balloon = createShape(outline, style);

    // Draw on the balloon layer being worked on.
    for (KisNodeSP node = current; node; node = node->parent()) {
        if (role(node.data()) == Role::BalloonLayer) {
            if (KisShapeLayer *layer = dynamic_cast<KisShapeLayer*>(node.data())) {
                KUndo2Command *command = new KoAddShapeCommand(balloon, layer);
                command->setText(kundo2_i18n("Add Balloon"));
                return command;
            }
        }
    }

    // Otherwise make one above the layer being worked on. Balloons often
    // cross panel borders, so a frame folder gets it above the folder.
    KisNodeSP above = current ? current : image->root()->lastChild();
    while (above && (above->inherits("KisMask") || owningFrame(above))) {
        above = above->parent();
    }
    if (above && above->parent() && role(above->parent().data()) == Role::Frame) {
        above = above->parent();
    }
    KisNodeSP parent = above && above->parent() ? above->parent() : image->root();
    if (above == image->root()) {
        above = image->root()->lastChild();
    }

    KisShapeLayerSP layer = new KisShapeLayer(shapeController, image,
                                              image->nextLayerName(i18nc("Comic balloon layer", "Balloon")),
                                              OPACITY_OPAQUE_U8);
    setRole(layer.data(), Role::BalloonLayer);

    KisCommandUtils::CompositeCommand *command = new KisCommandUtils::CompositeCommand();
    command->setText(kundo2_i18n("Add Balloon"));
    command->addCommand(new KisImageLayerAddCommand(image, layer, parent, above));
    command->addCommand(new KoAddShapeCommand(balloon, layer.data()));
    if (createdLayer) {
        *createdLayer = layer;
    }
    return command;
}

KoPathShape *balloonAt(KisImageSP image, const QPointF &point)
{
    if (!image) {
        return nullptr;
    }
    QList<KisShapeLayer*> layers;
    KisLayerUtils::recursiveApplyNodes(image->root(), [&layers](KisNodeSP node) {
        if (KomaComicNodeRoles::role(node.data()) == KomaComicNodeRoles::Role::BalloonLayer && node->visible(true)) {
            if (KisShapeLayer *layer = dynamic_cast<KisShapeLayer*>(node.data())) {
                layers.prepend(layer);
            }
        }
    });
    for (KisShapeLayer *layer : layers) {
        QList<KoShape*> shapes = layer->shapes();
        std::sort(shapes.begin(), shapes.end(), [](KoShape *a, KoShape *b) { return a->zIndex() > b->zIndex(); });
        for (KoShape *shape : shapes) {
            // A lettered balloon is the area its text flows in.
            if (KoSvgTextShape *text = dynamic_cast<KoSvgTextShape*>(shape)) {
                for (KoShape *area : text->shapesInside()) {
                    KoPathShape *path = dynamic_cast<KoPathShape*>(area);
                    if (path && contains(path, point)) {
                        return path;
                    }
                }
            } else if (KoPathShape *path = dynamic_cast<KoPathShape*>(shape)) {
                if (contains(path, point)) {
                    return path;
                }
            }
        }
    }
    return nullptr;
}

KUndo2Command *reshapeCommand(KoPathShape *balloon, const QPainterPath &outline, const KUndo2MagicString &text)
{
    if (!balloon || outline.isEmpty()) {
        return nullptr;
    }
    return new ReshapeCommand(balloon, outline, text);
}

}
