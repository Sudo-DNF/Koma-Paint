/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAEFFECTLINESTOOL_H
#define KOMAEFFECTLINESTOOL_H

#include <QPointer>

#include <KoToolFactoryBase.h>
#include <kis_node.h>
#include <comic/KomaEffectLines.h>
#include <kis_tool.h>
#include <kundo2magicstring.h>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class KisColorButton;

/**
 * The Focus Lines and Speed Lines tools, as in Clip Studio Paint.
 *
 * - Focus lines: drag from the point of interest outwards to size the
 *   clear space around it; Shift makes it a circle.
 * - Speed lines: drag in the direction of motion; Shift keeps to steps of
 *   15 degrees.
 * - Flash: drag from the centre outwards to size the burst; Shift makes it
 *   round.
 *
 * The lines fill the panel of the frame folder being worked on, or the
 * canvas, on a new effect lines layer. With an effect lines layer of the
 * tool's kind selected, its handles move and resize the clear space or turn
 * the lines, and the tool options change its lines.
 */
class KomaEffectLinesTool : public KisTool
{
    Q_OBJECT
public:
    KomaEffectLinesTool(KoCanvasBase *canvas, KomaEffectLines::Kind kind);
    ~KomaEffectLinesTool() override;

    void activate(const QSet<KoShape*> &shapes) override;
    void deactivate() override;

    void beginPrimaryAction(KoPointerEvent *event) override;
    void continuePrimaryAction(KoPointerEvent *event) override;
    void endPrimaryAction(KoPointerEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mouseMoveEvent(KoPointerEvent *event) override;

    void paint(QPainter &gc, const KoViewConverter &converter) override;
    QWidget *createOptionWidget() override;

public Q_SLOTS:
    void canvasResourceChanged(int key, const QVariant &value) override;

private Q_SLOTS:
    void slotNodeChanged(KisNodeSP node);

private:
    enum class Drag {
        None,
        Create,
        Centre,
        RadiusX,
        RadiusY,
        Angle,
    };

    /// The options, which tell apart changes that merge into one undo step.
    enum class Option {
        LineWidth = 1,
        WidthDisarray,
        Gap,
        GapDisarray,
        Length,
        LengthDisarray,
        Angle,
        Anchor,
        Grouping,
        GroupSize,
        GroupGap,
        Color,
        Style,
        OutlineWidth,
    };

    qreal resolution() const;
    qreal viewToDocument(qreal pixels) const;
    /// The selected effect lines layer of this tool's kind, if any.
    KisNodeSP selectedLayer() const;
    /// The selected effect lines layer of this tool's kind, if it can be changed.
    KisNodeSP editedLayer() const;
    /// Tells the user, and returns true, if the selected lines are locked or hidden.
    bool refuseLockedLayer();
    /// Where the handles of @p settings are, in document coordinates.
    QPointF handlePosition(const KomaEffectLines::Settings &settings, Drag handle) const;
    Drag handleAt(const QPointF &point) const;
    /// The settings the drag so far gives.
    KomaEffectLines::Settings draggedSettings() const;
    void updateOverlay();
    void cancel();

    /// Applies @p change to the tool's settings and to the layer being worked on.
    void changeSettings(const KUndo2MagicString &text, Option option,
                        const std::function<void(KomaEffectLines::Settings &)> &change);
    /// Shows the settings of the layer being worked on, or the tool's.
    void showSettings();
    /// The undo text for changing this tool's kind of lines.
    KUndo2MagicString changeText() const;

    KomaEffectLines::Kind m_kind;
    Drag m_drag {Drag::None};
    QPointF m_start;              ///< Document coordinates.
    QPointF m_end;
    Qt::KeyboardModifiers m_modifiers;
    KomaEffectLines::Settings m_before; ///< The edited layer's settings when the drag began.
    QRectF m_lastOverlay;

    QPointer<QDoubleSpinBox> m_lineWidth;
    QPointer<QSpinBox> m_widthDisarray;
    QPointer<QDoubleSpinBox> m_gap;
    QPointer<QSpinBox> m_gapDisarray;
    QPointer<QSpinBox> m_length;
    QPointer<QSpinBox> m_lengthDisarray;
    QPointer<QDoubleSpinBox> m_angle;
    QPointer<QComboBox> m_anchor;
    QPointer<QCheckBox> m_grouping;
    QPointer<QSpinBox> m_groupSize;
    QPointer<QSpinBox> m_groupGap;
    QPointer<KisColorButton> m_color;
    QPointer<QComboBox> m_style;            ///< Flash only.
    QPointer<QDoubleSpinBox> m_outlineWidth; ///< Flash only.
};

class KomaEffectLinesToolFactory : public KoToolFactoryBase
{
public:
    explicit KomaEffectLinesToolFactory(KomaEffectLines::Kind kind);
    KoToolBase *createTool(KoCanvasBase *canvas) override;

    static QString idForKind(KomaEffectLines::Kind kind);

private:
    KomaEffectLines::Kind m_kind;
};

#endif // KOMAEFFECTLINESTOOL_H
