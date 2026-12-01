/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaToneTest.h"

#include <QTemporaryDir>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KomaComicNodeRoles.h>
#include <kis_image.h>
#include <kis_layer_utils.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_pixel_selection.h>
#include <kis_selection.h>
#include <kis_undo_adapter.h>
#include <kistest.h>
#include <kundo2command.h>
#include <kundo2stack.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "comic/KomaTone.h"

using namespace KomaTone;

namespace
{
struct ToneDocument {
    ToneDocument()
        : doc(KisPart::instance()->createDocument())
    {
        doc->setFileBatchMode(true);
        image = new KisImage(doc->createUndoStore(), 300, 300, KoColorSpaceRegistry::instance()->rgb8(), "tones");
        image->setResolution(300.0 / 72.0, 300.0 / 72.0);
        doc->setCurrentImage(image);
        image->waitForDone();
    }

    KisNodeSP addTone(const Settings &settings, KisSelectionSP selection = KisSelectionSP())
    {
        KisLayerSP layer = createToneLayer(image, settings, selection, "Tone 1");
        image->addNode(layer, image->root());
        layer->setDirty();
        settle();
        return layer;
    }

    void settle()
    {
        for (int i = 0; i < 10; ++i) {
            QTest::qWait(30);
            image->waitForDone();
        }
    }

    QScopedPointer<KisDocument> doc;
    KisImageSP image;
};

/// The share of pixels in @p rect of @p node's projection that are mostly opaque.
qreal coverage(KisNodeSP node, const QRect &rect)
{
    const QImage pixels = node->projection()->convertToQImage(nullptr, rect.x(), rect.y(), rect.width(), rect.height());
    int covered = 0;
    for (int y = 0; y < pixels.height(); ++y) {
        for (int x = 0; x < pixels.width(); ++x) {
            covered += qAlpha(pixels.pixel(x, y)) > 127;
        }
    }
    return qreal(covered) / (rect.width() * rect.height());
}
}

void KomaToneTest::testDensitySetsCoverage()
{
    for (qreal density : {0.2, 0.5, 0.8}) {
        ToneDocument d;
        Settings s;
        s.density = density;
        KisNodeSP tone = d.addTone(s);
        QVERIFY(isToneLayer(tone));
        const qreal covered = coverage(tone, QRect(50, 50, 200, 200));
        QVERIFY2(qAbs(covered - density) < 0.06,
                 qPrintable(QString("density %1 covered %2").arg(density).arg(covered)));
    }
}

void KomaToneTest::testSettingsRoundTrip()
{
    ToneDocument d;
    Settings s;
    s.frequency = 85;
    s.density = 0.4;
    s.shape = Shape::Square;
    s.angle = 30;
    s.color = QColor(20, 40, 160);
    KisNodeSP tone = d.addTone(s);
    QVERIFY(layerSettings(tone) == s);

    for (Shape shape : {Shape::Round, Shape::Diamond, Shape::Ellipse, Shape::Lines}) {
        s.shape = shape;
        d.image->undoAdapter()->addCommand(changeCommand(tone, s));
        QCOMPARE(layerSettings(tone).shape, shape);
    }
}

void KomaToneTest::testToneFollowsSelection()
{
    ToneDocument d;
    KisSelectionSP selection = new KisSelection();
    selection->pixelSelection()->select(QRect(0, 0, 150, 300));
    Settings s;
    s.density = 0.6;
    KisNodeSP tone = d.addTone(s, selection);
    QVERIFY(coverage(tone, QRect(20, 20, 100, 200)) > 0.5);
    QCOMPARE(coverage(tone, QRect(170, 20, 100, 200)), 0.0);
}

void KomaToneTest::testChangeWithUndo()
{
    ToneDocument d;
    Settings s;
    s.density = 0.2;
    KisNodeSP tone = d.addTone(s);
    QVERIFY(!changeCommand(tone, s));

    Settings darker = s;
    darker.density = 0.7;
    d.image->undoAdapter()->addCommand(changeCommand(tone, darker));
    d.settle();
    QVERIFY(qAbs(layerSettings(tone).density - 0.7) < 1e-6);
    QVERIFY(coverage(tone, QRect(50, 50, 200, 200)) > 0.6);

    d.doc->undoStack()->undo();
    d.settle();
    QVERIFY(qAbs(layerSettings(tone).density - 0.2) < 1e-6);
    QVERIFY(coverage(tone, QRect(50, 50, 200, 200)) < 0.3);
}

void KomaToneTest::testEffectTurnsGreyIntoDots()
{
    ToneDocument d;
    KisPaintLayerSP layer = new KisPaintLayer(d.image, "shading", OPACITY_OPAQUE_U8);
    // Grey on the left half, nothing on the right.
    layer->paintDevice()->fill(QRect(0, 0, 150, 300), KoColor(QColor(128, 128, 128), d.image->colorSpace()));
    d.image->addNode(layer, d.image->root());
    d.settle();
    QCOMPARE(coverage(layer, QRect(20, 20, 100, 200)), 1.0);

    Settings s;
    s.color = Qt::black;
    d.image->undoAdapter()->addCommand(addEffectCommand(d.image, layer, s));
    d.settle();
    KisNodeSP effect = toneEffect(layer);
    QVERIFY(effect);
    QCOMPARE(KomaComicNodeRoles::role(effect.data()), KomaComicNodeRoles::Role::ToneEffect);
    QVERIFY(!addEffectCommand(d.image, layer, s));

    const qreal covered = coverage(layer, QRect(20, 20, 100, 200));
    QVERIFY2(covered > 0.35 && covered < 0.65, qPrintable(QString::number(covered)));
    QCOMPARE(coverage(layer, QRect(170, 20, 100, 200)), 0.0);
    QCOMPARE(effectSettings(effect).frequency, s.frequency);

    d.image->undoAdapter()->addCommand(removeEffectCommand(d.image, layer));
    d.settle();
    QVERIFY(!toneEffect(layer));
    QCOMPARE(coverage(layer, QRect(20, 20, 100, 200)), 1.0);
}

void KomaToneTest::testToneSurvivesSaveAndReload()
{
    ToneDocument d;
    Settings s;
    s.frequency = 72;
    s.density = 0.45;
    s.shape = Shape::Diamond;
    s.angle = 15;
    KisNodeSP tone = d.addTone(s);
    KisPaintLayerSP layer = new KisPaintLayer(d.image, "shading", OPACITY_OPAQUE_U8);
    d.image->addNode(layer, d.image->root());
    d.image->undoAdapter()->addCommand(addEffectCommand(d.image, layer, s));
    d.settle();

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("tones.kra");
    QVERIFY(d.doc->exportDocumentSync(path, KisDocument::nativeFormatMimeType()));

    QScopedPointer<KisDocument> reloaded(KisPart::instance()->createDocument());
    reloaded->setFileBatchMode(true);
    QVERIFY(reloaded->openPath(path));
    reloaded->image()->waitForDone();
    KisNodeSP root = reloaded->image()->root();
    KisNodeSP loadedTone = KisLayerUtils::findNodeByName(root, "Tone 1");
    QVERIFY(isToneLayer(loadedTone));
    QVERIFY(layerSettings(loadedTone) == s);
    KisNodeSP effect = toneEffect(KisLayerUtils::findNodeByName(root, "shading"));
    QVERIFY(effect);
    QCOMPARE(effectSettings(effect).shape, Shape::Diamond);
}

KISTEST_MAIN(KomaToneTest)
