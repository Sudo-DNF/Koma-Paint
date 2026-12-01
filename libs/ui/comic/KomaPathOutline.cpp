/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaPathOutline.h"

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

}
