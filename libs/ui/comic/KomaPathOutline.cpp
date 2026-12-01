/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaPathOutline.h"

#include <QLineF>
#include <QPair>

#include <KoPathShape.h>

namespace KomaPathOutline
{

void setOutline(KoPathShape *shape, const QPainterPath &outline)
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

}
