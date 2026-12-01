/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMABALLOONTOOL_H
#define KOMABALLOONTOOL_H

#include <QPainterPath>
#include <QVector>

#include <KoToolFactoryBase.h>
#include <kis_tool.h>

class KoPathShape;

/**
 * The Balloon tools, as in Clip Studio Paint.
 *
 * - Ellipse balloon and Rounded balloon: drag to draw a balloon; Shift
 *   makes it a circle or square.
 * - Balloon pen: draw a balloon's outline freehand.
 * - Ellipse balloons can have a cloud outline (thoughts) or a spiky one
 *   (shouts).
 * - Balloon tail: drag from inside a balloon to where the tail points; a
 *   thought tail is a trail of shrinking bubbles.
 *
 * Balloons go on a balloon layer, made when the current layer is not one.
 * Text typed into a balloon with the Text tool is centred in it. Each
 * action is one undo step.
 */
class KomaBalloonTool : public KisTool
{
    Q_OBJECT
public:
    enum class Mode {
        Ellipse,
        Rounded,
        Pen,
        Tail,
    };

    KomaBalloonTool(KoCanvasBase *canvas, Mode mode);
    ~KomaBalloonTool() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void deactivate() override;

    void paint(QPainter &gc, const KoViewConverter &converter) override;
    QWidget *createOptionWidget() override;

private:
    qreal pixelSize() const;
    QRectF dragRect(Qt::KeyboardModifiers modifiers) const;
    QPainterPath balloonOutline() const;
    QPainterPath previewPath() const;
    void updatePreview();
    void cancel();
    /// Whether the Balloon Tail tool draws thought bubbles.
    bool thoughtTail() const;

    Mode m_mode;
    bool m_dragging {false};
    QPointF m_start;              ///< Document coordinates.
    QPointF m_end;
    Qt::KeyboardModifiers m_modifiers;
    QVector<QPointF> m_trail;     ///< Balloon pen outline so far.
    KoPathShape *m_balloon {nullptr}; ///< Balloon getting a tail.
    QRectF m_lastPreview;
};

class KomaBalloonToolFactory : public KoToolFactoryBase
{
public:
    explicit KomaBalloonToolFactory(KomaBalloonTool::Mode mode);
    KoToolBase *createTool(KoCanvasBase *canvas) override;

    static QString idForMode(KomaBalloonTool::Mode mode);

private:
    KomaBalloonTool::Mode m_mode;
};

#endif // KOMABALLOONTOOL_H
