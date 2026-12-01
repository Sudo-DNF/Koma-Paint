/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "KomaBalloonTool.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QSpinBox>
#include <QWidget>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <KisDocument.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoCanvasBase.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoIcon.h>
#include <KoPathShape.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <KomaPaintTokens.h>
#include <comic/KomaBalloon.h>
#include <kis_canvas2.h>
#include <kis_color_button.h>
#include <kis_cursor.h>
#include <kis_image.h>
#include <krita_utils.h>
#include <kundo2command.h>

namespace
{
const char configGroup[] = "KomaBalloonTools";

KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(configGroup);
}
}

KomaBalloonTool::KomaBalloonTool(KoCanvasBase *canvas, Mode mode)
    : KisTool(canvas, KisCursor::crossCursor())
    , m_mode(mode)
{
    setObjectName(KomaBalloonToolFactory::idForMode(mode));
}

KomaBalloonTool::~KomaBalloonTool()
{
}

qreal KomaBalloonTool::pixelSize() const
{
    KisImageSP img = image();
    return img && img->xRes() > 0 ? 1.0 / img->xRes() : 1.0;
}

QRectF KomaBalloonTool::dragRect(Qt::KeyboardModifiers modifiers) const
{
    QPointF end = m_end;
    if (modifiers & Qt::ShiftModifier) {
        // A circle or a square.
        const QPointF delta = m_end - m_start;
        const qreal side = qMax(qAbs(delta.x()), qAbs(delta.y()));
        end = m_start + QPointF(delta.x() < 0 ? -side : side, delta.y() < 0 ? -side : side);
    }
    return QRectF(m_start, end).normalized();
}

QPainterPath KomaBalloonTool::balloonOutline() const
{
    switch (m_mode) {
    case Mode::Ellipse: {
        const QRectF rect = dragRect(m_modifiers);
        const qreal size = settings().readEntry("BumpSize", 60) * pixelSize();
        switch (KomaBalloon::Outline(settings().readEntry("EllipseOutline", 0))) {
        case KomaBalloon::Outline::Cloud:
            return KomaBalloon::cloud(rect, size);
        case KomaBalloon::Outline::Spiky:
            return KomaBalloon::spiky(rect, size);
        case KomaBalloon::Outline::Smooth:
            break;
        }
        return KomaBalloon::ellipse(rect);
    }
    case Mode::Rounded:
        return KomaBalloon::rounded(dragRect(m_modifiers));
    case Mode::Pen:
        return KomaBalloon::freehand(m_trail, canvas()->viewConverter()->viewToDocumentX(1.5));
    case Mode::Tail:
        break;
    }
    return QPainterPath();
}

void KomaBalloonTool::beginPrimaryAction(KoPointerEvent *event)
{
    m_start = m_end = event->point;
    m_modifiers = event->modifiers();
    m_trail = {event->point};
    if (m_mode == Mode::Tail) {
        m_balloon = KomaBalloon::balloonAt(image(), event->point);
        if (!m_balloon) {
            if (KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas())) {
                kisCanvas->viewManager()->showFloatingMessage(
                    i18n("Start the tail inside a balloon."), QIcon());
            }
            event->ignore();
            return;
        }
    }
    setMode(KisTool::PAINT_MODE);
    m_dragging = true;
    updatePreview();
}

void KomaBalloonTool::continuePrimaryAction(KoPointerEvent *event)
{
    if (!m_dragging) {
        return;
    }
    m_end = event->point;
    m_modifiers = event->modifiers();
    if (m_mode == Mode::Pen) {
        const qreal spacing = canvas()->viewConverter()->viewToDocumentX(2.0);
        if (QLineF(m_trail.last(), m_end).length() >= spacing) {
            m_trail.append(m_end);
        }
    }
    updatePreview();
}

void KomaBalloonTool::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    if (!m_dragging) {
        return;
    }
    m_dragging = false;
    setMode(KisTool::HOVER_MODE);
    updatePreview();

    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
    KisImageSP img = image();
    if (!kisCanvas || !kisCanvas->imageView() || !img) {
        return;
    }
    const qreal minimum = canvas()->viewConverter()->viewToDocumentX(4.0);

    if (m_mode == Mode::Tail) {
        KoPathShape *balloon = m_balloon;
        m_balloon = nullptr;
        if (!balloon || QLineF(m_start, m_end).length() < minimum) {
            return;
        }
        const qreal width = settings().readEntry("TailWidth", 40) * pixelSize();
        const bool curved = settings().readEntry("TailCurved", true);
        const QPainterPath outline = balloon->absoluteTransformation().map(balloon->outline());
        if (thoughtTail()) {
            if (KUndo2Command *command = KomaBalloon::addBubblesCommand(
                    balloon, KomaBalloon::thoughtBubbles(outline, m_start, m_end, width * 1.5))) {
                canvas()->addCommand(command);
            }
            return;
        }
        const QPainterPath joined = KomaBalloon::withTail(outline, KomaBalloon::tail(m_start, m_end, width, curved),
                                                          KritaUtils::pathShapeBooleanSpaceWorkaround(img));
        if (KUndo2Command *command = KomaBalloon::reshapeCommand(balloon, joined, kundo2_i18n("Add Balloon Tail"))) {
            canvas()->addCommand(command);
        }
        return;
    }

    const QPainterPath outline = balloonOutline();
    m_trail.clear();
    if (outline.isEmpty() || outline.boundingRect().width() < minimum || outline.boundingRect().height() < minimum) {
        return;
    }
    if (KUndo2Command *command = KomaBalloon::addBalloonCommand(
            img, kisCanvas->imageView()->document()->shapeController(), currentNode(), outline,
            KomaBalloon::Style::fromConfig())) {
        canvas()->addCommand(command);
    }
}

void KomaBalloonTool::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && m_dragging) {
        cancel();
        event->accept();
        return;
    }
    KisTool::keyPressEvent(event);
}

void KomaBalloonTool::deactivate()
{
    cancel();
    KisTool::deactivate();
}

void KomaBalloonTool::cancel()
{
    if (m_dragging) {
        m_dragging = false;
        setMode(KisTool::HOVER_MODE);
    }
    m_trail.clear();
    m_balloon = nullptr;
    updatePreview();
}

QPainterPath KomaBalloonTool::previewPath() const
{
    if (!m_dragging) {
        return QPainterPath();
    }
    switch (m_mode) {
    case Mode::Ellipse:
    case Mode::Rounded:
        return balloonOutline();
    case Mode::Pen: {
        QPainterPath path;
        path.addPolygon(QPolygonF(m_trail));
        return path;
    }
    case Mode::Tail: {
        const qreal width = settings().readEntry("TailWidth", 40) * pixelSize();
        if (thoughtTail() && m_balloon) {
            QPainterPath bubbles;
            const QPainterPath outline = m_balloon->absoluteTransformation().map(m_balloon->outline());
            for (const QPainterPath &bubble : KomaBalloon::thoughtBubbles(outline, m_start, m_end, width * 1.5)) {
                bubbles.addPath(bubble);
            }
            return bubbles;
        }
        return KomaBalloon::tail(m_start, m_end, width, settings().readEntry("TailCurved", true));
    }
    }
    return QPainterPath();
}

void KomaBalloonTool::updatePreview()
{
    const QPainterPath path = previewPath();
    const qreal margin = canvas()->viewConverter()->viewToDocumentX(4.0);
    const QRectF now = path.isEmpty() ? QRectF() : path.boundingRect().adjusted(-margin, -margin, margin, margin);
    canvas()->updateCanvas(m_lastPreview | now);
    m_lastPreview = now;
}

void KomaBalloonTool::paint(QPainter &gc, const KoViewConverter &converter)
{
    const QPainterPath path = previewPath();
    if (path.isEmpty()) {
        return;
    }
    const KomaPaint::Theme t = KomaPaint::themeFor(qApp->palette());
    gc.save();
    gc.setRenderHint(QPainter::Antialiasing);
    gc.setBrush(Qt::NoBrush);
    gc.setPen(QPen(t.pulse, 1.5));
    gc.drawPath(converter.documentToView().map(path));
    gc.restore();
}

QWidget *KomaBalloonTool::createOptionWidget()
{
    QWidget *widget = new QWidget();
    widget->setObjectName(KomaBalloonToolFactory::idForMode(m_mode) + QStringLiteral(" option widget"));
    QFormLayout *layout = new QFormLayout(widget);

    if (m_mode == Mode::Tail) {
        QComboBox *type = new QComboBox(widget);
        type->addItem(i18nc("Balloon tail type", "Speech"));
        type->addItem(i18nc("Balloon tail type", "Thought"));
        type->setCurrentIndex(thoughtTail() ? 1 : 0);
        type->setToolTip(i18n("Speech: a pointed tail joined to the balloon.\n"
                              "Thought: a trail of shrinking bubbles."));
        connect(type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [](int index) {
            KConfigGroup group = settings();
            group.writeEntry("TailType", index);
        });
        layout->addRow(i18n("Tail type:"), type);

        QSpinBox *width = new QSpinBox(widget);
        width->setRange(2, 1000);
        width->setSuffix(i18nc("Pixels unit suffix", " px"));
        width->setValue(settings().readEntry("TailWidth", 40));
        width->setToolTip(i18n("Width of the tail where it leaves the balloon."));
        connect(width, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int value) {
            KConfigGroup group = settings();
            group.writeEntry("TailWidth", value);
        });
        layout->addRow(i18n("Tail width:"), width);

        QCheckBox *curved = new QCheckBox(i18n("Curved tail"), widget);
        curved->setChecked(settings().readEntry("TailCurved", true));
        connect(curved, &QCheckBox::toggled, this, [](bool on) {
            KConfigGroup group = settings();
            group.writeEntry("TailCurved", on);
        });
        layout->addRow(curved);
        return widget;
    }

    const qreal pixel = pixelSize();
    const KomaBalloon::Style style = KomaBalloon::Style::fromConfig();

    if (m_mode == Mode::Ellipse) {
        QComboBox *outline = new QComboBox(widget);
        outline->addItem(i18nc("Balloon outline", "Smooth"));
        outline->addItem(i18nc("Balloon outline", "Cloud"));
        outline->addItem(i18nc("Balloon outline", "Spiky"));
        outline->setCurrentIndex(qBound(0, settings().readEntry("EllipseOutline", 0), 2));
        outline->setToolTip(i18n("Smooth: a plain ellipse.\nCloud: round bumps, for thoughts.\nSpiky: sharp points, for shouts."));
        QSpinBox *bump = new QSpinBox(widget);
        bump->setRange(4, 2000);
        bump->setSuffix(i18nc("Pixels unit suffix", " px"));
        bump->setValue(settings().readEntry("BumpSize", 60));
        bump->setToolTip(i18n("Size of a cloud's bumps or a shout's points."));
        bump->setEnabled(outline->currentIndex() != 0);
        connect(outline, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [bump](int index) {
            KConfigGroup group = settings();
            group.writeEntry("EllipseOutline", index);
            bump->setEnabled(index != 0);
        });
        connect(bump, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int value) {
            KConfigGroup group = settings();
            group.writeEntry("BumpSize", value);
        });
        layout->addRow(i18n("Outline:"), outline);
        layout->addRow(i18n("Bump size:"), bump);
    }
    QDoubleSpinBox *width = new QDoubleSpinBox(widget);
    width->setRange(0.0, 200.0);
    width->setDecimals(1);
    width->setSuffix(i18nc("Pixels unit suffix", " px"));
    width->setValue(style.lineWidth / pixel);
    width->setToolTip(i18n("Width of the balloon's outline. 0 draws no outline."));
    connect(width, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [pixel](double value) {
        KomaBalloon::Style changed = KomaBalloon::Style::fromConfig();
        changed.lineWidth = value * pixel;
        changed.saveToConfig();
    });
    layout->addRow(i18n("Line width:"), width);

    auto colorRow = [&](const QString &label, const QColor &color, bool fill) {
        KisColorButton *button = new KisColorButton(widget);
        button->setColor(KoColor(color, KoColorSpaceRegistry::instance()->rgb8()));
        connect(button, &KisColorButton::changed, this, [fill](const KoColor &value) {
            KomaBalloon::Style changed = KomaBalloon::Style::fromConfig();
            (fill ? changed.fillColor : changed.lineColor) = value.toQColor();
            changed.saveToConfig();
        });
        layout->addRow(label, button);
    };
    colorRow(i18n("Line color:"), style.lineColor, false);
    colorRow(i18n("Fill color:"), style.fillColor, true);
    return widget;
}

bool KomaBalloonTool::thoughtTail() const
{
    return settings().readEntry("TailType", 0) == 1;
}

KomaBalloonToolFactory::KomaBalloonToolFactory(KomaBalloonTool::Mode mode)
    : KoToolFactoryBase(idForMode(mode))
    , m_mode(mode)
{
    setSection(ToolBoxSection::Shape);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    switch (mode) {
    case KomaBalloonTool::Mode::Ellipse:
        setToolTip(i18n("Ellipse Balloon"));
        setIconName(koIconNameCStr("tool_balloon_ellipse"));
        setPriority(40);
        break;
    case KomaBalloonTool::Mode::Rounded:
        setToolTip(i18n("Rounded Balloon"));
        setIconName(koIconNameCStr("tool_balloon_rounded"));
        setPriority(41);
        break;
    case KomaBalloonTool::Mode::Pen:
        setToolTip(i18n("Balloon Pen"));
        setIconName(koIconNameCStr("tool_balloon_pen"));
        setPriority(42);
        break;
    case KomaBalloonTool::Mode::Tail:
        setToolTip(i18n("Balloon Tail"));
        setIconName(koIconNameCStr("tool_balloon_tail"));
        setPriority(43);
        break;
    }
}

KoToolBase *KomaBalloonToolFactory::createTool(KoCanvasBase *canvas)
{
    return new KomaBalloonTool(canvas, m_mode);
}

QString KomaBalloonToolFactory::idForMode(KomaBalloonTool::Mode mode)
{
    switch (mode) {
    case KomaBalloonTool::Mode::Ellipse:
        return QStringLiteral("KomaBalloonEllipse");
    case KomaBalloonTool::Mode::Rounded:
        return QStringLiteral("KomaBalloonRounded");
    case KomaBalloonTool::Mode::Pen:
        return QStringLiteral("KomaBalloonPen");
    case KomaBalloonTool::Mode::Tail:
        return QStringLiteral("KomaBalloonTail");
    }
    return QString();
}
