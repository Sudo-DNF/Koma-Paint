/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QObject>
#include <QVariantList>

#include <kpluginfactory.h>

#include <KoToolRegistry.h>

#include "KomaFrameTool.h"

class KomaComicFramePlugin : public QObject
{
    Q_OBJECT
public:
    KomaComicFramePlugin(QObject *parent, const QVariantList &)
        : QObject(parent)
    {
        KoToolRegistry::instance()->add(new KomaFrameToolFactory(KomaFrameTool::Mode::Rectangle));
        KoToolRegistry::instance()->add(new KomaFrameToolFactory(KomaFrameTool::Mode::Polyline));
        KoToolRegistry::instance()->add(new KomaFrameToolFactory(KomaFrameTool::Mode::Pen));
        KoToolRegistry::instance()->add(new KomaFrameToolFactory(KomaFrameTool::Mode::Divide));
    }
};

K_PLUGIN_FACTORY_WITH_JSON(KomaComicFramePluginFactory, "kritacomicframe.json", registerPlugin<KomaComicFramePlugin>();)

#include "KomaComicFramePlugin.moc"
