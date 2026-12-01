/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaFontRegistryBenchmark.h"

#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>
#include <QTest>

#include <KoFFWWSConverter.h>
#include <KoFontRegistry.h>

void KomaFontRegistryBenchmark::benchmarkLoadFonts()
{
    QElapsedTimer timer;
    timer.start();
    const QList<KoFontFamilyWWSRepresentation> families = KoFontRegistry::instance()->collectRepresentations();
    qInfo() << "Loaded" << families.size() << "font families in" << timer.elapsed() << "ms";
    QVERIFY(!families.isEmpty());

    const QString dumpPath = qEnvironmentVariable("KOMA_FONT_DUMP");
    if (dumpPath.isEmpty()) {
        return;
    }
    QFile file(dumpPath);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&file);
    for (const KoFontFamilyWWSRepresentation &family : families) {
        out << family.fontFamilyName << " | " << family.typographicFamilyName
            << " | type " << family.type << " variable " << family.isVariable
            << " | languages " << family.supportedLanguages.size();
        QStringList samples;
        for (auto it = family.sampleStrings.constBegin(); it != family.sampleStrings.constEnd(); ++it) {
            samples << it.key() + "=" + it.value();
        }
        samples.sort();
        out << " | samples " << samples.join(",");
        QStringList styles;
        for (const KoSvgText::FontFamilyStyleInfo &style : family.styles) {
            styles << style.debugInfo();
        }
        styles.sort();
        out << " | styles " << styles.join(";") << "\n";
    }
}

QTEST_MAIN(KomaFontRegistryBenchmark)
