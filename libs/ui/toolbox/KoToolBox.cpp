/*
 * SPDX-FileCopyrightText: 2005-2009 Thomas Zander <zander@kde.org>
 * SPDX-FileCopyrightText: 2009 Peter Simonsson <peter.simonsson@gmail.com>
 * SPDX-FileCopyrightText: 2010 Cyrille Berger <cberger@cberger.net>
 * SPDX-FileCopyrightText: 2022 Alvin Wong <alvin@alvinhc.com>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "KoToolBox_p.h"
#include "KoToolBoxLayout_p.h"
#include "KoToolBoxButton_p.h"
#include "kis_assert.h"

#include <QButtonGroup>
#include <QToolButton>
#include <QStyleOption>
#include <QActionGroup>
#include <QPainter>
#include <QHash>
#include <QApplication>
#include <QStyle>
#include <QTimer>
#include <QMenu>
#include <QAction>
#include <QScreen>

#include <klocalizedstring.h>
#include <WidgetsDebug.h>
#include <kconfiggroup.h>
#include <ksharedconfig.h>
#include <KisPortingUtils.h>

#include <kactioncollection.h>
#include <kis_icon_utils.h>
#include <KisViewManager.h>
#include <KoCanvasController.h>
#include <KoShapeLayer.h>
#include <KomaPaintToolGroups.h>
#include <KomaSubToolGroupPins.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisTagFilterResourceProxyModel.h>
#include <KisTagModel.h>
#include <kis_paintop_box.h>
#include <QImage>
#include <QPixmap>
#include <QPointer>
#include <QSet>

#define BUTTON_MARGIN 10

static int buttonSize(int screen)
{
    KIS_SAFE_ASSERT_RECOVER_RETURN_VALUE(screen < QGuiApplication::screens().size() && screen >= 0, 16);

    QRect rc = QGuiApplication::screens().at(screen)->availableGeometry();
    if (rc.width() <= 1024) {
        return 12;
    }
    else if (rc.width() <= 1377) {
        return 14;
    }
    else  if (rc.width() <= 1920 ) {
        return 16;
    }
    else {
        return 22;
    }

}

class KoToolBox::Private
{
public:
    void addSection(Section *section, const QString &name);

    QList<QToolButton*> buttons;
    KoToolBoxButton *selectedButton {nullptr};
    QHash<QString, KoToolBoxButton*> buttonsByToolId;
    QMap<QString, Section*> sections;
    KoToolBoxLayout *layout {0};
    QButtonGroup *buttonGroup {0};
    QHash<QToolButton*, QString> visibilityCodes;
    bool floating {false};
    int iconSize {0};
    QMap<QAction*,int> contextIconSizes;
    QAction *defaultIconSizeAction {0};
    KoToolManager *toolManager {0};

    /// Tool groups: one button per group (keyed by group id). The button
    /// activates the group's last used tool; the other tools of the group
    /// are reached from the Sub Tool panel.
    QHash<QString, QString> groupRepresentatives;
    QHash<QString, KoToolBoxButton*> groupButtons;
    QHash<QString, QString> lastToolInGroup;

    /// Brush sub tool groups (preset tags) pinned to the strip, in order,
    /// placed straight after the Brush button.
    QPointer<KisViewManager> viewManager;
    QList<KoToolBoxButton*> pinnedButtons;
    QHash<KoToolBoxButton*, QString> pinnedTagUrls;
    KisTagModel *tagModel {nullptr};
    KisTagFilterResourceProxyModel *presetModel {nullptr};
};

void KoToolBox::Private::addSection(Section *section, const QString &name)
{
    section->setName(name);
    layout->addSection(section);
    sections.insert(name, section);
}

KoToolBox::KoToolBox()
    : d(new Private)
{
    d->layout = new KoToolBoxLayout(this);
    // add defaults
    d->addSection(new Section(this), "main");
    d->addSection(new Section(this), "dynamic");

    d->buttonGroup = new QButtonGroup(this);

    // Get screen the widget exists in, but fall back to primary screen if invalid.
    const int widgetsScreen = KisPortingUtils::getScreenNumberForWidget(QApplication::activeWindow());
    const int primaryScreen = 0; //In QT, primary screen should always be the first index of QGuiApplication::screens()
    const int screen = (widgetsScreen >= 0 && widgetsScreen < QGuiApplication::screens().size()) ? widgetsScreen : primaryScreen;
    const int toolbuttonSize = buttonSize(screen);
    KConfigGroup cfg =  KSharedConfig::openConfig()->group("KoToolBox");
    d->iconSize = cfg.readEntry("iconSize", toolbuttonSize);

    setCompact(cfg.readEntry<bool>("compact", false));
}

KoToolBox::~KoToolBox()
{
    delete d;
}

void KoToolBox::applyIconSize()
{
    Q_FOREACH (QToolButton *button, d->buttons) {
        button->setIconSize(QSize(d->iconSize, d->iconSize));
    }

    Q_FOREACH (Section *section, d->sections.values())  {
        section->setButtonSize(QSize(d->iconSize + BUTTON_MARGIN,  d->iconSize + BUTTON_MARGIN));
    }
}


void KoToolBox::setViewManager(KisViewManager *viewManager)
{
    d->toolManager = viewManager->toolManager();
    d->viewManager = viewManager;

    // Each group is represented by its first installed tool.
    QSet<QString> installed;
    Q_FOREACH (KoToolAction *toolAction, d->toolManager->toolActionList()) {
        installed.insert(toolAction->id());
    }
    QVector<KomaPaintToolGroups::ToolGroup> groups = KomaPaintToolGroups::toolGroups();
    groups.prepend(KomaPaintToolGroups::brushGroup());
    for (const KomaPaintToolGroups::ToolGroup &group : groups) {
        for (const QString &toolId : group.toolIds) {
            if (installed.contains(toolId)) {
                d->groupRepresentatives.insert(group.id, toolId);
                break;
            }
        }
    }

    Q_FOREACH (KoToolAction *toolAction, d->toolManager->toolActionList()) {
        addButton(toolAction);
    }

    applyIconSize();

    connect(d->toolManager, SIGNAL(changedTool(KoCanvasController*)),
            this, SLOT(setActiveTool(KoCanvasController*)));
    connect(d->toolManager, SIGNAL(currentLayerChanged(const KoCanvasController*,const KoShapeLayer*)),
            this, SLOT(setCurrentLayer(const KoCanvasController*,const KoShapeLayer*)));
    connect(d->toolManager, SIGNAL(toolCodesSelected(QList<QString>)), this, SLOT(setButtonsVisible(QList<QString>)));
    connect(d->toolManager,
            SIGNAL(addedTool(KoToolAction*,KoCanvasController*)),
            this, SLOT(toolAdded(KoToolAction*,KoCanvasController*)));

    setButtonsVisible(QList<QString>());

    d->tagModel = new KisTagModel(ResourceType::PaintOpPresets, this);
    d->presetModel = new KisTagFilterResourceProxyModel(ResourceType::PaintOpPresets, this);
    connect(d->tagModel, &QAbstractItemModel::modelReset, this, &KoToolBox::rebuildPinnedGroupButtons);
    connect(d->tagModel, &QAbstractItemModel::rowsInserted, this, &KoToolBox::rebuildPinnedGroupButtons);
    connect(d->tagModel, &QAbstractItemModel::rowsRemoved, this, &KoToolBox::rebuildPinnedGroupButtons);
    connect(d->tagModel, &QAbstractItemModel::dataChanged, this, &KoToolBox::rebuildPinnedGroupButtons);

    KomaSubToolGroupPins *pins = KomaSubToolGroupPins::instance();
    connect(pins, &KomaSubToolGroupPins::pinnedGroupsChanged, this, &KoToolBox::rebuildPinnedGroupButtons);
    connect(pins, &KomaSubToolGroupPins::currentGroupChanged, this, &KoToolBox::updateCheckedButton);
    connect(pins, &KomaSubToolGroupPins::lastPresetChanged, this, &KoToolBox::updatePinnedGroupIcon);
    rebuildPinnedGroupButtons();

    KisKActionCollection *actionCollection = viewManager->actionCollection();
    Q_FOREACH(KoToolAction *toolAction, d->toolManager->toolActionList()) {
        QAction *toolQAction = actionCollection->action(toolAction->id());
        auto button = d->buttonsByToolId.find(toolAction->id());
        if (button == d->buttonsByToolId.end() && KomaPaintToolGroups::toolboxGroupForTool(toolAction->id())) {
            // Grouped tools without a button of their own.
            continue;
        }
        if (button == d->buttonsByToolId.end()) {
            qWarning() << "Toolbox is missing button for tool" << toolAction->id();
            continue;
        }
        (*button)->attachAction(toolQAction);
    }
}

void KoToolBox::addButton(KoToolAction *toolAction)
{
    const KomaPaintToolGroups::ToolGroup *group = KomaPaintToolGroups::toolboxGroupForTool(toolAction->id());
    if (group) {
        if (d->groupButtons.contains(group->id)) {
            return;
        }
        const QString representative = d->groupRepresentatives.value(group->id);
        if (!representative.isEmpty() && representative != toolAction->id()) {
            return;
        }
    }

    KoToolBoxButton *button = new KoToolBoxButton(toolAction, this);

    if (group) {
        const QString groupId = group->id;
        const QString representative = toolAction->id();
        d->groupRepresentatives.insert(groupId, representative);
        d->groupButtons.insert(groupId, button);

        // The group button returns to the group's last used tool.
        disconnect(button, SIGNAL(clicked(bool)), nullptr, nullptr);
        connect(button, &QToolButton::clicked, this, [this, groupId, representative]() {
            if (d->toolManager) {
                d->toolManager->switchToolRequested(d->lastToolInGroup.value(groupId, representative));
            }
        });
    }

    d->buttons << button;

    QString sectionToBeAddedTo;
    const QString section = toolAction->section();
    if (section.contains(qApp->applicationName())) {
        sectionToBeAddedTo = "main";
    } else if (section.contains("main")) {
        sectionToBeAddedTo = "main";
    }  else if (section.contains("dynamic")) {
        sectionToBeAddedTo = "dynamic";
    } else {
        sectionToBeAddedTo = section;
    }

    Section *sectionWidget = d->sections.value(sectionToBeAddedTo);
    if (sectionWidget == 0) {
        sectionWidget = new Section(this);
        d->addSection(sectionWidget, sectionToBeAddedTo);
    }
    sectionWidget->addButton(button, toolAction->priority());

    d->buttonGroup->addButton(button);
    d->buttonsByToolId.insert(toolAction->id(), button);

    d->visibilityCodes.insert(button, toolAction->visibilityCode());
}

void KoToolBox::setActiveTool(KoCanvasController *canvas)
{
    // verify the canvas comes from the same window
    KIS_SAFE_ASSERT_RECOVER_NOOP(canvas->toolManager() == d->toolManager);

    const QString id = d->toolManager->activeToolId();
    if (const KomaPaintToolGroups::ToolGroup *group = KomaPaintToolGroups::toolboxGroupForTool(id)) {
        d->lastToolInGroup.insert(group->id, id);
    }
    updateCheckedButton();
}

void KoToolBox::updateCheckedButton()
{
    if (!d->toolManager) {
        return;
    }

    const QString id = d->toolManager->activeToolId();
    KoToolBoxButton *button = d->buttonsByToolId.value(id);
    if (const KomaPaintToolGroups::ToolGroup *group = KomaPaintToolGroups::toolboxGroupForTool(id)) {
        if (!button) {
            button = d->groupButtons.value(group->id);
        }
    }
    // A brush tool showing a pinned sub tool group lights that group's button.
    if (KomaPaintToolGroups::isBrushTool(id)) {
        const QString current = KomaSubToolGroupPins::instance()->currentGroup();
        for (KoToolBoxButton *pinned : std::as_const(d->pinnedButtons)) {
            if (d->pinnedTagUrls.value(pinned) == current) {
                button = pinned;
                break;
            }
        }
    }

    if (button) {
        button->setChecked(true);
        button->setHighlightColor();
        if (d->selectedButton && d->selectedButton != button) {
            d->selectedButton->setHighlightColor();
        }
        d->selectedButton = button;
    }
    else {
        warnWidgets << "KoToolBox::updateCheckedButton(" << id << "): no such button found";
    }
}

QModelIndex KoToolBox::presetIndexForGroup(const KisTagSP &tag, const QString &presetName) const
{
    d->presetModel->setTagFilter(tag);
    if (d->presetModel->rowCount() == 0) {
        return QModelIndex();
    }
    if (!presetName.isEmpty()) {
        for (int row = 0; row < d->presetModel->rowCount(); ++row) {
            const QModelIndex index = d->presetModel->index(row, 0);
            if (index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString() == presetName) {
                return index;
            }
        }
    }
    return d->presetModel->index(0, 0);
}

QIcon KoToolBox::pinnedGroupIcon(const KisTagSP &tag) const
{
    // Preset tags carry no icon of their own: show the group's last used
    // brush, or its first one.
    const QModelIndex index = presetIndexForGroup(tag, KomaSubToolGroupPins::instance()->lastPreset(tag->url()));
    const QImage thumbnail = index.data(Qt::UserRole + KisAbstractResourceModel::Thumbnail).value<QImage>();
    if (thumbnail.isNull()) {
        return KisIconUtils::loadIcon(QStringLiteral("krita_tool_freehand"));
    }
    return QIcon(QPixmap::fromImage(thumbnail));
}

void KoToolBox::rebuildPinnedGroupButtons()
{
    if (!d->tagModel) {
        return;
    }

    for (KoToolBoxButton *button : std::as_const(d->pinnedButtons)) {
        if (Section *section = dynamic_cast<Section*>(button->parentWidget())) {
            section->removeButton(button);
        }
        d->buttons.removeAll(button);
        d->buttonGroup->removeButton(button);
        d->visibilityCodes.remove(button);
        if (d->selectedButton == button) {
            d->selectedButton = nullptr;
        }
        button->hide();
        // The button may be the sender of the change (its own context menu).
        button->deleteLater();
    }
    d->pinnedButtons.clear();
    d->pinnedTagUrls.clear();

    KoToolBoxButton *anchor = d->groupButtons.value(KomaPaintToolGroups::brushGroup().id);
    Section *section = anchor ? dynamic_cast<Section*>(anchor->parentWidget()) : nullptr;
    if (!section) {
        return;
    }

    for (const QString &url : KomaSubToolGroupPins::instance()->pinnedGroups()) {
        const KisTagSP tag = d->tagModel->tagForUrl(url);
        if (!tag || !tag->active()) {
            continue;
        }

        KoToolBoxButton *button = new KoToolBoxButton(section);
        button->setObjectName(QStringLiteral("KomaPinnedSubToolGroup/") + url);
        button->setIcon(pinnedGroupIcon(tag));
        button->setIconSize(QSize(d->iconSize, d->iconSize));
        button->setToolTip(i18nc("@info:tooltip pinned sub tool group", "%1 (Sub Tool group)", tag->name()));
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QToolButton::clicked, this, [this, url]() {
            activatePinnedGroup(url);
        });
        connect(button, &QWidget::customContextMenuRequested, this, [this, button, url](const QPoint &pos) {
            showPinnedGroupMenu(url, button->mapToGlobal(pos));
        });

        section->insertButtonAfter(d->pinnedButtons.isEmpty() ? anchor : d->pinnedButtons.last(), button);
        d->buttons << button;
        d->buttonGroup->addButton(button);
        d->visibilityCodes.insert(button, d->visibilityCodes.value(anchor));
        d->pinnedButtons << button;
        d->pinnedTagUrls.insert(button, url);
        button->setVisible(!anchor->isHidden());
        button->setEnabled(!anchor->testAttribute(Qt::WA_ForceDisabled));
    }

    layout()->invalidate();
    updateGeometry();
    update();
    updateCheckedButton();
}

void KoToolBox::updatePinnedGroupIcon(const QString &tagUrl)
{
    for (KoToolBoxButton *button : std::as_const(d->pinnedButtons)) {
        if (d->pinnedTagUrls.value(button) != tagUrl) {
            continue;
        }
        if (const KisTagSP tag = d->tagModel->tagForUrl(tagUrl)) {
            button->setIcon(pinnedGroupIcon(tag));
        }
    }
}

void KoToolBox::activatePinnedGroup(const QString &tagUrl)
{
    if (!d->toolManager || !d->viewManager || !d->tagModel) {
        return;
    }
    const KisTagSP tag = d->tagModel->tagForUrl(tagUrl);
    if (!tag) {
        return;
    }

    KomaSubToolGroupPins *pins = KomaSubToolGroupPins::instance();
    // Read first: showing the tab may record the current brush for the group.
    const QString lastPreset = pins->lastPreset(tagUrl);
    pins->setCurrentGroup(tagUrl);

    // Like the other tool group buttons: return to the last used brush tool.
    const QString brushGroupId = KomaPaintToolGroups::brushGroup().id;
    if (!KomaPaintToolGroups::isBrushTool(d->toolManager->activeToolId())) {
        const QString tool = d->lastToolInGroup.value(brushGroupId, d->groupRepresentatives.value(brushGroupId));
        if (!tool.isEmpty()) {
            d->toolManager->switchToolRequested(tool);
        }
    }

    const QModelIndex index = presetIndexForGroup(tag, lastPreset);
    const KoResourceSP preset = index.isValid() ? d->presetModel->resourceForIndex(index) : KoResourceSP();
    if (preset && d->viewManager->paintOpBox()) {
        d->viewManager->paintOpBox()->resourceSelected(preset);
    }
    updateCheckedButton();
}

void KoToolBox::showPinnedGroupMenu(const QString &tagUrl, const QPoint &globalPos)
{
    KomaSubToolGroupPins *pins = KomaSubToolGroupPins::instance();
    const QStringList pinned = pins->pinnedGroups();
    const int index = pinned.indexOf(tagUrl);

    QMenu menu(this);
    QAction *moveUp = menu.addAction(KisIconUtils::loadIcon(QStringLiteral("arrow-up")), i18nc("@action:inmenu", "Move Up"));
    moveUp->setEnabled(index > 0);
    QAction *moveDown = menu.addAction(KisIconUtils::loadIcon(QStringLiteral("arrow-down")), i18nc("@action:inmenu", "Move Down"));
    moveDown->setEnabled(index >= 0 && index < pinned.size() - 1);
    menu.addSeparator();
    QAction *remove = menu.addAction(KisIconUtils::loadIcon(QStringLiteral("edit-delete")), i18nc("@action:inmenu", "Remove from Tool Strip"));

    QAction *chosen = menu.exec(globalPos);
    if (chosen == moveUp) {
        pins->movePinned(tagUrl, -1);
    } else if (chosen == moveDown) {
        pins->movePinned(tagUrl, 1);
    } else if (chosen == remove) {
        pins->setPinned(tagUrl, false);
    }
}

void KoToolBox::setButtonsVisible(const QList<QString> &codes)
{
    Q_FOREACH (QToolButton *button, d->visibilityCodes.keys()) {
        QString code = d->visibilityCodes.value(button);

        if (code.startsWith(QLatin1String("flake/"))) {
            continue;
        }

        if (code.endsWith( QLatin1String( "/always"))) {
            button->setVisible(true);
            button->setEnabled(true);
        }
        else if (code.isEmpty()) {
            button->setVisible(true);
            button->setEnabled( codes.count() != 0 );
        }
        else {
            button->setVisible( codes.contains(code) );
        }
    }
    layout()->invalidate();
    update();
}

void KoToolBox::setCurrentLayer(const KoCanvasController *canvas, const KoShapeLayer *layer)
{
    Q_UNUSED(canvas);
    const bool enabled = layer == 0 || (layer->isShapeEditable() && layer->isVisible());
    foreach (QToolButton *button, d->visibilityCodes.keys()) {
        if (d->visibilityCodes[button].endsWith( QLatin1String( "/always") ) ) {
            continue;
        }
        button->setEnabled(enabled);
    }
}

void KoToolBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);

    const QList<Section*> sections = d->sections.values();
    int halfSpacing = layout()->spacing();
    if (halfSpacing > 0) {
        halfSpacing /= 2;
    }
    for(auto iterator = sections.begin(); iterator != sections.end(); ++iterator) {
        Section *section = *iterator;
        if (section->separators() == Section::SeparatorNone) {
            continue;
        }

        QStyleOption styleoption;
        styleoption.palette = palette();

        if (section->separators() & Section::SeparatorTop) {
            int y = section->y() - halfSpacing;
            styleoption.state = QStyle::State_None;
            styleoption.rect = QRect(section->x(), y-1, section->width(), 2);

            style()->drawPrimitive(QStyle::PE_IndicatorToolBarSeparator, &styleoption, &painter);
        }

        if (section->separators() & Section::SeparatorLeft && section->isLeftToRight()) {
            int x = section->x() - halfSpacing;
            styleoption.state = QStyle::State_Horizontal;
            styleoption.rect = QRect(x-1, section->y(), 2, section->height());

            style()->drawPrimitive(QStyle::PE_IndicatorToolBarSeparator, &styleoption, &painter);
        } else if (section->separators() & Section::SeparatorLeft && section->isRightToLeft()) {
            int x = section->x() + section->width() + halfSpacing;
            styleoption.state = QStyle::State_Horizontal;
            styleoption.rect = QRect(x-1, section->y(), 2, section->height());

            style()->drawPrimitive(QStyle::PE_IndicatorToolBarSeparator, &styleoption, &painter);
        }
    }

    painter.end();
}

void KoToolBox::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        Q_FOREACH (QToolButton *button, d->buttons) {
            KoToolBoxButton* toolBoxButton = qobject_cast<KoToolBoxButton*>(button);
            if (toolBoxButton) {
                toolBoxButton->setHighlightColor();
            }
        }
    }
}

void KoToolBox::setOrientation(Qt::Orientation orientation)
{
    d->layout->setOrientation(orientation);
    QTimer::singleShot(0, this, SLOT(update()));
    Q_FOREACH (Section* section, d->sections) {
        section->setOrientation(orientation);
    }
}

void KoToolBox::setCompact(bool state)
{
    d->layout->setCompact(state);
}

bool KoToolBox::isCompact()
{
    return d->layout->isCompact();
}

void KoToolBox::setFloating(bool v)
{
    d->floating = v;
}

void KoToolBox::toolAdded(KoToolAction *toolAction, KoCanvasController *canvas)
{
    Q_UNUSED(canvas);
    addButton(toolAction);
    setButtonsVisible(QList<QString>());

}

void KoToolBox::slotContextIconSize()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (action) {
        int iconSize = -1;
        if (action == d->defaultIconSizeAction) {
            iconSize = buttonSize(KisPortingUtils::getScreenNumberForWidget(QApplication::activeWindow()));
            QAction *action = d->contextIconSizes.key(iconSize);
            if (action) {
                action->setChecked(true);
            }
        } else if (d->contextIconSizes.contains(action)) {
            iconSize = d->contextIconSizes.value(action);
        }
        KIS_SAFE_ASSERT_RECOVER(iconSize >= 0) { iconSize = 16; }

        KConfigGroup cfg =  KSharedConfig::openConfig()->group("KoToolBox");
        cfg.writeEntry("iconSize", iconSize);
        d->iconSize = iconSize;

        applyIconSize();
    }
}

void KoToolBox::setupIconSizeMenu(QMenu *menu)
{
    if (d->contextIconSizes.isEmpty()) {
        d->defaultIconSizeAction = menu->addAction(i18nc("@item:inmenu Icon size", "Default"),
                                                   this, SLOT(slotContextIconSize()));

        QActionGroup *sizeGroup = new QActionGroup(menu);
        QList<int> sizes;
        sizes << 12 << 14 << 16 << 22 << 32 << 48 << 64; //<< 96 << 128 << 192 << 256;
        Q_FOREACH (int i, sizes) {
            QAction *action = menu->addAction(i18n("%1x%2", i, i), this, SLOT(slotContextIconSize()));
            d->contextIconSizes.insert(action, i);
            action->setActionGroup(sizeGroup);
            action->setCheckable(true);
            if (d->iconSize == i) {
                action->setChecked(true);
            }
        }
    }
}

KoToolBoxLayout *KoToolBox::toolBoxLayout() const
{
    return d->layout;
}

#include "moc_KoToolBoxScrollArea_p.cpp"
