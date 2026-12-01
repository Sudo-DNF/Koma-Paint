/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFrameFolderTest.h"

#include <QPainterPath>
#include <QSignalSpy>

#include <KoPathShape.h>
#include <KoShapeStroke.h>
#include <kistest.h>
#include <testutil.h>

#include "flake/kis_shape_layer.h"

void KomaFrameFolderTest::testShapeLayerReportsShapeChanges()
{
    TestUtil::MaskParent parent(QRect(0, 0, 200, 200));
    KisShapeLayerSP layer = new KisShapeLayer(nullptr, parent.image, "border", OPACITY_OPAQUE_U8);
    QSignalSpy changes(layer.data(), &KisShapeLayer::sigShapesChanged);

    QPainterPath panel;
    panel.addRect(10, 10, 100, 80);
    KoPathShape *shape = KoPathShape::createShapeFromPainterPath(panel);
    layer->addShape(shape);
    QCOMPARE(changes.count(), 1);

    changes.clear();
    shape->setPosition(QPointF(20, 20));
    QVERIFY(changes.count() >= 1);

    changes.clear();
    shape->setStroke(KoShapeStrokeSP(new KoShapeStroke(4.0, Qt::black)));
    QVERIFY(changes.count() >= 1);

    // Selection-only changes are not reported.
    changes.clear();
    shape->setKeepAspectRatio(true);
    QCOMPARE(changes.count(), 0);

    layer->removeShape(shape);
    QCOMPARE(changes.count(), 1);
    delete shape;
}

KISTEST_MAIN(KomaFrameFolderTest)
