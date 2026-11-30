/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaSubToolGroupPinsTest.h"

#include <QSignalSpy>

#include <KSharedConfig>

#include "KomaSubToolGroupPins.h"

namespace
{
KSharedConfigPtr openConfig(const QString &path)
{
    return KSharedConfig::openConfig(path, KConfig::SimpleConfig);
}

const QString ink = QStringLiteral("Ink");
const QString pencil = QStringLiteral("Pencil");
const QString watercolor = QStringLiteral("Watercolor");
}

void KomaSubToolGroupPinsTest::init()
{
    // Each test starts on its own empty configuration file.
    ++m_round;
}

QString KomaSubToolGroupPinsTest::configPath() const
{
    return m_dir.filePath(QStringLiteral("subtoolpins-%1rc").arg(m_round));
}

void KomaSubToolGroupPinsTest::testPinning()
{
    KomaSubToolGroupPins pins(openConfig(configPath()));
    QSignalSpy spy(&pins, &KomaSubToolGroupPins::pinnedGroupsChanged);
    QVERIFY(pins.pinnedGroups().isEmpty());

    pins.setPinned(ink, true);
    pins.setPinned(pencil, true);
    pins.setPinned(ink, true);
    pins.setPinned(QString(), true);
    QCOMPARE(pins.pinnedGroups(), QStringList({ink, pencil}));
    QCOMPARE(spy.count(), 2);
    QVERIFY(pins.isPinned(ink));

    pins.setPinned(ink, false);
    pins.setPinned(watercolor, false);
    QCOMPARE(pins.pinnedGroups(), QStringList({pencil}));
    QVERIFY(!pins.isPinned(ink));
    QCOMPARE(spy.count(), 3);
}

void KomaSubToolGroupPinsTest::testMoving()
{
    KomaSubToolGroupPins pins(openConfig(configPath()));
    pins.setPinned(ink, true);
    pins.setPinned(pencil, true);
    pins.setPinned(watercolor, true);
    QSignalSpy spy(&pins, &KomaSubToolGroupPins::pinnedGroupsChanged);

    pins.movePinned(watercolor, -1);
    QCOMPARE(pins.pinnedGroups(), QStringList({ink, watercolor, pencil}));
    pins.movePinned(ink, -1);
    pins.movePinned(QStringLiteral("Missing"), 1);
    QCOMPARE(spy.count(), 1);
    pins.movePinned(ink, 5);
    QCOMPARE(pins.pinnedGroups(), QStringList({watercolor, pencil, ink}));
    QCOMPARE(spy.count(), 2);
}

void KomaSubToolGroupPinsTest::testCurrentGroup()
{
    KomaSubToolGroupPins pins(openConfig(configPath()));
    QSignalSpy spy(&pins, &KomaSubToolGroupPins::currentGroupChanged);

    pins.setCurrentGroup(ink);
    pins.setCurrentGroup(ink);
    pins.setCurrentGroup(QString());
    QCOMPARE(pins.currentGroup(), ink);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().first().toString(), ink);
}

void KomaSubToolGroupPinsTest::testLastPresets()
{
    KomaSubToolGroupPins pins(openConfig(configPath()));
    QSignalSpy spy(&pins, &KomaSubToolGroupPins::lastPresetChanged);
    QVERIFY(pins.lastPreset(ink).isEmpty());

    pins.setLastPreset(ink, QStringLiteral("Basic-1"));
    pins.setLastPreset(ink, QStringLiteral("Basic-1"));
    pins.setLastPreset(pencil, QString());
    QCOMPARE(pins.lastPreset(ink), QStringLiteral("Basic-1"));
    QVERIFY(pins.lastPreset(pencil).isEmpty());
    QCOMPARE(spy.count(), 1);
}

void KomaSubToolGroupPinsTest::testPersistence()
{
    {
        KomaSubToolGroupPins pins(openConfig(configPath()));
        pins.setPinned(ink, true);
        pins.setPinned(pencil, true);
        pins.setCurrentGroup(pencil);
        pins.setLastPreset(ink, QStringLiteral("Basic-5 Size"));
        openConfig(configPath())->sync();
    }

    KSharedConfigPtr config = openConfig(configPath());
    config->reparseConfiguration();
    KomaSubToolGroupPins pins(config);
    QCOMPARE(pins.pinnedGroups(), QStringList({ink, pencil}));
    QCOMPARE(pins.currentGroup(), pencil);
    QCOMPARE(pins.lastPreset(ink), QStringLiteral("Basic-5 Size"));
}

SIMPLE_TEST_MAIN(KomaSubToolGroupPinsTest)
