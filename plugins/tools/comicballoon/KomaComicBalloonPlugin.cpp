/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QObject>
#include <QVariantList>

#include <kpluginfactory.h>

#include <KoToolRegistry.h>

#include "KomaBalloonTool.h"

class KomaComicBalloonPlugin : public QObject
{
    Q_OBJECT
public:
    KomaComicBalloonPlugin(QObject *parent, const QVariantList &)
        : QObject(parent)
    {
        KoToolRegistry::instance()->add(new KomaBalloonToolFactory(KomaBalloonTool::Mode::Ellipse));
        KoToolRegistry::instance()->add(new KomaBalloonToolFactory(KomaBalloonTool::Mode::Rounded));
        KoToolRegistry::instance()->add(new KomaBalloonToolFactory(KomaBalloonTool::Mode::Pen));
        KoToolRegistry::instance()->add(new KomaBalloonToolFactory(KomaBalloonTool::Mode::Tail));
    }
};

K_PLUGIN_FACTORY_WITH_JSON(KomaComicBalloonPluginFactory, "kritacomicballoon.json", registerPlugin<KomaComicBalloonPlugin>();)

#include "KomaComicBalloonPlugin.moc"
