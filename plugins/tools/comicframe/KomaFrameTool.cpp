/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "KomaFrameTool.h"

#include <comic/KomaPathOutline.h>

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
#include <KisViewManager.h>
#include <KoCanvasBase.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoIcon.h>
#include <KoPointerEvent.h>
#include <KoViewConverter.h>
#include <KomaComicNodeRoles.h>
#include <KomaPaintTokens.h>
#include <kis_algebra_2d.h>
#include <kis_canvas2.h>
#include <kis_color_button.h>
#include <kis_cursor.h>
#include <kis_image.h>
#include <kis_node.h>
#include <KisView.h>
#include <kundo2command.h>

namespace
{
const char configGroup[] = "KomaFrameTools";

/// Snapping and the first polyline corner reach this far, in view pixels.
constexpr qreal snapViewPixels = 10.0;

KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(configGroup);
}

KomaFrameFolder::DivideMode divideMode()
{
    const int mode = settings().readEntry("DivideMode", int(KomaFrameFolder::DivideMode::DuplicateFolder));
    switch (mode) {
    case int(KomaFrameFolder::DivideMode::KeepFolder):
        return KomaFrameFolder::DivideMode::KeepFolder;
    case int(KomaFrameFolder::DivideMode::EmptyFolder):
        return KomaFrameFolder::DivideMode::EmptyFolder;
    default:
        return KomaFrameFolder::DivideMode::DuplicateFolder;
    }
}

/// The value in @p candidates nearest to @p value within @p tolerance, or @p value.
qreal snapped(qreal value, const QVector<qreal> &candidates, qreal tolerance)
{
    qreal best = value;
    qreal bestDistance = tolerance;
    for (qreal candidate : candidates) {
        const qreal distance = qAbs(candidate - value);
        if (distance <= bestDistance) {
            best = candidate;
            bestDistance = distance;
        }
    }
    return best;
}
}

KomaFrameTool::KomaFrameTool(KoCanvasBase *canvas, Mode mode)
    : KisTool(canvas, KisCursor::crossCursor())
    , m_mode(mode)
{
    setObjectName(KomaFrameToolFactory::idForMode(mode));
}

KomaFrameTool::~KomaFrameTool()
{
}

qreal KomaFrameTool::pixelSize() const
{
    KisImageSP img = image();
    return img && img->xRes() > 0 ? 1.0 / img->xRes() : 1.0;
}

QPointF KomaFrameTool::straightened(const QPointF &from, const QPointF &point)
{
    const QPointF delta = point - from;
    return qAbs(delta.x()) >= qAbs(delta.y()) ? QPointF(point.x(), from.y()) : QPointF(from.x(), point.y());
}

QRectF KomaFrameTool::snappedRect(const QPointF &a, const QPointF &b) const
{
    QRectF rect = QRectF(a, b).normalized();
    KisImageSP img = image();
    if (!img || !settings().readEntry("Snap", true)) {
        return rect;
    }

    // The canvas edges and its inner border, then the edges of other panels
    // and the positions one gutter beyond them.
    const QRectF canvasRect = img->pixelToDocument(QRectF(img->bounds()));
    const qreal margin = settings().readEntry("FolderMargin", 120) * pixelSize();
    const qreal gutterX = settings().readEntry("GutterVertical", 30) * pixelSize();
    const qreal gutterY = settings().readEntry("GutterHorizontal", 40) * pixelSize();
    QVector<qreal> xs {canvasRect.left(), canvasRect.right(), canvasRect.left() + margin, canvasRect.right() - margin};
    QVector<qreal> ys {canvasRect.top(), canvasRect.bottom(), canvasRect.top() + margin, canvasRect.bottom() - margin};
    for (KisNodeSP frame : KomaFrameFolder::frameFolders(img)) {
        for (const QPainterPath &panel : KomaFrameFolder::panelOutlines(frame)) {
            const QRectF r = panel.boundingRect();
            xs << r.left() << r.right() << r.left() - gutterX << r.right() + gutterX;
            ys << r.top() << r.bottom() << r.top() - gutterY << r.bottom() + gutterY;
        }
    }
    const qreal tolerance = canvas()->viewConverter()->viewToDocumentX(snapViewPixels);
    rect.setLeft(snapped(rect.left(), xs, tolerance));
    rect.setRight(snapped(rect.right(), xs, tolerance));
    rect.setTop(snapped(rect.top(), ys, tolerance));
    rect.setBottom(snapped(rect.bottom(), ys, tolerance));
    return rect.normalized();
}

qreal KomaFrameTool::gutterFor(const QLineF &line) const
{
    // A mostly horizontal cut leaves a horizontal gutter between rows.
    const bool horizontal = qAbs(line.dx()) >= qAbs(line.dy());
    return settings().readEntry(horizontal ? "GutterHorizontal" : "GutterVertical", horizontal ? 40 : 30) * pixelSize();
}

void KomaFrameTool::beginPrimaryAction(KoPointerEvent *event)
{
    if (m_mode == Mode::Polyline) {
        QPointF point = event->point;
        if (!m_corners.isEmpty() && (event->modifiers() & Qt::ShiftModifier)) {
            point = straightened(m_corners.last(), point);
        }
        const qreal reach = canvas()->viewConverter()->viewToDocumentX(snapViewPixels);
        if (m_corners.size() >= 3 && QLineF(point, m_corners.first()).length() <= reach) {
            finishPolyline();
            return;
        }
        m_corners.append(point);
        m_end = point;
        updatePreview();
        return;
    }

    setMode(KisTool::PAINT_MODE);
    m_dragging = true;
    m_start = m_end = event->point;
    m_trail = {event->point};
    updatePreview();
}

void KomaFrameTool::continuePrimaryAction(KoPointerEvent *event)
{
    if (!m_dragging) {
        return;
    }
    m_end = (m_mode == Mode::Divide && (event->modifiers() & Qt::ShiftModifier))
            ? straightened(m_start, event->point) : event->point;
    if (m_mode == Mode::Pen && QLineF(m_trail.last(), m_end).length() >= canvas()->viewConverter()->viewToDocumentX(2.0)) {
        m_trail.append(m_end);
    }
    updatePreview();
}

void KomaFrameTool::endPrimaryAction(KoPointerEvent *event)
{
    Q_UNUSED(event);
    if (!m_dragging) {
        return;
    }
    m_dragging = false;
    setMode(KisTool::HOVER_MODE);
    updatePreview();

    const qreal minimum = canvas()->viewConverter()->viewToDocumentX(3.0);
    if (m_mode == Mode::Pen) {
        const QVector<QPointF> trail = std::exchange(m_trail, {});
        QVector<QPointF> corners =
            KomaPathOutline::simplified(trail, canvas()->viewConverter()->viewToDocumentX(1.5));
        // A stroke ending near its start closes there, without a stub.
        if (corners.size() > 3 && QLineF(corners.first(), corners.last()).length()
                                      <= canvas()->viewConverter()->viewToDocumentX(12.0)) {
            corners.removeLast();
        }
        QPolygonF outline(corners);
        const QRectF bounds = outline.boundingRect();
        if (corners.size() >= 3 && bounds.width() > minimum && bounds.height() > minimum) {
            QPainterPath panel;
            panel.addPolygon(outline);
            panel.closeSubpath();
            addFrame(panel);
        }
        return;
    }
    if (m_mode == Mode::Rectangle) {
        const QRectF rect = snappedRect(m_start, m_end);
        if (rect.width() > minimum && rect.height() > minimum) {
            QPainterPath panel;
            panel.addRect(rect);
            addFrame(panel);
        }
    } else if (m_mode == Mode::Divide) {
        const QLineF line(m_start, m_end);
        if (line.length() <= minimum) {
            return;
        }
        KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
        KisImageSP img = image();
        if (!kisCanvas || !kisCanvas->imageView() || !img) {
            return;
        }
        KUndo2Command *command = KomaFrameFolder::divideFramesCommand(
            img, kisCanvas->imageView()->document()->shapeController(), m_start, m_end, gutterFor(line), divideMode());
        if (command) {
            canvas()->addCommand(command);
        } else {
            kisCanvas->viewManager()->showFloatingMessage(i18n("Drag across a frame to divide it."), QIcon());
        }
    }
}

void KomaFrameTool::beginPrimaryDoubleClickAction(KoPointerEvent *event)
{
    if (m_mode != Mode::Polyline) {
        KisTool::beginPrimaryDoubleClickAction(event);
        return;
    }
    // The double-click's first click already placed this corner.
    finishPolyline();
}

void KomaFrameTool::mouseMoveEvent(KoPointerEvent *event)
{
    if (m_mode == Mode::Polyline && !m_corners.isEmpty()) {
        m_end = (event->modifiers() & Qt::ShiftModifier) ? straightened(m_corners.last(), event->point) : event->point;
        updatePreview();
    }
    KisTool::mouseMoveEvent(event);
}

void KomaFrameTool::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && (m_dragging || !m_corners.isEmpty())) {
        cancel();
        event->accept();
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && m_mode == Mode::Polyline) {
        finishPolyline();
        event->accept();
        return;
    }
    KisTool::keyPressEvent(event);
}

void KomaFrameTool::deactivate()
{
    cancel();
    KisTool::deactivate();
}

void KomaFrameTool::cancel()
{
    if (m_dragging) {
        m_dragging = false;
        setMode(KisTool::HOVER_MODE);
    }
    m_corners.clear();
    m_trail.clear();
    updatePreview();
}

void KomaFrameTool::finishPolyline()
{
    QVector<QPointF> corners = m_corners;
    m_corners.clear();
    updatePreview();
    // Drop repeated corners, as a double-click places one twice.
    const qreal reach = canvas()->viewConverter()->viewToDocumentX(2.0);
    QVector<QPointF> unique;
    for (const QPointF &corner : corners) {
        if (unique.isEmpty() || QLineF(unique.last(), corner).length() > reach) {
            unique.append(corner);
        }
    }
    if (unique.size() < 3) {
        return;
    }
    QPainterPath panel;
    panel.addPolygon(QPolygonF(unique));
    panel.closeSubpath();
    addFrame(panel);
}

void KomaFrameTool::addFrame(const QPainterPath &panel)
{
    KisCanvas2 *kisCanvas = dynamic_cast<KisCanvas2*>(canvas());
    KisImageSP img = image();
    if (!kisCanvas || !kisCanvas->imageView() || !img) {
        return;
    }
    // New frames go to the top level, above the frame or layer being worked on.
    KisNodeSP root = img->root();
    KisNodeSP above = currentNode();
    while (above && above->parent() && above->parent() != root) {
        above = above->parent();
    }
    if (!above || above == root) {
        above = root->lastChild();
    }
    canvas()->addCommand(KomaFrameFolder::createFrameFolderCommand(
        img, kisCanvas->imageView()->document()->shapeController(), root, above, {panel},
        KomaFrameFolder::Style::fromConfig(), KomaComicNodeRoles::nextLayerName(img->root(), i18nc("Comic frame border folder", "Frame"))));
}

QPainterPath KomaFrameTool::previewPath() const
{
    QPainterPath path;
    switch (m_mode) {
    case Mode::Rectangle:
        if (m_dragging) {
            path.addRect(snappedRect(m_start, m_end));
        }
        break;
    case Mode::Pen:
        if (m_dragging && m_trail.size() > 1) {
            QPolygonF line(m_trail);
            line << m_trail.first();
            path.addPolygon(line);
        }
        break;
    case Mode::Polyline:
        if (!m_corners.isEmpty()) {
            QPolygonF line(m_corners);
            line << m_end;
            path.addPolygon(line);
        }
        break;
    case Mode::Divide:
        if (m_dragging && QLineF(m_start, m_end).length() > 0) {
            // The two edges of the gutter the cut will leave.
            const QList<QLineF> sides = KisAlgebra2D::getParallelLines(QLineF(m_start, m_end),
                                                                      gutterFor(QLineF(m_start, m_end)) / 2);
            for (const QLineF &side : sides) {
                path.moveTo(side.p1());
                path.lineTo(side.p2());
            }
        }
        break;
    }
    return path;
}

void KomaFrameTool::updatePreview()
{
    const qreal margin = canvas()->viewConverter()->viewToDocumentX(4.0);
    const QRectF now = previewPath().boundingRect().adjusted(-margin, -margin, margin, margin);
    canvas()->updateCanvas(m_lastPreview | now);
    m_lastPreview = previewPath().isEmpty() ? QRectF() : now;
}

void KomaFrameTool::paint(QPainter &gc, const KoViewConverter &converter)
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

QWidget *KomaFrameTool::createOptionWidget()
{
    QWidget *widget = new QWidget();
    widget->setObjectName(KomaFrameToolFactory::idForMode(m_mode) + QStringLiteral(" option widget"));
    QFormLayout *layout = new QFormLayout(widget);
    const qreal pixel = pixelSize();

    if (m_mode == Mode::Divide) {
        auto gutter = [&](const char *key, int fallback, const QString &label, const QString &tip) {
            QSpinBox *box = new QSpinBox(widget);
            box->setRange(0, 2000);
            box->setSuffix(i18nc("Pixels unit suffix", " px"));
            box->setValue(settings().readEntry(key, fallback));
            box->setToolTip(tip);
            connect(box, QOverload<int>::of(&QSpinBox::valueChanged), this, [key](int value) {
                KConfigGroup group = settings();
                group.writeEntry(key, value);
            });
            layout->addRow(label, box);
        };
        gutter("GutterHorizontal", 40, i18n("Horizontal gutter:"), i18n("Space left between rows by a horizontal cut."));
        gutter("GutterVertical", 30, i18n("Vertical gutter:"), i18n("Space left between columns by a vertical cut."));

        QComboBox *mode = new QComboBox(widget);
        mode->addItem(i18n("Keep in one folder"), int(KomaFrameFolder::DivideMode::KeepFolder));
        mode->addItem(i18n("Copy layers into a new folder"), int(KomaFrameFolder::DivideMode::DuplicateFolder));
        mode->addItem(i18n("New empty folder"), int(KomaFrameFolder::DivideMode::EmptyFolder));
        mode->setCurrentIndex(mode->findData(int(divideMode())));
        mode->setToolTip(i18n("What the new frame gets when a frame is divided."));
        connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [mode](int) {
            KConfigGroup group = settings();
            group.writeEntry("DivideMode", mode->currentData().toInt());
        });
        layout->addRow(i18n("New frame:"), mode);
        return widget;
    }

    const KomaFrameFolder::Style style = KomaFrameFolder::Style::fromConfig();
    QDoubleSpinBox *width = new QDoubleSpinBox(widget);
    width->setRange(0.0, 500.0);
    width->setDecimals(1);
    width->setSuffix(i18nc("Pixels unit suffix", " px"));
    width->setValue(style.lineWidth / pixel);
    width->setToolTip(i18n("Width of the frame border line. 0 draws no line."));
    connect(width, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [pixel](double value) {
        KomaFrameFolder::Style changed = KomaFrameFolder::Style::fromConfig();
        changed.lineWidth = value * pixel;
        changed.saveToConfig();
    });
    layout->addRow(i18n("Line width:"), width);

    KisColorButton *color = new KisColorButton(widget);
    color->setColor(KoColor(style.color, KoColorSpaceRegistry::instance()->rgb8()));
    connect(color, &KisColorButton::changed, this, [](const KoColor &value) {
        KomaFrameFolder::Style changed = KomaFrameFolder::Style::fromConfig();
        changed.color = value.toQColor();
        changed.saveToConfig();
    });
    layout->addRow(i18n("Line color:"), color);

    if (m_mode == Mode::Rectangle) {
        QCheckBox *snap = new QCheckBox(i18n("Snap to canvas and frames"), widget);
        snap->setChecked(settings().readEntry("Snap", true));
        connect(snap, &QCheckBox::toggled, this, [](bool on) {
            KConfigGroup group = settings();
            group.writeEntry("Snap", on);
        });
        layout->addRow(snap);
    }
    return widget;
}

KomaFrameToolFactory::KomaFrameToolFactory(KomaFrameTool::Mode mode)
    : KoToolFactoryBase(idForMode(mode))
    , m_mode(mode)
{
    setSection(ToolBoxSection::Shape);
    setActivationShapeId(KRITA_TOOL_ACTIVATION_ID);
    switch (mode) {
    case KomaFrameTool::Mode::Rectangle:
        setToolTip(i18n("Rectangle Frame"));
        setIconName(koIconNameCStr("tool_comic_panel"));
        setPriority(30);
        break;
    case KomaFrameTool::Mode::Polyline:
        setToolTip(i18n("Polyline Frame"));
        setIconName(koIconNameCStr("tool_comic_panel_move_point"));
        setPriority(31);
        break;
    case KomaFrameTool::Mode::Divide:
        setToolTip(i18n("Divide Frame"));
        setIconName(koIconNameCStr("tool_comic_panel_cut"));
        setPriority(32);
        break;
    case KomaFrameTool::Mode::Pen:
        setToolTip(i18n("Frame Border Pen"));
        setIconName(koIconNameCStr("tool_frame_pen"));
        setPriority(33);
        break;
    }
}

KoToolBase *KomaFrameToolFactory::createTool(KoCanvasBase *canvas)
{
    return new KomaFrameTool(canvas, m_mode);
}

QString KomaFrameToolFactory::idForMode(KomaFrameTool::Mode mode)
{
    switch (mode) {
    case KomaFrameTool::Mode::Rectangle:
        return QStringLiteral("KomaFrameRectangle");
    case KomaFrameTool::Mode::Polyline:
        return QStringLiteral("KomaFramePolyline");
    case KomaFrameTool::Mode::Divide:
        return QStringLiteral("KomaFrameDivide");
    case KomaFrameTool::Mode::Pen:
        return QStringLiteral("KomaFramePen");
    }
    return QString();
}
