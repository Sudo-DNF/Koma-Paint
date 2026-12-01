/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaEffectLines.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QtMath>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>
#include <kundo2command.h>

#include <KoAddRemoveShapeCommands.h>
#include <KoColorBackground.h>
#include <KoPathShape.h>
#include <KoShapeStroke.h>
#include <KoProperties.h>
#include <KomaComicNodeRoles.h>
#include <commands/kis_image_layer_add_command.h>
#include <kis_command_utils.h>
#include <kis_image.h>
#include <kis_node.h>

#include "KomaFrameFolder.h"
#include "KomaPathOutline.h"
#include "flake/kis_shape_layer.h"

namespace KomaEffectLines
{

namespace
{
const char configGroup[] = "KomaEffectLineTools";

/// A small, platform-independent random sequence, so a seed always draws the same lines.
class Random
{
public:
    explicit Random(quint32 seed)
        : m_state(quint64(seed) * 0x9E3779B97F4A7C15ULL + 1)
    {
    }

    /// A number in [0, 1).
    qreal next()
    {
        // SplitMix64.
        quint64 z = (m_state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        z ^= z >> 31;
        return qreal(z >> 11) / qreal(1ULL << 53);
    }

    /// A number in [-1, 1).
    qreal signedNext()
    {
        return 2 * next() - 1;
    }

private:
    quint64 m_state;
};

QPointF normalized(const QPointF &v)
{
    const qreal length = std::hypot(v.x(), v.y());
    return length > 0 ? v / length : QPointF(1, 0);
}

QPointF perpendicular(const QPointF &v)
{
    return QPointF(-v.y(), v.x());
}

/// A line thick at @p base, tapering to a point at @p tip.
void addWedge(QPainterPath &path, const QPointF &base, const QPointF &tip, qreal width)
{
    const QPointF across = perpendicular(normalized(base - tip)) * (width / 2);
    path.moveTo(base + across);
    path.lineTo(tip);
    path.lineTo(base - across);
    path.closeSubpath();
}

/// A line pointed at both ends, @p width wide in the middle.
void addSpindle(QPainterPath &path, const QPointF &from, const QPointF &to, qreal width)
{
    const QPointF across = perpendicular(normalized(to - from)) * width;
    const QPointF middle = (from + to) / 2;
    // The same turning direction as addWedge, so overlapping lines add up
    // under the non-zero fill rule instead of cancelling out.
    path.moveTo(from);
    path.quadTo(middle - across, to);
    path.quadTo(middle + across, from);
    path.closeSubpath();
}

/**
 * Where the line through @p point in direction @p direction is inside
 * @p rect: the parameters [enter, leave] along it. False if it misses.
 */
bool clipLine(const QRectF &rect, const QPointF &point, const QPointF &direction, qreal *enter, qreal *leave)
{
    qreal t0 = -std::numeric_limits<qreal>::max();
    qreal t1 = std::numeric_limits<qreal>::max();
    auto slab = [&](qreal p, qreal d, qreal low, qreal high) {
        if (qFuzzyIsNull(d)) {
            return p >= low && p <= high;
        }
        qreal a = (low - p) / d;
        qreal b = (high - p) / d;
        if (a > b) {
            std::swap(a, b);
        }
        t0 = qMax(t0, a);
        t1 = qMin(t1, b);
        return t0 <= t1;
    };
    if (!slab(point.x(), direction.x(), rect.left(), rect.right())
        || !slab(point.y(), direction.y(), rect.top(), rect.bottom())) {
        return false;
    }
    *enter = t0;
    *leave = t1;
    return true;
}

/// Steps through the lines, leaving gaps between bunches when grouping.
class Spacing
{
public:
    Spacing(const Settings &settings, Random &random)
        : m_settings(settings)
        , m_random(random)
    {
        startGroup();
    }

    /// How far to move on to the next line.
    qreal step()
    {
        qreal step = m_settings.gap * (1 + 0.9 * m_settings.gapDisarray * m_random.signedNext());
        if (m_settings.grouping && --m_leftInGroup <= 0) {
            step += m_settings.gap * qMax(0, m_settings.groupGap);
            startGroup();
        }
        return step;
    }

private:
    void startGroup()
    {
        const qreal size = qMax(1, m_settings.groupSize) * (1 + 0.5 * m_settings.gapDisarray * m_random.signedNext());
        m_leftInGroup = qMax(1, qRound(size));
    }

    const Settings &m_settings;
    Random &m_random;
    int m_leftInGroup {0};
};

qreal lineWidth(const Settings &settings, Random &random)
{
    return qMax(settings.lineWidth * 0.05, settings.lineWidth * (1 - settings.widthDisarray * random.next()));
}

QPainterPath focusLines(const Settings &settings)
{
    QPainterPath path;
    Random random(settings.seed);
    Spacing spacing(settings, random);
    const qreal first = settings.gap * random.next();
    for (qreal degrees = first; degrees < first + 360 - settings.gap / 2; degrees += spacing.step()) {
        const qreal a = qDegreesToRadians(degrees);
        const QPointF rim = settings.centre + QPointF(settings.radii.width() * qCos(a), settings.radii.height() * qSin(a));
        const QPointF outwards = rim == settings.centre ? QPointF(qCos(a), qSin(a)) : normalized(rim - settings.centre);

        const qreal width = lineWidth(settings, random);
        const qreal length = random.next(); // Drawn for every line, so a line's look never shifts the others.
        qreal enter = 0;
        qreal leave = 0;
        if (!clipLine(settings.area, rim, outwards, &enter, &leave) || leave <= 0) {
            continue;
        }
        enter = qMax<qreal>(0, enter);
        const qreal available = leave - enter;
        const qreal drawn = available * qBound(0.0, settings.length, 1.0) * (1 - settings.lengthDisarray * length);
        if (drawn <= 0) {
            continue;
        }
        // The thick end runs past the edge, so the area's border cuts it cleanly.
        const QPointF base = rim + outwards * (leave + width);
        const QPointF tip = rim + outwards * (leave - drawn);
        addWedge(path, base, tip, width);
    }
    return path;
}

QPainterPath flashLines(const Settings &settings)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    Random random(settings.seed);
    Spacing spacing(settings, random);
    const qreal reach = qBound(0.05, settings.length, 1.0);
    const QSizeF inner = settings.radii * (1.0 - reach);
    const qreal first = settings.gap * random.next();
    for (qreal degrees = first; degrees < first + 360 - settings.gap / 2; degrees += spacing.step()) {
        const qreal a = qDegreesToRadians(degrees);
        const QPointF direction(qCos(a), qSin(a));
        const QPointF base = settings.centre + QPointF(inner.width() * direction.x(), inner.height() * direction.y());
        const QPointF rim = settings.centre + QPointF(settings.radii.width() * direction.x(),
                                                      settings.radii.height() * direction.y());
        qreal width = lineWidth(settings, random);
        if (settings.outlined) {
            // A burst's spikes are as wide as their share of the centre, so
            // neighbours meet at the base and the outline reads as one star.
            const qreal slot = qDegreesToRadians(settings.gap) * (inner.width() + inner.height()) / 2;
            width = qMax(width, slot * 1.15);
        }
        const qreal length = random.next();
        const QPointF tip = base + (rim - base) * (1 - settings.lengthDisarray * length);
        if (QLineF(base, tip).length() <= 0) {
            continue;
        }
        // The thick end sits a little inside the centre, so spikes join up.
        const QPointF inwards = normalized(base - tip) * width;
        addWedge(path, base + inwards, tip, width);
    }
    if (settings.outlined) {
        // One burst: the centre and every spike merged into a single outline.
        QPainterPath centre;
        centre.addEllipse(settings.centre, inner.width() + settings.lineWidth, inner.height() + settings.lineWidth);
        path = path.united(centre).simplified();
    }
    return path;
}

QPainterPath speedLines(const Settings &settings)
{
    QPainterPath path;
    Random random(settings.seed);
    Spacing spacing(settings, random);
    const qreal a = qDegreesToRadians(settings.angle);
    const QPointF along(qCos(a), qSin(a));
    const QPointF across = perpendicular(along);
    const QPointF centre = settings.area.center();
    const qreal reach = (qAbs(across.x()) * settings.area.width() + qAbs(across.y()) * settings.area.height()) / 2;

    for (qreal offset = -reach + settings.gap * random.next(); offset < reach; offset += spacing.step()) {
        const qreal width = lineWidth(settings, random);
        const qreal length = random.next();
        const qreal place = random.next();
        const QPointF point = centre + across * offset;
        qreal enter = 0;
        qreal leave = 0;
        if (!clipLine(settings.area, point, along, &enter, &leave)) {
            continue;
        }
        const qreal available = leave - enter;
        const qreal drawn = available * qBound(0.0, settings.length, 1.0) * (1 - settings.lengthDisarray * length);
        if (drawn <= 0) {
            continue;
        }
        switch (settings.anchor) {
        case Anchor::Start:
            addWedge(path, point + along * (enter - width), point + along * (enter + drawn), width);
            break;
        case Anchor::End:
            addWedge(path, point + along * (leave + width), point + along * (leave - drawn), width);
            break;
        case Anchor::Middle: {
            const qreal from = enter + (available - drawn) * place;
            addSpindle(path, point + along * from, point + along * (from + drawn), width);
            break;
        }
        }
    }
    return path;
}

QString kindName(Kind kind)
{
    switch (kind) {
    case Kind::Focus:
        return QStringLiteral("focus");
    case Kind::Speed:
        return QStringLiteral("speed");
    case Kind::Flash:
        return QStringLiteral("flash");
    }
    return QString();
}

Kind kindFromName(const QString &name)
{
    if (name == QLatin1String("speed")) {
        return Kind::Speed;
    }
    if (name == QLatin1String("flash")) {
        return Kind::Flash;
    }
    return Kind::Focus;
}

QString effectName(Kind kind)
{
    switch (kind) {
    case Kind::Focus:
        return i18nc("Comic effect", "Focus Lines");
    case Kind::Speed:
        return i18nc("Comic effect", "Speed Lines");
    case Kind::Flash:
        return i18nc("Comic effect", "Flash");
    }
    return QString();
}

QString configPrefix(Kind kind)
{
    switch (kind) {
    case Kind::Focus:
        return QStringLiteral("Focus");
    case Kind::Speed:
        return QStringLiteral("Speed");
    case Kind::Flash:
        return QStringLiteral("Flash");
    }
    return QString();
}

/// Gives @p shape the fill and outline @p settings draw with.
void applyLook(KoPathShape *shape, const Settings &settings)
{
    shape->setFillRule(Qt::WindingFill);
    if (settings.kind == Kind::Flash && settings.outlined) {
        shape->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(Qt::white)));
        KoShapeStrokeSP stroke(new KoShapeStroke(qMax(0.01, settings.outlineWidth), settings.color));
        stroke->setJoinStyle(Qt::MiterJoin);
        shape->setStroke(stroke);
    } else {
        shape->setBackground(QSharedPointer<KoShapeBackground>(new KoColorBackground(settings.color)));
        shape->setStroke(KoShapeStrokeModelSP());
    }
}

QString anchorName(Anchor anchor)
{
    switch (anchor) {
    case Anchor::Start:
        return QStringLiteral("start");
    case Anchor::Middle:
        return QStringLiteral("middle");
    case Anchor::End:
        return QStringLiteral("end");
    }
    return QString();
}

Anchor anchorFromName(const QString &name)
{
    if (name == QLatin1String("start")) {
        return Anchor::Start;
    }
    if (name == QLatin1String("end")) {
        return Anchor::End;
    }
    return Anchor::Middle;
}

KoPathShape *createShape(const Settings &settings)
{
    QPainterPath lines = generate(settings);
    KoPathShape *shape = KoPathShape::createShapeFromPainterPath(lines);
    applyLook(shape, settings);
    shape->setName(effectName(settings.kind));
    // The lines are redrawn from the layer's settings, so they are edited
    // with the effect line tools rather than moved with the Object tool.
    shape->setSelectable(false);
    return shape;
}

/// Redraws the effect lines layer @p layer from @p text.
void apply(KisNodeSP layer, const QString &text)
{
    layer->setNodeProperty(KomaComicNodeRoles::effectLinesPropertyName(), text);
    KoPathShape *shape = linesShape(layer);
    if (!shape) {
        return;
    }
    const Settings settings = Settings::fromString(text);
    QPainterPath lines = generate(settings);
    if (lines.isEmpty()) {
        // An empty path cannot hold a shape's place; keep a point.
        lines.moveTo(settings.area.center());
        lines.closeSubpath();
    }
    KomaPathOutline::setOutline(shape, lines);
    applyLook(shape, settings);
    shape->update();
}

class ChangeCommand : public KUndo2Command
{
public:
    ChangeCommand(KisNodeSP layer, const QString &before, const QString &after, const KUndo2MagicString &text,
                  int mergeKey)
        : KUndo2Command(text)
        , m_mergeKey(mergeKey)
        , m_layer(layer)
        , m_before(before)
        , m_after(after)
    {
    }

    void redo() override
    {
        apply(m_layer, m_after);
    }

    void undo() override
    {
        apply(m_layer, m_before);
    }

    int id() const override
    {
        // Commands only merge with others of the same id; -1 never merges.
        return m_mergeKey ? 0x4B4F0000 + (m_mergeKey & 0xFFFF) : -1;
    }

    bool mergeWith(const KUndo2Command *other) override
    {
        const ChangeCommand *change = dynamic_cast<const ChangeCommand*>(other);
        if (!change || !m_mergeKey || change->m_mergeKey != m_mergeKey || change->m_layer != m_layer) {
            return false;
        }
        m_after = change->m_after;
        return true;
    }

private:
    int m_mergeKey;
    KisNodeSP m_layer;
    QString m_before;
    QString m_after;
};
}

bool isRadial(Kind kind)
{
    return kind == Kind::Focus || kind == Kind::Flash;
}

QString Settings::toString() const
{
    QJsonObject o;
    o["kind"] = kindName(kind);
    o["area"] = QJsonObject{{"x", area.x()}, {"y", area.y()}, {"w", area.width()}, {"h", area.height()}};
    if (isRadial(kind)) {
        o["centre"] = QJsonObject{{"x", centre.x()}, {"y", centre.y()}};
        o["radii"] = QJsonObject{{"x", radii.width()}, {"y", radii.height()}};
    } else {
        o["angle"] = angle;
        o["anchor"] = anchorName(anchor);
    }
    o["lineWidth"] = lineWidth;
    o["widthDisarray"] = widthDisarray;
    o["gap"] = gap;
    o["gapDisarray"] = gapDisarray;
    o["length"] = length;
    o["lengthDisarray"] = lengthDisarray;
    if (grouping) {
        o["groupSize"] = groupSize;
        o["groupGap"] = groupGap;
    }
    if (kind == Kind::Flash && outlined) {
        o["outlineWidth"] = outlineWidth;
    }
    o["color"] = color.name(QColor::HexArgb);
    o["seed"] = qint64(seed);
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

Settings Settings::fromString(const QString &text, bool *ok)
{
    Settings s;
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8());
    const bool valid = document.isObject();
    if (ok) {
        *ok = valid;
    }
    if (!valid) {
        return s;
    }
    const QJsonObject o = document.object();
    s.kind = kindFromName(o["kind"].toString());
    const QJsonObject area = o["area"].toObject();
    s.area = QRectF(area["x"].toDouble(), area["y"].toDouble(), area["w"].toDouble(), area["h"].toDouble());
    const QJsonObject centre = o["centre"].toObject();
    s.centre = QPointF(centre["x"].toDouble(), centre["y"].toDouble());
    const QJsonObject radii = o["radii"].toObject();
    s.radii = QSizeF(radii["x"].toDouble(), radii["y"].toDouble());
    s.angle = o["angle"].toDouble();
    s.anchor = anchorFromName(o["anchor"].toString());
    s.lineWidth = qMax(0.0, o["lineWidth"].toDouble(s.lineWidth));
    s.widthDisarray = qBound(0.0, o["widthDisarray"].toDouble(s.widthDisarray), 1.0);
    // A gap of nothing would never finish drawing.
    const qreal smallestGap = isRadial(s.kind) ? 0.05 : 0.01;
    s.gap = qMax(smallestGap, o["gap"].toDouble(s.gap));
    s.gapDisarray = qBound(0.0, o["gapDisarray"].toDouble(s.gapDisarray), 1.0);
    s.length = qBound(0.0, o["length"].toDouble(s.length), 1.0);
    s.lengthDisarray = qBound(0.0, o["lengthDisarray"].toDouble(s.lengthDisarray), 1.0);
    s.grouping = o.contains("groupSize");
    s.outlined = o.contains("outlineWidth");
    s.outlineWidth = qMax(0.0, o["outlineWidth"].toDouble(s.outlineWidth));
    s.groupSize = qMax(1, o["groupSize"].toInt(s.groupSize));
    s.groupGap = qMax(0, o["groupGap"].toInt(s.groupGap));
    const QColor color(o["color"].toString());
    if (color.isValid()) {
        s.color = color;
    }
    s.seed = quint32(o["seed"].toInteger(s.seed));
    return s;
}

Settings Settings::fromConfig(Kind kind, qreal resolution)
{
    const qreal pixel = resolution > 0 ? 1.0 / resolution : 1.0;
    const bool radial = isRadial(kind);
    const bool flash = kind == Kind::Flash;
    const KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    const QString prefix = configPrefix(kind);
    auto entry = [&](const char *key, auto fallback) {
        return group.readEntry(QString(prefix + QLatin1String(key)), fallback);
    };

    Settings s;
    s.kind = kind;
    s.lineWidth = qMax(0.1, entry("LineWidth", flash ? 16.0 : 10.0)) * pixel;
    s.widthDisarray = qBound(0.0, entry("WidthDisarray", 0.5), 1.0);
    s.gap = radial ? qBound(0.1, entry("Gap", flash ? 4.0 : 2.0), 90.0) : qMax(1.0, entry("Gap", 20.0)) * pixel;
    s.gapDisarray = qBound(0.0, entry("GapDisarray", 0.6), 1.0);
    s.length = qBound(0.05, entry("Length", kind == Kind::Speed ? 0.75 : (flash ? 0.6 : 1.0)), 1.0);
    s.lengthDisarray = qBound(0.0, entry("LengthDisarray", 0.5), 1.0);
    s.anchor = anchorFromName(entry("Anchor", QStringLiteral("middle")));
    s.angle = entry("Angle", 0.0);
    s.grouping = entry("Grouping", false);
    s.groupSize = qMax(1, entry("GroupSize", 10));
    s.groupGap = qMax(0, entry("GroupGap", 4));
    s.color = entry("Color", QColor(Qt::black));
    s.outlined = entry("Outlined", false);
    s.outlineWidth = qMax(0.1, entry("OutlineWidth", 4.0)) * pixel;
    return s;
}

void Settings::saveToConfig(qreal resolution) const
{
    const qreal pixel = resolution > 0 ? 1.0 / resolution : 1.0;
    KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    const QString prefix = configPrefix(kind);
    auto write = [&](const char *key, auto value) {
        group.writeEntry(QString(prefix + QLatin1String(key)), value);
    };
    write("LineWidth", lineWidth / pixel);
    write("WidthDisarray", widthDisarray);
    write("Gap", isRadial(kind) ? gap : gap / pixel);
    write("GapDisarray", gapDisarray);
    write("Length", length);
    write("LengthDisarray", lengthDisarray);
    write("Grouping", grouping);
    write("GroupSize", groupSize);
    write("GroupGap", groupGap);
    write("Color", color);
    if (kind == Kind::Speed) {
        write("Anchor", anchorName(anchor));
        write("Angle", angle);
    }
    if (kind == Kind::Flash) {
        write("Outlined", outlined);
        write("OutlineWidth", outlineWidth / pixel);
    }
}

bool Settings::operator==(const Settings &other) const
{
    return toString() == other.toString();
}

QPainterPath generate(const Settings &settings)
{
    if (settings.area.isEmpty() || settings.gap <= 0 || settings.lineWidth <= 0) {
        return QPainterPath();
    }
    QPainterPath path;
    switch (settings.kind) {
    case Kind::Focus:
        path = focusLines(settings);
        break;
    case Kind::Speed:
        path = speedLines(settings);
        break;
    case Kind::Flash:
        path = flashLines(settings);
        break;
    }
    path.setFillRule(Qt::WindingFill);
    return path;
}

QRectF defaultArea(KisImageSP image, KisNodeSP current)
{
    using namespace KomaComicNodeRoles;
    for (KisNodeSP node = current; node; node = node->parent()) {
        if (role(node.data()) == Role::Frame) {
            QRectF panels;
            for (const QPainterPath &panel : KomaFrameFolder::panelOutlines(node)) {
                panels |= panel.boundingRect();
            }
            if (!panels.isEmpty()) {
                return panels;
            }
            break;
        }
    }
    if (!image || image->xRes() <= 0 || image->yRes() <= 0) {
        return QRectF();
    }
    return QRectF(0, 0, image->width() / image->xRes(), image->height() / image->yRes());
}

bool isEffectLinesLayer(KisNodeSP node)
{
    return node && KomaComicNodeRoles::role(node.data()) == KomaComicNodeRoles::Role::EffectLines
        && dynamic_cast<KisShapeLayer*>(node.data());
}

Settings settings(KisNodeSP node, bool *ok)
{
    if (!isEffectLinesLayer(node)) {
        if (ok) {
            *ok = false;
        }
        return Settings();
    }
    return Settings::fromString(node->nodeProperties().stringProperty(KomaComicNodeRoles::effectLinesPropertyName()), ok);
}

KoPathShape *linesShape(KisNodeSP node)
{
    KisShapeLayer *layer = isEffectLinesLayer(node) ? dynamic_cast<KisShapeLayer*>(node.data()) : nullptr;
    if (!layer) {
        return nullptr;
    }
    for (KoShape *shape : layer->shapes()) {
        if (KoPathShape *path = dynamic_cast<KoPathShape*>(shape)) {
            return path;
        }
    }
    return nullptr;
}

KUndo2Command *addLayerCommand(KisImageSP image, KoShapeControllerBase *shapeController,
                               KisNodeSP current, const Settings &settings, KisNodeSP *createdLayer)
{
    using namespace KomaComicNodeRoles;
    if (!image || generate(settings).isEmpty()) {
        return nullptr;
    }

    KisNodeSP node = current;
    while (node && node->inherits("KisMask")) {
        node = node->parent();
    }
    if (KisNodeSP frame = owningFrame(node)) {
        node = frame;
    }
    KisNodeSP parent;
    KisNodeSP above;
    if (!node || node == image->root()) {
        parent = image->root();
        above = image->root()->lastChild();
    } else if (role(node.data()) == Role::Frame) {
        // Inside the folder, so the panel clips it, but under the border.
        parent = node;
        KisNodeSP border = frameBorderLayer(node);
        above = border ? border->prevSibling() : node->lastChild();
    } else {
        parent = node->parent() ? node->parent() : image->root();
        above = node;
    }

    const QString baseName = effectName(settings.kind);
    KisShapeLayerSP layer = new KisShapeLayer(shapeController, image, KomaComicNodeRoles::nextLayerName(image->root(), baseName), OPACITY_OPAQUE_U8);
    setRole(layer.data(), Role::EffectLines);
    layer->setNodeProperty(effectLinesPropertyName(), settings.toString());

    KisCommandUtils::CompositeCommand *command = new KisCommandUtils::CompositeCommand();
    switch (settings.kind) {
    case Kind::Focus:
        command->setText(kundo2_i18n("Add Focus Lines"));
        break;
    case Kind::Speed:
        command->setText(kundo2_i18n("Add Speed Lines"));
        break;
    case Kind::Flash:
        command->setText(kundo2_i18n("Add Flash"));
        break;
    }
    command->addCommand(new KisImageLayerAddCommand(image, layer, parent, above));
    command->addCommand(new KoAddShapeCommand(createShape(settings), layer.data()));
    if (createdLayer) {
        *createdLayer = layer;
    }
    return command;
}

KUndo2Command *changeCommand(KisNodeSP layer, const Settings &settings, const KUndo2MagicString &text,
                             int mergeKey)
{
    bool ok = false;
    const Settings before = KomaEffectLines::settings(layer, &ok);
    if (!ok || before == settings || !linesShape(layer)) {
        return nullptr;
    }
    return new ChangeCommand(layer, before.toString(), settings.toString(), text, mergeKey);
}

Settings transformed(const Settings &settings, const QTransform &t)
{
    Settings s = settings;
    s.area = t.mapRect(settings.area);
    s.centre = t.map(settings.centre);

    // How much the axes are stretched, and whether they swap (a quarter turn).
    const qreal scaleX = std::hypot(t.m11(), t.m12());
    const qreal scaleY = std::hypot(t.m21(), t.m22());
    s.radii = QSizeF(settings.radii.width() * scaleX, settings.radii.height() * scaleY);
    if (qAbs(t.m12()) > qAbs(t.m11())) {
        s.radii.transpose();
    }

    const qreal a = qDegreesToRadians(settings.angle);
    const QPointF direction = t.map(QPointF(qCos(a), qSin(a))) - t.map(QPointF());
    s.angle = qRadiansToDegrees(qAtan2(direction.y(), direction.x()));

    const qreal scale = std::sqrt(qAbs(t.determinant()));
    s.lineWidth = settings.lineWidth * scale;
    s.outlineWidth = settings.outlineWidth * scale;
    if (s.kind == Kind::Speed) {
        s.gap = settings.gap * scale;
    }
    return s;
}

PlacementFollower::PlacementFollower(KisNodeSP layer)
{
    if (KoPathShape *shape = linesShape(layer)) {
        m_layer = layer;
        m_before = shape->absoluteTransformation();
    }
}

PlacementFollower::~PlacementFollower()
{
    KoPathShape *shape = linesShape(m_layer);
    if (!shape) {
        return;
    }
    const QTransform change = m_before.inverted() * shape->absoluteTransformation();
    if (change.isIdentity()) {
        return;
    }
    bool ok = false;
    const Settings before = settings(m_layer, &ok);
    if (ok) {
        // The lines have already moved; only their settings follow.
        m_layer->setNodeProperty(KomaComicNodeRoles::effectLinesPropertyName(),
                                 transformed(before, change).toString());
    }
}

}
