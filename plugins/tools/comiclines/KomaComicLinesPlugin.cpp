/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QObject>
#include <QVariantList>

#include <kpluginfactory.h>

#include <KoToolRegistry.h>

#include "KomaEffectLinesTool.h"

class KomaComicLinesPlugin : public QObject
{
    Q_OBJECT
public:
    KomaComicLinesPlugin(QObject *parent, const QVariantList &)
        : QObject(parent)
    {
        KoToolRegistry::instance()->add(new KomaEffectLinesToolFactory(KomaEffectLines::Kind::Focus));
        KoToolRegistry::instance()->add(new KomaEffectLinesToolFactory(KomaEffectLines::Kind::Speed));
        KoToolRegistry::instance()->add(new KomaEffectLinesToolFactory(KomaEffectLines::Kind::Flash));
    }
};

K_PLUGIN_FACTORY_WITH_JSON(KomaComicLinesPluginFactory, "kritacomiclines.json", registerPlugin<KomaComicLinesPlugin>();)

#include "KomaComicLinesPlugin.moc"
