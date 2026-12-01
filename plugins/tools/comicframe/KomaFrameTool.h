/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAFRAMETOOL_H
#define KOMAFRAMETOOL_H

#include <QPainterPath>
#include <QVector>

#include <KoToolFactoryBase.h>
#include <kis_tool.h>

#include <comic/KomaFrameFolder.h>

/**
 * The Frame Border tools, as in Clip Studio Paint.
 *
 * - Rectangle frame: drag to add a frame border folder with a rectangular
 *   panel. Edges snap to the canvas, its inner border and nearby panels.
 * - Polyline frame: click the corners of a panel; double-click, press
 *   Enter or click the first corner to finish, Escape to cancel.
 * - Frame border pen: draw a panel's outline freehand.
 * - Divide frame: drag across panels to divide them, leaving a gutter.
 *   Shift keeps the cut horizontal or vertical.
 *
 * Each action is one undo step.
 */
class KomaFrameTool : public KisTool
{
    Q_OBJECT
public:
    enum class Mode {
        Rectangle,
        Polyline,
        Divide,
        Pen,
    };

    KomaFrameTool(KoCanvasBase *canvas, Mode mode);
    ~KomaFrameTool() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void beginPrimaryDoubleClickAction(KoPointerEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void deactivate() override;

    void paint(QPainter &gc, const KoViewConverter &converter) override;
    QWidget *createOptionWidget() override;

private:
    /// Document units per image pixel.
    qreal pixelSize() const;
    /// The rectangle from @p a to @p b, its edges snapped when snapping is on.
    QRectF snappedRect(const QPointF &a, const QPointF &b) const;
    /// @p point moved onto the horizontal or vertical through @p from.
    static QPointF straightened(const QPointF &from, const QPointF &point);
    void addFrame(const QPainterPath &panel);
    void finishPolyline();
    void cancel();
    /// Repaints the area the preview covers now and covered before.
    void updatePreview();
    QPainterPath previewPath() const;
    qreal gutterFor(const QLineF &line) const;

    Mode m_mode;
    bool m_dragging {false};
    QPointF m_start;           ///< Document coordinates.
    QPointF m_end;
    QVector<QPointF> m_corners; ///< Polyline corners placed so far.
    QVector<QPointF> m_trail;   ///< Frame border pen outline so far.
    QRectF m_lastPreview;
};

class KomaFrameToolFactory : public KoToolFactoryBase
{
public:
    explicit KomaFrameToolFactory(KomaFrameTool::Mode mode);
    KoToolBase *createTool(KoCanvasBase *canvas) override;

    static QString idForMode(KomaFrameTool::Mode mode);

private:
    KomaFrameTool::Mode m_mode;
};

#endif // KOMAFRAMETOOL_H
