/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaEffectLinesTest.h"

#include <QPainterPath>
#include <QTemporaryDir>
#include <QtMath>

#include <KoColorSpaceRegistry.h>
#include <KoPathShape.h>
#include <KomaComicNodeRoles.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_paint_layer.h>
#include <kis_undo_adapter.h>
#include <kis_filter_strategy.h>
#include <kistest.h>
#include <kundo2command.h>
#include <kundo2stack.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "comic/KomaEffectLines.h"
#include "comic/KomaFrameFolder.h"
#include "flake/kis_shape_layer.h"

using namespace KomaEffectLines;

namespace
{
Settings focusSettings()
{
    Settings s;
    s.kind = Kind::Focus;
    s.area = QRectF(0, 0, 400, 300);
    s.centre = QPointF(200, 150);
    s.radii = QSizeF(80, 50);
    s.lineWidth = 6;
    s.gap = 3;
    s.seed = 7;
    return s;
}

Settings speedSettings()
{
    Settings s;
    s.kind = Kind::Speed;
    s.area = QRectF(0, 0, 400, 300);
    s.angle = 0;
    s.lineWidth = 4;
    s.gap = 10;
    s.seed = 3;
    return s;
}

/**
 * Waits for @p image while handling events: shape layers transform their
 * shapes in the GUI thread for image transforms, so a blocking
 * waitForDone() could deadlock with them.
 */
void waitForImage(KisImageSP image)
{
    while (!image->tryBarrierLock(true)) {
        QTest::qWait(10);
    }
    image->unlock();
    QTest::qWait(50);
}

struct EffectDocument {
    EffectDocument()
        : doc(KisPart::instance()->createDocument())
    {
        doc->setFileBatchMode(true);
        image = new KisImage(doc->createUndoStore(), 400, 300, KoColorSpaceRegistry::instance()->rgb8(), "effects");
        image->setResolution(1.0, 1.0);
        doc->setCurrentImage(image);
        art = new KisPaintLayer(image, "art", OPACITY_OPAQUE_U8);
        image->addNode(art, image->root());
        image->waitForDone();
    }
    QScopedPointer<KisDocument> doc;
    KisImageSP image;
    KisNodeSP art;
};
}

void KomaEffectLinesTest::testFocusLinesLeaveTheCentreClear()
{
    Settings s = focusSettings();
    s.gapDisarray = 0;
    s.grouping = false;
    const QPainterPath lines = generate(s);
    // One line every 3 degrees.
    QCOMPARE(lines.toSubpathPolygons().size(), 120);
    // Nothing inside the clear ellipse; lines reach out to the area's edge.
    for (int i = 0; i < 36; ++i) {
        const qreal a = qDegreesToRadians(i * 10.0);
        QVERIFY(!lines.contains(s.centre + QPointF(0.9 * 80 * qCos(a), 0.9 * 50 * qSin(a))));
    }
    QVERIFY(lines.boundingRect().contains(s.area));

    // Full length with no variation: every line reaches the ellipse.
    s.lengthDisarray = 0;
    const QPainterPath full = generate(s);
    QRectF tips;
    for (const QPolygonF &line : full.toSubpathPolygons()) {
        tips |= QRectF(line[1], QSizeF(0.001, 0.001));
    }
    QVERIFY(qAbs(tips.width() - 160) < 2);
    QVERIFY(qAbs(tips.height() - 100) < 2);
}

void KomaEffectLinesTest::testSameSeedDrawsSameLines()
{
    const Settings s = focusSettings();
    QCOMPARE(generate(s), generate(s));
    Settings other = s;
    other.seed = 8;
    QVERIFY(generate(other) != generate(s));
}

void KomaEffectLinesTest::testSpeedLinesRunAlongTheAngle()
{
    Settings s = speedSettings();
    s.gapDisarray = 0;
    const QPainterPath lines = generate(s);
    const QList<QPolygonF> polygons = lines.toSubpathPolygons();
    QCOMPARE(polygons.size(), 30);
    for (const QPolygonF &line : polygons) {
        const QRectF bounds = line.boundingRect();
        QVERIFY(bounds.height() <= 4.01);
        QVERIFY(bounds.width() > 10);
    }

    // At 90 degrees they run down the area instead.
    s.angle = 90;
    for (const QPolygonF &line : generate(s).toSubpathPolygons()) {
        QVERIFY(line.boundingRect().width() <= 4.01);
    }

    // Lines anchored at the start all begin at the area's edge.
    s.angle = 0;
    s.anchor = Anchor::Start;
    for (const QPolygonF &line : generate(s).toSubpathPolygons()) {
        QVERIFY(line.boundingRect().left() < 0);
        QVERIFY(line.boundingRect().right() < 400);
    }
}

void KomaEffectLinesTest::testGroupingLeavesGaps()
{
    Settings s = speedSettings();
    s.gapDisarray = 0;
    s.grouping = true;
    s.groupSize = 5;
    s.groupGap = 5;
    // Bunches of five lines, then five missing.
    const int count = generate(s).toSubpathPolygons().size();
    QVERIFY(count >= 14 && count <= 16);
}

void KomaEffectLinesTest::testSettingsRoundTrip()
{
    for (Settings s : {focusSettings(), speedSettings()}) {
        s.color = QColor(10, 20, 30, 200);
        s.grouping = true;
        s.groupSize = 7;
        s.anchor = Anchor::End;
        s.angle = s.kind == Kind::Speed ? 30 : 0;
        bool ok = false;
        const Settings read = Settings::fromString(s.toString(), &ok);
        QVERIFY(ok);
        QCOMPARE(read.toString(), s.toString());
        QCOMPARE(generate(read), generate(s));
    }
    bool ok = true;
    Settings::fromString(QStringLiteral("not settings"), &ok);
    QVERIFY(!ok);
}

void KomaEffectLinesTest::testLayerIsAddedAndChangedWithUndo()
{
    EffectDocument d;
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(addLayerCommand(d.image, d.doc->shapeController(), d.art, focusSettings(), &layer));
    d.image->waitForDone();
    QVERIFY(isEffectLinesLayer(layer));
    QCOMPARE(layer->name(), QStringLiteral("Focus Lines 1"));
    QCOMPARE(layer->parent(), d.image->root());
    QCOMPARE(layer->prevSibling(), d.art);
    KoPathShape *shape = linesShape(layer);
    QVERIFY(shape);
    QVERIFY(!shape->isSelectable());
    QCOMPARE(shape->fillRule(), Qt::WindingFill);
    const QRectF before = shape->absoluteOutlineRect();

    Settings changed = settings(layer);
    changed.radii = QSizeF(20, 20);
    changed.color = Qt::red;
    d.image->undoAdapter()->addCommand(changeCommand(layer, changed, kundo2_noi18n("change")));
    QCOMPARE(settings(layer).toString(), changed.toString());
    QVERIFY(!shape->outline().isEmpty());
    // Unchanged settings need no command.
    QVERIFY(!changeCommand(layer, changed, kundo2_noi18n("same")));

    // Steps of one option merge into one undo step; other changes do not.
    Settings wider = changed;
    wider.lineWidth = 8;
    d.image->undoAdapter()->addCommand(changeCommand(layer, wider, kundo2_noi18n("width"), 1));
    wider.lineWidth = 9;
    d.image->undoAdapter()->addCommand(changeCommand(layer, wider, kundo2_noi18n("width"), 1));
    QCOMPARE(settings(layer).lineWidth, 9.0);
    d.doc->undoStack()->undo();
    QCOMPARE(settings(layer).toString(), changed.toString());

    d.doc->undoStack()->undo();
    QCOMPARE(settings(layer).toString(), focusSettings().toString());
    QVERIFY(qAbs(shape->absoluteOutlineRect().width() - before.width()) < 0.5);

    d.doc->undoStack()->undo();
    QVERIFY(!layer->parent());
}

void KomaEffectLinesTest::testLayerGoesInsideFrameUnderBorder()
{
    EffectDocument d;
    KisNodeSP frame;
    QPainterPath panel;
    panel.addRect(QRectF(20, 30, 200, 150));
    d.image->undoAdapter()->addCommand(KomaFrameFolder::createFrameFolderCommand(
        d.image, d.doc->shapeController(), d.image->root(), d.art, {panel}, KomaFrameFolder::Style(),
        QStringLiteral("Frame"), &frame));
    d.image->waitForDone();
    QVERIFY(frame);

    QCOMPARE(defaultArea(d.image, frame).toRect(), QRect(20, 30, 200, 150));
    QCOMPARE(defaultArea(d.image, d.art), QRectF(0, 0, 400, 300));

    Settings s = speedSettings();
    s.area = defaultArea(d.image, frame);
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(addLayerCommand(d.image, d.doc->shapeController(), frame, s, &layer));
    QCOMPARE(layer->parent(), frame);
    QCOMPARE(layer->nextSibling(), KomaComicNodeRoles::frameBorderLayer(frame));
}

void KomaEffectLinesTest::testLayerSurvivesSaveAndReload()
{
    EffectDocument d;
    KisNodeSP layer;
    Settings s = speedSettings();
    s.angle = 20;
    s.color = QColor(30, 60, 90);
    d.image->undoAdapter()->addCommand(addLayerCommand(d.image, d.doc->shapeController(), d.art, s, &layer));
    d.image->waitForDone();
    const QString name = layer->name();
    const QRectF bounds = linesShape(layer)->absoluteOutlineRect();

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString kraPath = dir.filePath("effects.kra");
    QVERIFY(d.doc->exportDocumentSync(kraPath, KisDocument::nativeFormatMimeType()));

    QScopedPointer<KisDocument> reloaded(KisPart::instance()->createDocument());
    reloaded->setFileBatchMode(true);
    QVERIFY(reloaded->openPath(kraPath));
    reloaded->image()->waitForDone();
    KisNodeSP loaded = KisLayerUtils::findNodeByName(reloaded->image()->root(), name);
    QVERIFY(isEffectLinesLayer(loaded));
    bool ok = false;
    QCOMPARE(settings(loaded, &ok).toString(), s.toString());
    QVERIFY(ok);
    KoPathShape *shape = linesShape(loaded);
    QVERIFY(shape);
    QCOMPARE(shape->fillRule(), Qt::WindingFill);
    QVERIFY(!shape->isSelectable());
    QVERIFY(qAbs(shape->absoluteOutlineRect().width() - bounds.width()) < 1);
    QVERIFY(qAbs(shape->absoluteOutlineRect().height() - bounds.height()) < 1);
}

void KomaEffectLinesTest::testSettingsFollowImageTransforms()
{
    EffectDocument d;
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(addLayerCommand(d.image, d.doc->shapeController(), d.art, speedSettings(), &layer));
    d.image->waitForDone();

    // Halving the image halves the lines, and their settings with them, so
    // the next edit redraws them where they now are.
    d.image->scaleImage(QSize(200, 150), d.image->xRes(), d.image->yRes(), new KisBilinearFilterStrategy());
    waitForImage(d.image);
    Settings s = settings(layer);
    QVERIFY(qAbs(s.area.width() - 200) < 0.5);
    QVERIFY(qAbs(s.area.height() - 150) < 0.5);
    QVERIFY(qAbs(s.lineWidth - 2) < 0.01);
    QVERIFY(qAbs(s.gap - 5) < 0.01);
    const QRectF bounds = linesShape(layer)->absoluteOutlineRect();
    s.color = Qt::blue;
    d.image->undoAdapter()->addCommand(changeCommand(layer, s, kundo2_noi18n("recolour")));
    QVERIFY(qAbs(linesShape(layer)->absoluteOutlineRect().width() - bounds.width()) < 2);

    // Undoing the scale puts the settings back too.
    d.doc->undoStack()->undo();
    d.doc->undoStack()->undo();
    waitForImage(d.image);
    QVERIFY(qAbs(settings(layer).area.width() - 400) < 0.5);
    QVERIFY(qAbs(settings(layer).lineWidth - 4) < 0.01);
}

void KomaEffectLinesTest::testTransformedSettings()
{
    Settings s = focusSettings();
    s.kind = Kind::Focus;
    const Settings turned = transformed(s, QTransform().rotate(90));
    QVERIFY(qAbs(turned.radii.width() - 50) < 1e-6);
    QVERIFY(qAbs(turned.radii.height() - 80) < 1e-6);
    QVERIFY(qAbs(turned.centre.x() + 150) < 1e-6);

    Settings speed = speedSettings();
    speed.angle = 0;
    const Settings mirrored = transformed(speed, QTransform::fromScale(-1, 1));
    QVERIFY(qAbs(qAbs(mirrored.angle) - 180) < 1e-6);
    QCOMPARE(mirrored.gap, speed.gap);
}

namespace
{
Settings flashSettings()
{
    Settings s;
    s.kind = Kind::Flash;
    s.area = QRectF(0, 0, 400, 300);
    s.centre = QPointF(200, 150);
    s.radii = QSizeF(100, 100);
    s.length = 0.6;
    s.lineWidth = 8;
    s.gap = 6;
    s.gapDisarray = 0;
    s.lengthDisarray = 0;
    s.seed = 5;
    return s;
}
}

void KomaEffectLinesTest::testFlashBurstsOutwards()
{
    const Settings s = flashSettings();
    const QPainterPath spikes = generate(s);
    QCOMPARE(spikes.toSubpathPolygons().size(), 60);
    // Spikes start on the inner circle (radius 40) and reach the outer one.
    QVERIFY(!spikes.contains(s.centre));
    QVERIFY(!spikes.contains(s.centre + QPointF(20, 0)));
    const QRectF bounds = spikes.boundingRect();
    QVERIFY(qAbs(bounds.width() - 200) < 4);
    QVERIFY(qAbs(bounds.height() - 200) < 4);
    bool ok = false;
    QCOMPARE(Settings::fromString(s.toString(), &ok).kind, Kind::Flash);
}

void KomaEffectLinesTest::testOutlinedFlashIsOneBurst()
{
    Settings s = flashSettings();
    s.outlined = true;
    s.outlineWidth = 2;
    const QPainterPath burst = generate(s);
    // The centre and the spikes are one shape.
    QVERIFY(burst.contains(s.centre));
    QCOMPARE(burst.toSubpathPolygons().size(), 1);
    QVERIFY(qAbs(burst.boundingRect().width() - 200) < 4);

    const Settings read = Settings::fromString(s.toString());
    QVERIFY(read.outlined);
    QCOMPARE(read.outlineWidth, 2.0);

    EffectDocument d;
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(addLayerCommand(d.image, d.doc->shapeController(), d.art, s, &layer));
    QCOMPARE(layer->name(), QStringLiteral("Flash 1"));
    KoPathShape *shape = linesShape(layer);
    QVERIFY(shape->stroke());
    QVERIFY(shape->background());

    // Lines style drops the outline again.
    s.outlined = false;
    d.image->undoAdapter()->addCommand(changeCommand(layer, s, kundo2_noi18n("lines")));
    QVERIFY(!shape->stroke());
}

KISTEST_MAIN(KomaEffectLinesTest)
