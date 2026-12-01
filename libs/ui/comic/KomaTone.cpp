/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaTone.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2command.h>

#include <KisGlobalResourcesInterface.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <KomaComicNodeRoles.h>
#include <commands/kis_change_filter_command.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands/kis_image_layer_remove_command.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_configuration.h>
#include <filter/kis_filter_registry.h>
#include <generator/kis_generator.h>
#include <generator/kis_generator_layer.h>
#include <generator/kis_generator_registry.h>
#include <kis_filter_mask.h>
#include <kis_image.h>
#include <kis_layer.h>
#include <kis_selection.h>

namespace KomaTone
{

namespace
{
const char configGroup[] = "KomaTone";
const QString generatorId = QStringLiteral("screentone");
const QString filterId = QStringLiteral("halftone");
/// Where the halftone filter keeps its intensity screen's settings.
const QString effectPrefix = QStringLiteral("intensity_");
const QString effectScreenPrefix = QStringLiteral("intensity_generator_screentone_");

// The screentone generator's patterns and shapes (KisScreentoneGeneratorConfiguration.h).
constexpr int patternDots = 0;
constexpr int patternLines = 1;
constexpr int shapeRound = 0;
constexpr int shapeDiamond = 2;
constexpr int shapeSquare = 3;
constexpr int shapeEllipse = 4;
constexpr int shapeStraightLines = 0;

void screenShape(Shape shape, int *pattern, int *generatorShape)
{
    *pattern = shape == Shape::Lines ? patternLines : patternDots;
    switch (shape) {
    case Shape::Round:
        *generatorShape = shapeRound;
        break;
    case Shape::Square:
        *generatorShape = shapeSquare;
        break;
    case Shape::Diamond:
        *generatorShape = shapeDiamond;
        break;
    case Shape::Ellipse:
        *generatorShape = shapeEllipse;
        break;
    case Shape::Lines:
        *generatorShape = shapeStraightLines;
        break;
    }
}

Shape shapeOf(int pattern, int generatorShape)
{
    if (pattern == patternLines) {
        return Shape::Lines;
    }
    switch (generatorShape) {
    case shapeSquare:
        return Shape::Square;
    case shapeDiamond:
        return Shape::Diamond;
    case shapeEllipse:
        return Shape::Ellipse;
    default:
        return Shape::Round;
    }
}

/// Writes the screen of @p settings into @p config, each key starting with @p prefix.
void writeScreen(KisFilterConfigurationSP config, const QString &prefix, const Settings &settings, qreal pixelsPerInch)
{
    int pattern = patternDots;
    int shape = shapeRound;
    screenShape(settings.shape, &pattern, &shape);
    config->setProperty(prefix + "pattern", pattern);
    config->setProperty(prefix + "shape", shape);
    config->setProperty(prefix + "size_mode", 0);      // resolution based
    config->setProperty(prefix + "units", 0);          // inches
    config->setProperty(prefix + "resolution", pixelsPerInch);
    config->setProperty(prefix + "frequency_x", settings.frequency);
    config->setProperty(prefix + "frequency_y", settings.frequency);
    config->setProperty(prefix + "constrain_frequency", true);
    config->setProperty(prefix + "rotation", settings.angle);
}

Settings readScreen(KisFilterConfigurationSP config, const QString &prefix)
{
    Settings s;
    s.shape = shapeOf(config->getInt(prefix + "pattern", patternDots), config->getInt(prefix + "shape", shapeRound));
    s.frequency = config->getDouble(prefix + "frequency_x", s.frequency);
    s.angle = config->getDouble(prefix + "rotation", s.angle);
    return s;
}

QVariant colorValue(const QColor &color)
{
    QVariant value;
    value.setValue(KoColor(color, KoColorSpaceRegistry::instance()->rgb8()));
    return value;
}

KisNodeFilterInterface *filterInterface(KisNodeSP node)
{
    return dynamic_cast<KisNodeFilterInterface*>(node.data());
}
}

QStringList shapeNames()
{
    return {i18nc("Screentone dot shape", "Round"), i18nc("Screentone dot shape", "Square"),
            i18nc("Screentone dot shape", "Diamond"), i18nc("Screentone dot shape", "Ellipse"),
            i18nc("Screentone pattern", "Lines")};
}

Settings Settings::fromConfig()
{
    const KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    Settings s;
    s.frequency = qBound(5.0, group.readEntry("Frequency", s.frequency), 300.0);
    s.density = qBound(0.0, group.readEntry("Density", s.density), 1.0);
    s.shape = Shape(qBound(0, group.readEntry("Shape", int(s.shape)), int(Shape::Lines)));
    s.angle = group.readEntry("Angle", s.angle);
    s.color = group.readEntry("Color", s.color);
    return s;
}

void Settings::saveToConfig() const
{
    KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    group.writeEntry("Frequency", frequency);
    group.writeEntry("Density", density);
    group.writeEntry("Shape", int(shape));
    group.writeEntry("Angle", angle);
    group.writeEntry("Color", color);
}

bool Settings::operator==(const Settings &other) const
{
    return qFuzzyCompare(frequency, other.frequency) && qFuzzyCompare(1.0 + density, 1.0 + other.density)
        && shape == other.shape && qFuzzyCompare(1.0 + angle, 1.0 + other.angle) && color == other.color;
}

qreal pixelsPerInch(KisImageSP image)
{
    // Image resolutions are pixels per point.
    return image && image->xRes() > 0 ? image->xRes() * 72.0 : 300.0;
}

KisFilterConfigurationSP layerConfiguration(const Settings &settings, qreal pixelsPerInch)
{
    KisGeneratorSP generator = KisGeneratorRegistry::instance()->get(generatorId);
    if (!generator) {
        return nullptr;
    }
    KisFilterConfigurationSP config = generator->defaultConfiguration(KisGlobalResourcesInterface::instance());
    writeScreen(config, QString(), settings, pixelsPerInch);
    config->setProperty("foreground_color", colorValue(settings.color));
    config->setProperty("foreground_opacity", 100);
    config->setProperty("background_opacity", 0);
    config->setProperty("invert", false);
    // At full contrast the screen is a threshold: brightness sets how much
    // of the area is paper, so the dots cover the rest.
    config->setProperty("contrast", 100.0);
    config->setProperty("brightness", 100.0 * (1.0 - qBound(0.0, settings.density, 1.0)));
    return config;
}

KisFilterConfigurationSP effectConfiguration(const Settings &settings, qreal pixelsPerInch)
{
    KisFilterSP filter = KisFilterRegistry::instance()->get(filterId);
    if (!filter) {
        return nullptr;
    }
    KisFilterConfigurationSP config = filter->defaultConfiguration(KisGlobalResourcesInterface::instance());
    config->setProperty("mode", "intensity");
    config->setProperty(effectPrefix + "generator", generatorId);
    writeScreen(config, effectScreenPrefix, settings, pixelsPerInch);
    config->setProperty(effectPrefix + "hardness", 100.0);
    config->setProperty(effectPrefix + "invert", false);
    config->setProperty(effectPrefix + "foreground_color", colorValue(settings.color));
    config->setProperty(effectPrefix + "foreground_opacity", 100);
    // Paper between the dots is clear, so the layers below show through.
    config->setProperty(effectPrefix + "background_opacity", 0);
    return config;
}

bool isToneLayer(KisNodeSP node)
{
    return node && KomaComicNodeRoles::role(node.data()) == KomaComicNodeRoles::Role::ToneLayer
        && dynamic_cast<KisGeneratorLayer*>(node.data());
}

Settings layerSettings(KisNodeSP node)
{
    KisNodeFilterInterface *filter = filterInterface(node);
    if (!isToneLayer(node) || !filter || !filter->filter()) {
        return Settings();
    }
    KisFilterConfigurationSP config = filter->filter();
    Settings s = readScreen(config, QString());
    s.density = qBound(0.0, 1.0 - config->getDouble("brightness", 70.0) / 100.0, 1.0);
    s.color = config->getColor("foreground_color").toQColor();
    return s;
}

KisNodeSP toneEffect(KisNodeSP layer)
{
    if (!layer) {
        return KisNodeSP();
    }
    for (KisNodeSP child = layer->firstChild(); child; child = child->nextSibling()) {
        if (KomaComicNodeRoles::role(child.data()) == KomaComicNodeRoles::Role::ToneEffect
            && dynamic_cast<KisFilterMask*>(child.data())) {
            return child;
        }
    }
    return KisNodeSP();
}

Settings effectSettings(KisNodeSP mask)
{
    KisNodeFilterInterface *filter = filterInterface(mask);
    if (!filter || !filter->filter()) {
        return Settings();
    }
    KisFilterConfigurationSP config = filter->filter();
    Settings s = readScreen(config, effectScreenPrefix);
    s.color = config->getColor(effectPrefix + "foreground_color").toQColor();
    return s;
}

KisLayerSP createToneLayer(KisImageSP image, const Settings &settings, KisSelectionSP selection, const QString &name)
{
    KisFilterConfigurationSP config = layerConfiguration(settings, pixelsPerInch(image));
    if (!image || !config) {
        return KisLayerSP();
    }
    KisSelectionSP area = selection ? new KisSelection(*selection) : KisSelectionSP();
    KisGeneratorLayerSP layer = new KisGeneratorLayer(image, name, config->cloneWithResourcesSnapshot(), area);
    KomaComicNodeRoles::setRole(layer.data(), KomaComicNodeRoles::Role::ToneLayer);
    return layer;
}

KUndo2Command *changeCommand(KisNodeSP node, const Settings &settings)
{
    KisNodeFilterInterface *filter = filterInterface(node);
    if (!filter || !filter->filter() || !node->image()) {
        return nullptr;
    }
    const bool layer = isToneLayer(node);
    const Settings before = layer ? layerSettings(node) : effectSettings(node);
    if (before == settings) {
        return nullptr;
    }
    const qreal ppi = pixelsPerInch(node->image().toStrongRef());
    KisFilterConfigurationSP after = layer ? layerConfiguration(settings, ppi) : effectConfiguration(settings, ppi);
    if (!after) {
        return nullptr;
    }
    KUndo2Command *command = new KisChangeFilterCmd(node, filter->filter()->cloneWithResourcesSnapshot(),
                                                    after->cloneWithResourcesSnapshot());
    command->setText(layer ? kundo2_i18n("Change Tone") : kundo2_i18n("Change Tone Effect"));
    return command;
}

KUndo2Command *addEffectCommand(KisImageSP image, KisNodeSP layer, const Settings &settings)
{
    KisLayer *parent = dynamic_cast<KisLayer*>(layer.data());
    KisFilterConfigurationSP config = effectConfiguration(settings, pixelsPerInch(image));
    if (!image || !parent || !config || toneEffect(layer)) {
        return nullptr;
    }
    KisFilterMaskSP mask = new KisFilterMask(image, i18nc("Layer effect turning greys into dots", "Tone"));
    mask->initSelection(KisLayerSP(parent));
    mask->setFilter(config->cloneWithResourcesSnapshot());
    KomaComicNodeRoles::setRole(mask.data(), KomaComicNodeRoles::Role::ToneEffect);

    KUndo2Command *command = new KisImageLayerAddCommand(image, mask, layer, layer->lastChild());
    command->setText(kundo2_i18n("Add Tone Effect"));
    return command;
}

KUndo2Command *removeEffectCommand(KisImageSP image, KisNodeSP layer)
{
    KisNodeSP mask = toneEffect(layer);
    if (!image || !mask) {
        return nullptr;
    }
    KUndo2Command *command = new KisImageLayerRemoveCommand(image, mask);
    command->setText(kundo2_i18n("Remove Tone Effect"));
    return command;
}

}
