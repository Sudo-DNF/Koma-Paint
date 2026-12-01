/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAPATHOUTLINE_H
#define KOMAPATHOUTLINE_H

#include <QPainterPath>
#include <QVector>

#include "kritaui_export.h"

class KoPathShape;

namespace KomaPathOutline
{

/**
 * Replaces @p shape's outline with @p outline (document coordinates),
 * keeping the shape's look, and tells anything that depends on its
 * outline, such as text flowing inside it, that it changed.
 */
KRITAUI_EXPORT void setOutline(KoPathShape *shape, const QPainterPath &outline);

/// The points of @p points that keep its shape within @p tolerance (Ramer-Douglas-Peucker).
KRITAUI_EXPORT QVector<QPointF> simplified(const QVector<QPointF> &points, qreal tolerance);

}

#endif // KOMAPATHOUTLINE_H
