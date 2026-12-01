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

#include "KomaPathOutline.h"

#include <cmath>
#include "flake/kis_shape_layer.h"

namespace KomaBalloon
{

namespace
{
const char configGroup[] = "KomaBalloonTools";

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
        KomaPathOutline::setOutline(m_shape, m_after);
    }

    void undo() override
    {
        KomaPathOutline::setOutline(m_shape, m_before);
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

namespace
{
/// Points around the ellipse in @p rect about @p spacing apart, starting at the top.
QVector<QPointF> aroundEllipse(const QRectF &rect, qreal spacing)
{
    const QPointF centre = rect.center();
    const qreal rx = rect.width() / 2;
    const qreal ry = rect.height() / 2;
    // Ramanujan's approximation of the perimeter.
    const qreal perimeter = M_PI * (3 * (rx + ry) - std::sqrt((3 * rx + ry) * (rx + 3 * ry)));
    const int count = qMax(6, qRound(perimeter / qMax<qreal>(spacing, 1e-3)));
    QVector<QPointF> points;
    for (int i = 0; i < count; ++i) {
        const qreal a = 2 * M_PI * i / count - M_PI / 2;
        points.append(centre + QPointF(rx * qCos(a), ry * qSin(a)));
    }
    return points;
}
}

QPainterPath cloud(const QRectF &rect, qreal bump)
{
    const QRectF r = rect.normalized();
    // The bumps bulge out of the ellipse, so it sits a little inside the rectangle.
    const qreal bulge = qMin(bump * 0.45, qMin(r.width(), r.height()) * 0.2);
    const QRectF inner = r.adjusted(bulge, bulge, -bulge, -bulge);
    const QVector<QPointF> points = aroundEllipse(inner, bump);
    QPainterPath path;
    if (points.size() < 3) {
        path.addEllipse(r);
        return path;
    }
    const QPointF centre = inner.center();
    path.moveTo(points.first());
    for (int i = 0; i < points.size(); ++i) {
        const QPointF from = points[i];
        const QPointF to = points[(i + 1) % points.size()];
        const QPointF middle = (from + to) / 2;
        QPointF outwards = middle - centre;
        const qreal length = std::hypot(outwards.x(), outwards.y());
        outwards = length > 0 ? outwards / length : QPointF(0, -1);
        // Two control points far out make each bump nearly a half circle.
        const qreal reach = QLineF(from, to).length() * 0.65;
        path.cubicTo(from + outwards * reach, to + outwards * reach, to);
    }
    path.closeSubpath();
    return path;
}

QPainterPath spiky(const QRectF &rect, qreal spike)
{
    const QRectF r = rect.normalized();
    const qreal depth = qMin(r.width(), r.height()) * 0.14;
    const QRectF inner = r.adjusted(depth, depth, -depth, -depth);
    const QVector<QPointF> outer = aroundEllipse(r, spike);
    QPainterPath path;
    if (outer.size() < 3) {
        path.addEllipse(r);
        return path;
    }
    const QPointF centre = r.center();
    const qreal irx = inner.width() / 2;
    const qreal iry = inner.height() / 2;
    for (int i = 0; i < outer.size(); ++i) {
        // Every other point reaches a little less far, so the points look drawn.
        const qreal reach = (i % 2) ? 0.92 : 1.0;
        const QPointF point = centre + (outer[i] - centre) * reach;
        const qreal a = 2 * M_PI * (i + 0.5) / outer.size() - M_PI / 2;
        const QPointF valley = centre + QPointF(irx * qCos(a), iry * qSin(a));
        if (i == 0) {
            path.moveTo(point);
        } else {
            path.lineTo(point);
        }
        path.lineTo(valley);
    }
    path.closeSubpath();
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
    QVector<QPointF> corners = KomaPathOutline::simplified(points, tolerance);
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

QList<QPainterPath> thoughtBubbles(const QPainterPath &balloon, const QPointF &base, const QPointF &tip, qreal width)
{
    QList<QPainterPath> bubbles;
    const QLineF line(base, tip);
    if (line.length() <= 0 || width <= 0) {
        return bubbles;
    }
    // Where the line leaves the balloon.
    qreal t = 0;
    const qreal step = 1.0 / qMax(8, int(line.length()));
    while (t < 1 && balloon.contains(line.pointAt(t))) {
        t += step;
    }
    const QPointF start = line.pointAt(qMin(t, 1.0));
    const qreal reach = QLineF(start, tip).length();
    if (reach <= 0) {
        return bubbles;
    }
    const QPointF along = (tip - start) / reach;

    // Three or four bubbles, each smaller, with a gap between them.
    qreal size = width;
    qreal travelled = size * 0.25;
    while (bubbles.size() < 4 && travelled + size <= reach + size * 0.5) {
        const QPointF centre = start + along * (travelled + size / 2);
        QPainterPath bubble;
        bubble.addEllipse(centre, size / 2, size * 0.38);
        bubbles.append(bubble);
        travelled += size + size * 0.3;
        size *= 0.62;
        if (size < width * 0.15) {
            break;
        }
    }
    return bubbles;
}

KUndo2Command *addBubblesCommand(KoPathShape *balloon, const QList<QPainterPath> &bubbles)
{
    KoShapeContainer *layer = balloon ? balloon->parent() : nullptr;
    if (!layer || bubbles.isEmpty()) {
        return nullptr;
    }
    KUndo2Command *command = new KUndo2Command(kundo2_i18n("Add Thought Tail"));
    for (const QPainterPath &outline : bubbles) {
        KoPathShape *bubble = KoPathShape::createShapeFromPainterPath(outline);
        bubble->setBackground(balloon->background());
        bubble->setStroke(balloon->stroke());
        bubble->setName(i18nc("A thought balloon's tail bubble", "Thought Bubble"));
        new KoAddShapeCommand(bubble, layer, command);
    }
    return command;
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
                                              nextLayerName(image->root(), i18nc("Comic balloon layer", "Balloon")),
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
        if (KomaComicNodeRoles::role(node.data()) == KomaComicNodeRoles::Role::BalloonLayer && node->isEditable(true)) {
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
