/*
 *  SPDX-FileCopyrightText: 2024 Wolthera van Hövell tot Westerflier <griffinvalley@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "TextPropertiesDock.h"

#include <QQuickWidget>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QStringListModel>
#include <QQuickStyle>
#include <QColorDialog>

#include <KisQQuickWidget.h>

#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>

#include <KLocalizedContext>

#include "TextPropertiesCanvasObserver.h"

struct TextPropertiesDock::Private
{
    Private(QObject *parent = nullptr)
        : canvasObserver(new TextPropertiesCanvasObserver(parent)) {

    }
    TextPropertiesCanvasObserver *canvasObserver{nullptr};
};

TextPropertiesDock::TextPropertiesDock()
    : QDockWidget(i18n("Text Properties"))
    , d(new Private)
{
    // Building the QML panel takes a good part of a second, and the panel
    // is hidden in most workspaces, so it is built the first time it shows.
    QWidget *placeholder = new QWidget(this);
    placeholder->setMinimumHeight(100);
    setWidget(placeholder);
    setEnabled(true);
    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) {
            loadPanel();
        }
    });
}

void TextPropertiesDock::loadPanel()
{
    if (m_quickWidget) {
        return;
    }
    m_quickWidget = new KisQQuickWidget(this);
    m_quickWidget->setMinimumHeight(100);
    m_quickWidget->setSource(QUrl("qrc:/TextProperties.qml"));

    if (!m_quickWidget->errors().empty()) {
        qWarning() << "Errors in " << windowTitle() << ":" << m_quickWidget->errors();
    } else {
        m_quickWidget->rootObject()->setProperty("canvasObserver", QVariant::fromValue(d->canvasObserver));
    }

    m_quickWidget->setPalette(this->palette());
    QWidget *placeholder = widget();
    setWidget(m_quickWidget);
    delete placeholder;
}

void TextPropertiesDock::showEvent(QShowEvent *event)
{
    loadPanel();
    QDockWidget::showEvent(event);
}

TextPropertiesDock::~TextPropertiesDock()
{
    delete m_quickWidget;
}

QString TextPropertiesDock::observerName()
{
    return d->canvasObserver->observerName();
}

void TextPropertiesDock::setViewManager(KisViewManager *kisview)
{
    d->canvasObserver->setViewManager(kisview);
}

void TextPropertiesDock::setCanvas(KoCanvasBase *canvas)
{
    d->canvasObserver->setCanvas(canvas);
}

void TextPropertiesDock::unsetCanvas()
{
    d->canvasObserver->unsetCanvas();
}

QColor TextPropertiesDock::modalColorDialog(QColor oldColor)
{
    QColor c = QColorDialog::getColor(oldColor);
    return c.isValid()? c: oldColor;
}
