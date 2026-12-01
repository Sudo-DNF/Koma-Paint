/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaBalloonTest.h"

#include <QPainterPath>
#include <QtMath>

#include <KoColorSpaceRegistry.h>
#include <KoPathShape.h>
#include <KomaComicNodeRoles.h>
#include <kis_image.h>
#include <kis_paint_layer.h>
#include <kis_undo_adapter.h>
#include <kistest.h>
#include <kundo2command.h>
#include <kundo2stack.h>
#include <krita_utils.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "comic/KomaBalloon.h"
#include "flake/kis_shape_layer.h"

void KomaBalloonTest::testTailJoinsBalloon()
{
    const QPainterPath body = KomaBalloon::ellipse(QRectF(0, 0, 200, 100));
    for (bool curved : {false, true}) {
        const QPainterPath tail = KomaBalloon::tail(QPointF(100, 80), QPointF(160, 180), 30, curved);
        const QPainterPath joined = KomaBalloon::withTail(body, tail, QTransform::fromScale(4, 4));
        // One outline covering the body and reaching the tail's point.
        QVERIFY(joined.contains(QPointF(100, 50)));
        QVERIFY(joined.contains(QPointF(100, 95)));
        QVERIFY(joined.boundingRect().bottom() > 170);
        QCOMPARE(joined.toSubpathPolygons().size(), 1);
    }
}

void KomaBalloonTest::testFreehandIsClosed()
{
    QVector<QPointF> points;
    for (int i = 0; i < 90; ++i) {
        const qreal a = 2 * M_PI * i / 90;
        points.append(QPointF(100 + 80 * qCos(a), 60 + 40 * qSin(a)));
    }
    const QPainterPath path = KomaBalloon::freehand(points, 1.0);
    QVERIFY(path.contains(QPointF(100, 60)));
    QVERIFY(!path.contains(QPointF(10, 10)));
    QVERIFY(qAbs(path.boundingRect().width() - 160) < 8);
}

namespace
{
struct BalloonDocument {
    BalloonDocument()
        : doc(KisPart::instance()->createDocument())
    {
        doc->setFileBatchMode(true);
        image = new KisImage(doc->createUndoStore(), 400, 300, KoColorSpaceRegistry::instance()->rgb8(), "balloons");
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

void KomaBalloonTest::testBalloonLayerIsMadeOnce()
{
    BalloonDocument d;
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(KomaBalloon::addBalloonCommand(
        d.image, d.doc->shapeController(), d.art, KomaBalloon::ellipse(QRectF(20, 20, 120, 80)),
        KomaBalloon::Style(), &layer));
    d.image->waitForDone();
    QVERIFY(layer);
    QCOMPARE(KomaComicNodeRoles::role(layer.data()), KomaComicNodeRoles::Role::BalloonLayer);
    QCOMPARE(layer->name(), QStringLiteral("Balloon 1"));
    QCOMPARE(layer->parent(), d.image->root());

    // A second balloon drawn on that layer goes on it.
    KisNodeSP second;
    d.image->undoAdapter()->addCommand(KomaBalloon::addBalloonCommand(
        d.image, d.doc->shapeController(), layer, KomaBalloon::rounded(QRectF(200, 150, 120, 80)),
        KomaBalloon::Style(), &second));
    QVERIFY(!second);
    KisShapeLayer *shapes = dynamic_cast<KisShapeLayer*>(layer.data());
    QCOMPARE(shapes->shapes().size(), 2);

    QVERIFY(KomaBalloon::balloonAt(d.image, QPointF(80, 60)));
    QVERIFY(KomaBalloon::balloonAt(d.image, QPointF(260, 190)));
    QVERIFY(!KomaBalloon::balloonAt(d.image, QPointF(390, 10)));
    // Balloons on a locked layer cannot be given tails.
    layer->setUserLocked(true);
    QVERIFY(!KomaBalloon::balloonAt(d.image, QPointF(80, 60)));
    layer->setUserLocked(false);

    d.doc->undoStack()->undo();
    QCOMPARE(shapes->shapes().size(), 1);
}

void KomaBalloonTest::testTailReshapesBalloonWithUndo()
{
    BalloonDocument d;
    d.image->undoAdapter()->addCommand(KomaBalloon::addBalloonCommand(
        d.image, d.doc->shapeController(), d.art, KomaBalloon::ellipse(QRectF(20, 20, 160, 80)),
        KomaBalloon::Style()));
    KoPathShape *balloon = KomaBalloon::balloonAt(d.image, QPointF(100, 60));
    QVERIFY(balloon);
    const QRectF before = balloon->absoluteOutlineRect();

    const QPainterPath outline = balloon->absoluteTransformation().map(balloon->outline());
    const QPainterPath joined = KomaBalloon::withTail(outline, KomaBalloon::tail(QPointF(100, 80), QPointF(140, 160), 24, true),
                                                      KritaUtils::pathShapeBooleanSpaceWorkaround(d.image));
    d.image->undoAdapter()->addCommand(KomaBalloon::reshapeCommand(balloon, joined, kundo2_noi18n("tail")));
    QVERIFY(balloon->absoluteOutlineRect().bottom() > before.bottom() + 40);
    // The balloon keeps its look.
    QVERIFY(balloon->background());
    QVERIFY(balloon->stroke());

    d.doc->undoStack()->undo();
    QVERIFY(qAbs(balloon->absoluteOutlineRect().bottom() - before.bottom()) < 1.0);
}

void KomaBalloonTest::testCloudAndSpikyOutlines()
{
    const QRectF rect(0, 0, 300, 200);
    for (const QPainterPath &outline : {KomaBalloon::cloud(rect, 40), KomaBalloon::spiky(rect, 40)}) {
        // One closed outline filling the rectangle, with room for text inside.
        QCOMPARE(outline.toSubpathPolygons().size(), 1);
        QVERIFY(outline.contains(rect.center()));
        QVERIFY(outline.contains(QRectF(100, 70, 100, 60)));
        const QRectF bounds = outline.boundingRect();
        QVERIFY(bounds.width() > 270 && bounds.width() < 310);
        QVERIFY(bounds.height() > 170 && bounds.height() < 210);
    }
    // Bigger bumps make fewer of them.
    QVERIFY(KomaBalloon::cloud(rect, 80).elementCount() < KomaBalloon::cloud(rect, 30).elementCount());
    // A shout's points reach out and in again.
    const QPainterPath shout = KomaBalloon::spiky(rect, 40);
    QVERIFY(!shout.contains(QPointF(150, 3)) || !shout.contains(QPointF(140, 3)));
}

void KomaBalloonTest::testThoughtTailBubbles()
{
    const QPainterPath balloon = KomaBalloon::ellipse(QRectF(0, 0, 200, 100));
    const QList<QPainterPath> bubbles = KomaBalloon::thoughtBubbles(balloon, QPointF(100, 50), QPointF(100, 260), 40);
    QVERIFY(bubbles.size() >= 3);
    qreal lastWidth = 1e9;
    qreal lastTop = 0;
    for (const QPainterPath &bubble : bubbles) {
        const QRectF bounds = bubble.boundingRect();
        // Outside the balloon, shrinking, and moving towards the tip.
        QVERIFY(bounds.top() >= 100);
        QVERIFY(bounds.width() < lastWidth);
        QVERIFY(bounds.top() > lastTop);
        lastWidth = bounds.width();
        lastTop = bounds.top();
    }

    BalloonDocument d;
    KisNodeSP layer;
    d.image->undoAdapter()->addCommand(KomaBalloon::addBalloonCommand(
        d.image, d.doc->shapeController(), d.art, balloon, KomaBalloon::Style(), &layer));
    KoPathShape *shape = KomaBalloon::balloonAt(d.image, QPointF(100, 50));
    QVERIFY(shape);
    d.image->undoAdapter()->addCommand(KomaBalloon::addBubblesCommand(shape, bubbles));
    KisShapeLayer *shapes = dynamic_cast<KisShapeLayer*>(layer.data());
    QCOMPARE(shapes->shapes().size(), 1 + bubbles.size());
    d.doc->undoStack()->undo();
    QCOMPARE(shapes->shapes().size(), 1);
}

KISTEST_MAIN(KomaBalloonTest)
