/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFrameFolderTest.h"

#include <QPainterPath>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KoShapeMoveCommand.h>
#include <KomaComicNodeRoles.h>
#include <kis_group_layer.h>
#include <kis_layer_utils.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_undo_adapter.h>
#include <kundo2command.h>
#include <kundo2stack.h>

#include "KisDocument.h"
#include "KisPart.h"
#include "comic/KomaFrameFolder.h"

#include <KoPathShape.h>
#include <KoShapeStroke.h>
#include <kistest.h>
#include <testutil.h>

#include "flake/kis_shape_layer.h"
#include "flake/kis_shape_controller.h"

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

namespace
{
/// A document with an image at 1 ppi, so document units are pixels.
struct ComicDocument {
    ComicDocument()
        : doc(KisPart::instance()->createDocument())
    {
        doc->setFileBatchMode(true);
        const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
        image = new KisImage(doc->createUndoStore(), 400, 300, cs, "frames");
        image->setResolution(1.0, 1.0);
        doc->setCurrentImage(image);
    }

    /// Adds a frame folder with one panel and fills its drawing layer.
    KisNodeSP addFrame(const QRectF &panel, qreal lineWidth)
    {
        QPainterPath path;
        path.addRect(panel);
        KomaFrameFolder::Style style;
        style.lineWidth = lineWidth;
        KisNodeSP folder;
        image->undoAdapter()->addCommand(KomaFrameFolder::createFrameFolderCommand(
            image, doc->shapeController(), image->root(), image->root()->lastChild(), {path}, style,
            "Frame 1", &folder));
        settle();
        KisPaintLayer *drawing = qobject_cast<KisPaintLayer*>(folder->firstChild().data());
        drawing->paintDevice()->fill(image->bounds(), KoColor(Qt::red, image->colorSpace()));
        drawing->setDirty();
        settle();
        return folder;
    }

    /// Lets queued clip syncs and projection updates finish.
    void settle()
    {
        // Selection updates are compressed, so let some time pass too.
        for (int i = 0; i < 5; ++i) {
            QTest::qWait(20);
            image->waitForDone();
        }
    }

    QColor pixel(int x, int y)
    {
        return image->projection()->pixel(QPoint(x, y)).toQColor();
    }

    QScopedPointer<KisDocument> doc;
    KisImageSP image;
};

KoShape *panelShape(KisNodeSP folder)
{
    KisShapeLayer *border = dynamic_cast<KisShapeLayer*>(KomaComicNodeRoles::frameBorderLayer(folder).data());
    return border && !border->shapes().isEmpty() ? border->shapes().first() : nullptr;
}
}

void KomaFrameFolderTest::testClipOutlineCoversBorder()
{
    QPainterPath panel;
    panel.addRect(10, 10, 100, 50);
    KomaFrameFolder::Style style;
    style.lineWidth = 6;
    QScopedPointer<KoShape> shape(KomaFrameFolder::createPanelShape(panel, style));
    const QPainterPath clip = KomaFrameFolder::clipOutline({shape.data()}, QTransform::fromScale(4, 4));
    // The outer half of the border line (3 units) is inside, nothing beyond it.
    QVERIFY(clip.contains(QPointF(60, 35)));
    QVERIFY(clip.contains(QPointF(7.5, 35)));
    QVERIFY(clip.contains(QPointF(112.5, 8)));
    QVERIFY(!clip.contains(QPointF(6.5, 35)));
    QVERIFY(!clip.contains(QPointF(60, 64)));
}

void KomaFrameFolderTest::testFolderClipsToPanel()
{
    ComicDocument comic;
    KisNodeSP folder = comic.addFrame(QRectF(50, 50, 200, 150), 4);
    using namespace KomaComicNodeRoles;
    QCOMPARE(role(folder.data()), Role::Frame);
    QVERIFY(frameBorderLayer(folder));
    QVERIFY(frameClipMask(folder));

    QCOMPARE(comic.pixel(150, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(20, 20).alpha(), 0);
    QCOMPARE(comic.pixel(45, 120).alpha(), 0);
    QCOMPARE(comic.pixel(50, 120), QColor(Qt::black));   // the border line

    // Moving the panel moves what the folder shows; the drawing stays put.
    KoShape *shape = panelShape(folder);
    QVERIFY(shape);
    QList<QPointF> before {shape->absolutePosition()};
    QList<QPointF> after {shape->absolutePosition() + QPointF(100, 0)};
    comic.image->undoAdapter()->addCommand(new KoShapeMoveCommand({shape}, before, after));
    comic.settle();
    QCOMPARE(comic.pixel(100, 120).alpha(), 0);
    QCOMPARE(comic.pixel(300, 120), QColor(Qt::red));

    comic.doc->undoStack()->undo();
    comic.settle();
    QCOMPARE(comic.pixel(100, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(300, 120).alpha(), 0);
}

void KomaFrameFolderTest::testClipFollowsBorderAfterReload()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("frames.kra");
    {
        ComicDocument comic;
        comic.addFrame(QRectF(50, 50, 200, 150), 4);
        QVERIFY(comic.doc->exportDocumentSync(path, KisDocument::nativeFormatMimeType()));
    }

    QScopedPointer<KisDocument> reloaded(KisPart::instance()->createDocument());
    reloaded->setFileBatchMode(true);
    QVERIFY(reloaded->openPath(path));
    KisImageSP image = reloaded->image();
    auto settle = [&] {
        // Selection updates are compressed, so let some time pass too.
        for (int i = 0; i < 5; ++i) {
            QTest::qWait(20);
            image->waitForDone();
        }
    };
    settle();
    auto pixel = [&](int x, int y) { return image->projection()->pixel(QPoint(x, y)).toQColor(); };
    QCOMPARE(pixel(150, 120), QColor(Qt::red));
    QCOMPARE(pixel(20, 20).alpha(), 0);

    KisNodeSP folder = KisLayerUtils::findNodeByName(image->root(), "Frame 1");
    KoShape *shape = panelShape(folder);
    QVERIFY(shape);
    QList<QPointF> before {shape->absolutePosition()};
    QList<QPointF> after {shape->absolutePosition() + QPointF(100, 0)};
    image->undoAdapter()->addCommand(new KoShapeMoveCommand({shape}, before, after));
    settle();
    QCOMPARE(pixel(100, 120).alpha(), 0);
    QCOMPARE(pixel(300, 120), QColor(Qt::red));
}

void KomaFrameFolderTest::testSplitPanelLeavesGutter()
{
    QPainterPath panel;
    panel.addRect(0, 0, 200, 100);
    const QList<QPainterPath> pieces =
        KomaFrameFolder::splitPanel(panel, QLineF(100, 50, 100, 60), 20, QTransform::fromScale(4, 4));
    QCOMPARE(pieces.size(), 2);
    const QRectF a = pieces[0].boundingRect();
    const QRectF b = pieces[1].boundingRect();
    const QRectF leftPiece = a.left() < b.left() ? a : b;
    const QRectF rightPiece = a.left() < b.left() ? b : a;
    QVERIFY(qAbs(leftPiece.right() - 90) < 0.5);
    QVERIFY(qAbs(rightPiece.left() - 110) < 0.5);
    QVERIFY(qAbs(leftPiece.height() - 100) < 0.5);

    // A line that misses the panel does not divide it.
    QVERIFY(KomaFrameFolder::splitPanel(panel, QLineF(300, 0, 300, 10), 20, QTransform::fromScale(4, 4)).isEmpty());
}

namespace
{
/// Divides the page's frame with a vertical drag through x = 150.
KUndo2Command *divideAtCentre(ComicDocument &comic, KomaFrameFolder::DivideMode mode)
{
    return KomaFrameFolder::divideFramesCommand(comic.image, comic.doc->shapeController(),
                                                QPointF(150, 70), QPointF(150, 180), 20, mode);
}
}

void KomaFrameFolderTest::testDivideKeepsFolder()
{
    ComicDocument comic;
    KisNodeSP folder = comic.addFrame(QRectF(50, 50, 200, 150), 4);
    KUndo2Command *divide = divideAtCentre(comic, KomaFrameFolder::DivideMode::KeepFolder);
    QVERIFY(divide);
    comic.image->undoAdapter()->addCommand(divide);
    comic.settle();

    QCOMPARE(KomaFrameFolder::frameFolders(comic.image).size(), 1);
    QCOMPARE(KomaFrameFolder::panelOutlines(folder).size(), 2);
    QCOMPARE(comic.pixel(100, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(200, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(150, 120).alpha(), 0);   // the gutter

    comic.doc->undoStack()->undo();
    comic.settle();
    QCOMPARE(KomaFrameFolder::panelOutlines(folder).size(), 1);
    QCOMPARE(comic.pixel(150, 120), QColor(Qt::red));
}

void KomaFrameFolderTest::testDivideDuplicatesFolder()
{
    ComicDocument comic;
    comic.addFrame(QRectF(50, 50, 200, 150), 4);
    comic.image->undoAdapter()->addCommand(divideAtCentre(comic, KomaFrameFolder::DivideMode::DuplicateFolder));
    comic.settle();

    const QList<KisNodeSP> frames = KomaFrameFolder::frameFolders(comic.image);
    QCOMPARE(frames.size(), 2);
    for (KisNodeSP frame : frames) {
        QCOMPARE(KomaFrameFolder::panelOutlines(frame).size(), 1);
    }
    // Both halves show the drawing, which was copied into the new folder.
    QCOMPARE(comic.pixel(100, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(200, 120), QColor(Qt::red));
    QCOMPARE(comic.pixel(150, 120).alpha(), 0);

    comic.doc->undoStack()->undo();
    comic.settle();
    QCOMPARE(KomaFrameFolder::frameFolders(comic.image).size(), 1);
    QCOMPARE(comic.pixel(150, 120), QColor(Qt::red));
}

void KomaFrameFolderTest::testDivideMakesEmptyFolder()
{
    ComicDocument comic;
    comic.addFrame(QRectF(50, 50, 200, 150), 4);
    comic.image->undoAdapter()->addCommand(divideAtCentre(comic, KomaFrameFolder::DivideMode::EmptyFolder));
    comic.settle();

    QCOMPARE(KomaFrameFolder::frameFolders(comic.image).size(), 2);
    // One half keeps the drawing, the other is a new empty frame.
    const bool leftRed = comic.pixel(100, 120) == QColor(Qt::red);
    const bool rightRed = comic.pixel(200, 120) == QColor(Qt::red);
    QVERIFY(leftRed != rightRed);
    QCOMPARE(comic.pixel(150, 120).alpha(), 0);
}

void KomaFrameFolderTest::testDivideNamesEachNewFolder()
{
    ComicDocument comic;
    QPainterPath left;
    left.addRect(QRectF(20, 20, 120, 200));
    QPainterPath right;
    right.addRect(QRectF(160, 20, 120, 200));
    comic.image->undoAdapter()->addCommand(KomaFrameFolder::createFrameFolderCommand(
        comic.image, comic.doc->shapeController(), comic.image->root(), comic.image->root()->lastChild(),
        {left, right}, KomaFrameFolder::Style(), "Frame 1"));
    comic.settle();

    // One cut across both panels gives each a new folder, with its own name.
    comic.image->undoAdapter()->addCommand(KomaFrameFolder::divideFramesCommand(
        comic.image, comic.doc->shapeController(), QPointF(0, 120), QPointF(300, 120), 10,
        KomaFrameFolder::DivideMode::EmptyFolder));
    comic.settle();
    QStringList names;
    for (KisNodeSP frame : KomaFrameFolder::frameFolders(comic.image)) {
        names.append(frame->name());
    }
    names.sort();
    QCOMPARE(names, QStringList({"Frame 1", "Frame 2", "Frame 3"}));
}

void KomaFrameFolderTest::testDivideLeavesLockedFrames()
{
    ComicDocument comic;
    KisNodeSP folder = comic.addFrame(QRectF(50, 50, 200, 150), 4);
    folder->setUserLocked(true);
    QVERIFY(!divideAtCentre(comic, KomaFrameFolder::DivideMode::KeepFolder));
    QCOMPARE(KomaFrameFolder::panelOutlines(folder).size(), 1);

    folder->setUserLocked(false);
    folder->setVisible(false);
    QVERIFY(!divideAtCentre(comic, KomaFrameFolder::DivideMode::KeepFolder));
}

KISTEST_MAIN(KomaFrameFolderTest)
