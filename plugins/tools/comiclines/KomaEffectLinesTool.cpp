/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "KomaEffectLinesTool.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QWidget>
#include <QtMath>

#include <klocalizedstring.h>

#include <KisDocument.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoCanvasBase.h>
#include <KoCanvasResourceProvider.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoIcon.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <KomaPaintTokens.h>
#include <kis_canvas2.h>
#include <kis_color_button.h>
#include <kis_cursor.h>
#include <kis_image.h>
#include <kis_node_manager.h>
#include <kundo2command.h>

using namespace KomaEffectLines;

namespace
{
const qreal handleSize = 5.0;    ///< View pixels.
const qreal angleHandleLength = 70.0; ///< View pixels from the centre.

qreal snappedAngle(qreal degrees, bool snap)
{
    return snap ? qRound(degrees / 15.0) * 15.0 : degrees;
}
}

KomaEffectLinesTool::KomaEffectLinesTool(KoCanvasBase *canvas, Kind kind)
    : KisTool(canvas, KisCursor::crossCursor())
    , m_kind(kind)
{
    setObjectName(KomaEffectLinesToolFactory::idForKind(kind));
}

KomaEffectLinesTool::~KomaEffectLinesTool()
{
}

qreal KomaEffectLinesTool::resolution() const
{
    KisImageSP img = image();
    return img && img->xRes() > 0 ? img->xRes() : 1.0;
}

qreal KomaEffectLinesTool::viewToDocument(qreal pixels) const
{
    return canvas()->viewConverter()->viewToDocumentX(pixels);
}

KisNodeSP KomaEffectLinesTool::selectedLayer() const
{
    KisNodeSP node = currentNode();
    bool ok = false;
    const Settings s = settings(node, &ok);
    return ok && s.kind == m_kind ? node : KisNodeSP();
}

KisNodeSP KomaEffectLinesTool::editedLayer() const
{
    KisNodeSP node = selectedLayer();
    return node && node->isEditable(true) ? node : KisNodeSP();
}

bool KomaEffectLinesTool::refuseLockedLayer()
{
    if (!selectedLayer() || editedLayer()) {
        return false;
    }
    if (KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas())) {
        kisCanvas->viewManager()->showFloatingMessage(
            i18n("These lines are locked or hidden, so they cannot be changed."), QIcon());
    }
    return true;
}

void KomaEffectLinesTool::activate(const QSet<KoShape*> &shapes)
{
    KisTool::activate(shapes);
    if (KisImageSP img = image()) {
        connect(img.data(), &KisImage::sigNodeChanged, this, &KomaEffectLinesTool::slotNodeChanged,
                Qt::UniqueConnection);
    }
    showSettings();
    updateOverlay();
}

void KomaEffectLinesTool::deactivate()
{
    if (KisImageSP img = image()) {
        disconnect(img.data(), &KisImage::sigNodeChanged, this, &KomaEffectLinesTool::slotNodeChanged);
    }
    cancel();
    m_lastOverlay = QRectF();
    KisTool::deactivate();
}

void KomaEffectLinesTool::canvasResourceChanged(int key, const QVariant &value)
{
    KisTool::canvasResourceChanged(key, value);
    if (key == KoCanvasResource::CurrentKritaNode && isActive()) {
        cancel();
        showSettings();
        updateOverlay();
    }
}

void KomaEffectLinesTool::slotNodeChanged(KisNodeSP node)
{
    // Undo and redo change the lines without the tool; show what they are now.
    if (node && node == selectedLayer() && m_drag == Drag::None) {
        showSettings();
        updateOverlay();
    }
}

QPointF KomaEffectLinesTool::handlePosition(const Settings &s, Drag handle) const
{
    switch (handle) {
    case Drag::Centre:
        return isRadial(s.kind) ? s.centre : s.area.center();
    case Drag::RadiusX:
        return s.centre + QPointF(s.radii.width(), 0);
    case Drag::RadiusY:
        return s.centre + QPointF(0, s.radii.height());
    case Drag::Angle: {
        const qreal a = qDegreesToRadians(s.angle);
        return s.area.center() + QPointF(qCos(a), qSin(a)) * viewToDocument(angleHandleLength);
    }
    case Drag::None:
    case Drag::Create:
        break;
    }
    return QPointF();
}

KomaEffectLinesTool::Drag KomaEffectLinesTool::handleAt(const QPointF &point) const
{
    KisNodeSP layer = editedLayer();
    if (!layer) {
        return Drag::None;
    }
    const Settings s = settings(layer);
    const qreal reach = viewToDocument(handleSize * 2);
    const QList<Drag> handles = isRadial(m_kind) ? QList<Drag>{Drag::RadiusX, Drag::RadiusY, Drag::Centre}
                                                      : QList<Drag>{Drag::Angle};
    for (Drag handle : handles) {
        if (QLineF(handlePosition(s, handle), point).length() <= reach) {
            return handle;
        }
    }
    return Drag::None;
}

Settings KomaEffectLinesTool::draggedSettings() const
{
    const bool shift = m_modifiers & Qt::ShiftModifier;
    const QPointF delta = m_end - m_start;
    Settings s = m_before;
    switch (m_drag) {
    case Drag::Create:
        if (isRadial(m_kind)) {
            s.centre = m_start;
            s.radii = QSizeF(qAbs(delta.x()), qAbs(delta.y()));
            if (shift) {
                const qreal radius = qMax(s.radii.width(), s.radii.height());
                s.radii = QSizeF(radius, radius);
            }
        } else {
            s.angle = snappedAngle(qRadiansToDegrees(qAtan2(delta.y(), delta.x())), shift);
        }
        break;
    case Drag::Centre:
        s.centre = m_before.centre + delta;
        break;
    case Drag::RadiusX:
    case Drag::RadiusY: {
        const bool horizontal = m_drag == Drag::RadiusX;
        const qreal radius = horizontal ? qAbs(m_end.x() - s.centre.x()) : qAbs(m_end.y() - s.centre.y());
        if (shift) {
            s.radii = QSizeF(radius, radius);
        } else if (horizontal) {
            s.radii.setWidth(radius);
        } else {
            s.radii.setHeight(radius);
        }
        break;
    }
    case Drag::Angle: {
        const QPointF fromCentre = m_end - s.area.center();
        s.angle = snappedAngle(qRadiansToDegrees(qAtan2(fromCentre.y(), fromCentre.x())), shift);
        break;
    }
    case Drag::None:
        break;
    }
    return s;
}

void KomaEffectLinesTool::beginPrimaryAction(KoPointerEvent *event)
{
    KisImageSP img = image();
    if (!img) {
        event->ignore();
        return;
    }
    m_start = m_end = event->point;
    m_modifiers = event->modifiers();
    m_drag = handleAt(event->point);
    if (m_drag != Drag::None) {
        m_before = settings(editedLayer());
    } else {
        m_drag = Drag::Create;
        m_before = Settings::fromConfig(m_kind, resolution());
        m_before.area = defaultArea(img, currentNode());
        m_before.seed = QRandomGenerator::global()->generate();
    }
    setMode(KisTool::PAINT_MODE);
    updateOverlay();
}

void KomaEffectLinesTool::continuePrimaryAction(KoPointerEvent *event)
{
    if (m_drag == Drag::None) {
        return;
    }
    m_end = event->point;
    m_modifiers = event->modifiers();
    updateOverlay();
}

void KomaEffectLinesTool::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    if (m_drag == Drag::None) {
        return;
    }
    const Drag drag = std::exchange(m_drag, Drag::None);
    setMode(KisTool::HOVER_MODE);

    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
    KisImageSP img = image();
    if (!kisCanvas || !kisCanvas->imageView() || !img
        || QLineF(m_start, m_end).length() < viewToDocument(4.0)) {
        updateOverlay();
        return;
    }
    m_drag = drag;
    const Settings s = draggedSettings();
    m_drag = Drag::None;

    if (drag == Drag::Create) {
        KisNodeSP layer;
        if (KUndo2Command *command = addLayerCommand(img, kisCanvas->imageView()->document()->shapeController(),
                                                     currentNode(), s, &layer)) {
            canvas()->addCommand(command);
            // Select the new lines, so their handles and options edit them.
            kisCanvas->viewManager()->nodeManager()->slotNonUiActivatedNode(layer);
        }
    } else if (KisNodeSP layer = editedLayer()) {
        if (KUndo2Command *command = changeCommand(layer, s, changeText())) {
            canvas()->addCommand(command);
        }
    }
    updateOverlay();
}

void KomaEffectLinesTool::mouseMoveEvent(KoPointerEvent *event)
{
    if (m_drag == Drag::None) {
        const Drag hovered = handleAt(event->point);
        useCursor(hovered == Drag::None ? KisCursor::crossCursor()
                  : hovered == Drag::Centre ? KisCursor::moveCursor()
                                            : KisCursor::pointingHandCursor());
    }
    KisTool::mouseMoveEvent(event);
}

void KomaEffectLinesTool::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && m_drag != Drag::None) {
        cancel();
        event->accept();
        return;
    }
    KisTool::keyPressEvent(event);
}

void KomaEffectLinesTool::cancel()
{
    if (m_drag != Drag::None) {
        m_drag = Drag::None;
        setMode(KisTool::HOVER_MODE);
    }
    updateOverlay();
}

void KomaEffectLinesTool::updateOverlay()
{
    QRectF now;
    if (m_drag != Drag::None) {
        now = draggedSettings().area;
    }
    if (KisNodeSP layer = editedLayer()) {
        const Settings s = settings(layer);
        now |= s.area;
        if (isRadial(s.kind)) {
            now |= QRectF(s.centre - QPointF(s.radii.width(), s.radii.height()), s.radii * 2);
        }
    }
    const qreal margin = viewToDocument(angleHandleLength + handleSize * 3);
    if (!now.isEmpty()) {
        now.adjust(-margin, -margin, margin, margin);
    }
    canvas()->updateCanvas(m_lastOverlay | now);
    m_lastOverlay = now;
}

void KomaEffectLinesTool::paint(QPainter &gc, const KoViewConverter &converter)
{
    const KomaPaint::Theme t = KomaPaint::themeFor(qApp->palette());
    const QTransform toView = converter.documentToView();
    gc.save();
    gc.setRenderHint(QPainter::Antialiasing);

    if (m_drag != Drag::None) {
        // The lines as they will be drawn.
        const Settings s = draggedSettings();
        QColor preview = t.pulse;
        preview.setAlphaF(0.45);
        gc.setPen(Qt::NoPen);
        gc.setBrush(preview);
        gc.setClipRect(toView.mapRect(s.area));
        gc.drawPath(toView.map(generate(s)));
        gc.setClipping(false);
    }

    const Settings s = m_drag != Drag::None ? draggedSettings() : settings(editedLayer());
    if (m_drag != Drag::None || editedLayer()) {
        gc.setBrush(Qt::NoBrush);
        gc.setPen(QPen(t.pulse, 1.5, Qt::DashLine));
        if (isRadial(m_kind)) {
            gc.drawEllipse(toView.map(s.centre), toView.map(QLineF(0, 0, s.radii.width(), 0)).length(),
                           toView.map(QLineF(0, 0, 0, s.radii.height())).length());
        } else {
            gc.drawLine(toView.map(handlePosition(s, Drag::Centre)), toView.map(handlePosition(s, Drag::Angle)));
        }
        if (m_drag != Drag::Create) {
            gc.setPen(QPen(t.pulse, 1.5));
            gc.setBrush(t.surface);
            const QList<Drag> handles = isRadial(m_kind) ? QList<Drag>{Drag::Centre, Drag::RadiusX, Drag::RadiusY}
                                                              : QList<Drag>{Drag::Angle};
            for (Drag handle : handles) {
                gc.drawEllipse(toView.map(handlePosition(s, handle)), handleSize, handleSize);
            }
        }
    }
    gc.restore();
}

void KomaEffectLinesTool::changeSettings(const KUndo2MagicString &text, Option option,
                                         const std::function<void(Settings &)> &change)
{
    if (refuseLockedLayer()) {
        // Show the lines' settings again in place of the refused change.
        QMetaObject::invokeMethod(this, [this]() { showSettings(); }, Qt::QueuedConnection);
        return;
    }
    Settings tool = Settings::fromConfig(m_kind, resolution());
    change(tool);
    tool.saveToConfig(resolution());

    if (KisNodeSP layer = editedLayer()) {
        Settings s = settings(layer);
        change(s);
        // Steps of one option, such as spin box arrows, are one undo step.
        if (KUndo2Command *command = changeCommand(layer, s, text, int(option))) {
            canvas()->addCommand(command);
        }
        updateOverlay();
    }
}

void KomaEffectLinesTool::showSettings()
{
    if (!m_lineWidth) {
        return;
    }
    const qreal pixel = 1.0 / resolution();
    KisNodeSP layer = selectedLayer();
    const Settings s = layer ? settings(layer) : Settings::fromConfig(m_kind, resolution());
    const bool focus = isRadial(m_kind);

    auto set = [](auto *widget, auto value) {
        const QSignalBlocker blocker(widget);
        widget->setValue(value);
    };
    set(m_lineWidth.data(), s.lineWidth / pixel);
    set(m_widthDisarray.data(), qRound(s.widthDisarray * 100));
    set(m_gap.data(), focus ? s.gap : s.gap / pixel);
    set(m_gapDisarray.data(), qRound(s.gapDisarray * 100));
    set(m_length.data(), qRound(s.length * 100));
    set(m_lengthDisarray.data(), qRound(s.lengthDisarray * 100));
    set(m_groupSize.data(), s.groupSize);
    set(m_groupGap.data(), s.groupGap);
    {
        const QSignalBlocker blocker(m_grouping.data());
        m_grouping->setChecked(s.grouping);
    }
    m_groupSize->setEnabled(s.grouping);
    m_groupGap->setEnabled(s.grouping);
    if (m_angle) {
        set(m_angle.data(), s.angle);
        const QSignalBlocker blocker(m_anchor.data());
        m_anchor->setCurrentIndex(int(s.anchor));
    }
    {
        const QSignalBlocker blocker(m_color.data());
        m_color->setColor(KoColor(s.color, KoColorSpaceRegistry::instance()->rgb8()));
    }
    if (m_style) {
        {
            const QSignalBlocker blocker(m_style.data());
            m_style->setCurrentIndex(s.outlined ? 1 : 0);
        }
        set(m_outlineWidth.data(), s.outlineWidth / pixel);
        m_outlineWidth->setEnabled(s.outlined);
    }
}

KUndo2MagicString KomaEffectLinesTool::changeText() const
{
    switch (m_kind) {
    case Kind::Focus:
        return kundo2_i18n("Change Focus Lines");
    case Kind::Speed:
        return kundo2_i18n("Change Speed Lines");
    case Kind::Flash:
        return kundo2_i18n("Change Flash");
    }
    return KUndo2MagicString();
}

QWidget *KomaEffectLinesTool::createOptionWidget()
{
    const bool focus = isRadial(m_kind);
    const bool flash = m_kind == Kind::Flash;
    QWidget *widget = new QWidget();
    widget->setObjectName(KomaEffectLinesToolFactory::idForKind(m_kind) + QStringLiteral(" option widget"));
    QFormLayout *layout = new QFormLayout(widget);
    const KUndo2MagicString text = changeText();

    if (flash) {
        m_style = new QComboBox(widget);
        m_style->addItem(i18nc("Flash style", "Lines"));
        m_style->addItem(i18nc("Flash style", "Outlined burst"));
        m_style->setToolTip(i18n("Lines: filled spikes.\nOutlined burst: one white burst with an outline, a sea urchin flash."));
        layout->addRow(i18n("Style:"), m_style);
        m_outlineWidth = new QDoubleSpinBox(widget);
        m_outlineWidth->setRange(0.5, 200.0);
        m_outlineWidth->setDecimals(1);
        m_outlineWidth->setSuffix(i18nc("Pixels unit suffix", " px"));
        m_outlineWidth->setToolTip(i18n("Width of an outlined burst's outline."));
        layout->addRow(i18n("Outline width:"), m_outlineWidth);
        connect(m_style.data(), QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, text](int index) {
            m_outlineWidth->setEnabled(index == 1);
            changeSettings(text, Option::Style, [&](Settings &s) { s.outlined = index == 1; });
        });
        connect(m_outlineWidth.data(), QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, text](double value) {
            const qreal pixel = 1.0 / resolution();
            changeSettings(text, Option::OutlineWidth, [&](Settings &s) { s.outlineWidth = value * pixel; });
        });
    }

    auto percent = [&](Option option, const QString &label, const QString &tip, int minimum, auto apply) {
        QSpinBox *box = new QSpinBox(widget);
        box->setRange(minimum, 100);
        box->setSuffix(i18nc("Percent unit suffix", " %"));
        box->setToolTip(tip);
        connect(box, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, text, option, apply](int value) {
            changeSettings(text, option, [&](Settings &s) { apply(s, value / 100.0); });
        });
        layout->addRow(label, box);
        return box;
    };

    m_lineWidth = new QDoubleSpinBox(widget);
    m_lineWidth->setRange(0.5, 500.0);
    m_lineWidth->setDecimals(1);
    m_lineWidth->setSuffix(i18nc("Pixels unit suffix", " px"));
    m_lineWidth->setToolTip(i18n("Width of a line at its thick end."));
    connect(m_lineWidth.data(), QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, text](double value) {
        const qreal pixel = 1.0 / resolution();
        changeSettings(text, Option::LineWidth, [&](Settings &s) { s.lineWidth = value * pixel; });
    });
    layout->addRow(i18n("Line width:"), m_lineWidth);
    m_widthDisarray = percent(Option::WidthDisarray, i18n("Width variation:"), i18n("How much the lines' widths vary."), 0,
                              [](Settings &s, qreal v) { s.widthDisarray = v; });

    m_gap = new QDoubleSpinBox(widget);
    if (focus) {
        m_gap->setRange(0.1, 30.0);
        m_gap->setDecimals(1);
        m_gap->setSingleStep(0.1);
        m_gap->setSuffix(i18nc("Degrees unit suffix", "°"));
        m_gap->setToolTip(i18n("Angle between neighbouring lines."));
    } else {
        m_gap->setRange(1.0, 2000.0);
        m_gap->setDecimals(0);
        m_gap->setSuffix(i18nc("Pixels unit suffix", " px"));
        m_gap->setToolTip(i18n("Distance between neighbouring lines."));
    }
    connect(m_gap.data(), QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, text, focus](double value) {
        const qreal pixel = 1.0 / resolution();
        changeSettings(text, Option::Gap, [&](Settings &s) { s.gap = focus ? value : value * pixel; });
    });
    layout->addRow(i18n("Gap:"), m_gap);
    m_gapDisarray = percent(Option::GapDisarray, i18n("Gap variation:"), i18n("How much the gaps between lines vary."), 0,
                            [](Settings &s, qreal v) { s.gapDisarray = v; });

    m_length = percent(Option::Length, i18n("Length:"),
                       flash ? i18n("How long the spikes are, as a part of the flash's radius.")
                       : focus ? i18n("How far the lines reach in from the edge towards the clear space.")
                               : i18n("How much of the area the lines cross."),
                       5, [](Settings &s, qreal v) { s.length = v; });
    m_lengthDisarray = percent(Option::LengthDisarray, i18n("Length variation:"), i18n("How much the lines' lengths vary."), 0,
                               [](Settings &s, qreal v) { s.lengthDisarray = v; });

    if (m_kind == Kind::Speed) {
        m_angle = new QDoubleSpinBox(widget);
        m_angle->setRange(-360.0, 360.0);
        m_angle->setDecimals(1);
        m_angle->setWrapping(true);
        m_angle->setSuffix(i18nc("Degrees unit suffix", "°"));
        m_angle->setToolTip(i18n("Direction of the lines. 0° runs left to right, 90° top to bottom."));
        connect(m_angle.data(), QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, text](double value) {
            changeSettings(text, Option::Angle, [&](Settings &s) { s.angle = value; });
        });
        layout->addRow(i18n("Angle:"), m_angle);

        m_anchor = new QComboBox(widget);
        m_anchor->addItem(i18nc("Where speed lines sit", "Start"));
        m_anchor->addItem(i18nc("Where speed lines sit", "Middle"));
        m_anchor->addItem(i18nc("Where speed lines sit", "End"));
        m_anchor->setToolTip(i18n("Start: lines come in from the edge they start at.\n"
                                  "Middle: lines are pointed at both ends, anywhere along the area.\n"
                                  "End: lines run up to the edge they go to."));
        connect(m_anchor.data(), QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, text](int index) {
            changeSettings(text, Option::Anchor, [&](Settings &s) { s.anchor = Anchor(index); });
        });
        layout->addRow(i18n("Position:"), m_anchor);
    }

    m_grouping = new QCheckBox(i18n("Draw in bunches"), widget);
    m_grouping->setToolTip(i18n("Draw the lines in bunches with empty space between them."));
    layout->addRow(m_grouping);
    m_groupSize = new QSpinBox(widget);
    m_groupSize->setRange(1, 200);
    m_groupSize->setToolTip(i18n("Lines in each bunch."));
    layout->addRow(i18n("Lines per bunch:"), m_groupSize);
    m_groupGap = new QSpinBox(widget);
    m_groupGap->setRange(0, 200);
    m_groupGap->setToolTip(i18n("Space between bunches, as a number of missing lines."));
    layout->addRow(i18n("Bunch gap:"), m_groupGap);
    connect(m_grouping.data(), &QCheckBox::toggled, this, [this, text](bool on) {
        m_groupSize->setEnabled(on);
        m_groupGap->setEnabled(on);
        changeSettings(text, Option::Grouping, [&](Settings &s) { s.grouping = on; });
    });
    connect(m_groupSize.data(), QOverload<int>::of(&QSpinBox::valueChanged), this, [this, text](int value) {
        changeSettings(text, Option::GroupSize, [&](Settings &s) { s.groupSize = value; });
    });
    connect(m_groupGap.data(), QOverload<int>::of(&QSpinBox::valueChanged), this, [this, text](int value) {
        changeSettings(text, Option::GroupGap, [&](Settings &s) { s.groupGap = value; });
    });

    m_color = new KisColorButton(widget);
    connect(m_color.data(), &KisColorButton::changed, this, [this, text](const KoColor &value) {
        const QColor color = value.toQColor();
        changeSettings(text, Option::Color, [&](Settings &s) { s.color = color; });
    });
    layout->addRow(i18n("Color:"), m_color);

    QPushButton *shuffle = new QPushButton(i18n("Shuffle Lines"), widget);
    shuffle->setToolTip(i18n("Draw the selected lines again with new variation."));
    connect(shuffle, &QPushButton::clicked, this, [this, text]() {
        KisNodeSP layer = editedLayer();
        if (refuseLockedLayer() || !layer) {
            return;
        }
        Settings s = settings(layer);
        s.seed = QRandomGenerator::global()->generate();
        if (KUndo2Command *command = changeCommand(layer, s, text)) {
            canvas()->addCommand(command);
        }
    });
    layout->addRow(shuffle);

    showSettings();
    return widget;
}

KomaEffectLinesToolFactory::KomaEffectLinesToolFactory(Kind kind)
    : KoToolFactoryBase(idForKind(kind))
    , m_kind(kind)
{
    setSection(ToolBoxSection::Shape);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    switch (kind) {
    case Kind::Focus:
        setToolTip(i18n("Focus Lines"));
        setIconName(koIconNameCStr("tool_focus_lines"));
        setPriority(44);
        break;
    case Kind::Speed:
        setToolTip(i18n("Speed Lines"));
        setIconName(koIconNameCStr("tool_speed_lines"));
        setPriority(45);
        break;
    case Kind::Flash:
        setToolTip(i18n("Flash"));
        setIconName(koIconNameCStr("tool_flash"));
        setPriority(46);
        break;
    }
}

KoToolBase *KomaEffectLinesToolFactory::createTool(KoCanvasBase *canvas)
{
    return new KomaEffectLinesTool(canvas, m_kind);
}

QString KomaEffectLinesToolFactory::idForKind(Kind kind)
{
    switch (kind) {
    case Kind::Focus:
        return QStringLiteral("KomaFocusLines");
    case Kind::Speed:
        return QStringLiteral("KomaSpeedLines");
    case Kind::Flash:
        return QStringLiteral("KomaFlash");
    }
    return QString();
}
