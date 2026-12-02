/*
 *  SPDX-FileCopyrightText: 2024 Wolthera van Hövell tot Westerflier <griffinvalley@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KoFontStorage.h"
#include "KoFontFamily.h"
#include "KoFontRegistry.h"
#include "KisStaticInitializer.h"
#include <KoMD5Generator.h>

#include <QHash>
#include <QSet>
#include <QThread>
#include <QtConcurrent/QtConcurrentMap>
#include <optional>

KIS_DECLARE_STATIC_INITIALIZER {
    KisStoragePluginRegistry::instance()->addStoragePluginFactory(KisResourceStorage::StorageType::FontStorage, new KisStoragePluginFactory<KoFontStorage>());
}

class FontTagIterator : public KisResourceStorage::TagIterator
{
public:

    FontTagIterator(QVector<KisTagSP> /*tags*/, const QString &resourceType)
        : m_resourceType(resourceType)
    {
    }

    bool hasNext() const override
    {
        return false;
    }

    void next() override
    {
    }

    KisTagSP tag() const override
    {
        return nullptr;
    }

private:
    QString m_resourceType;
};

class FontIterator : public KisResourceStorage::ResourceIterator
{
public:
    FontIterator(const QString resourceType): m_isLoaded(false), m_resourceType(resourceType) {

    }

    QString type() const override {
        return ResourceType::FontFamilies;
    }

    QDateTime lastModified() const override {
        return m_currentResource->lastModified();
    }

    bool hasNext() const override {
        if (m_resourceType != ResourceType::FontFamilies) return false;
        if (!m_isLoaded) {
            const_cast<FontIterator*>(this)->m_representations = KoFontRegistry::instance()->collectRepresentations();
            const_cast<FontIterator*>(this)->m_isLoaded = true;
        }

        return m_next < m_representations.size();
    }

    void next() override {
        m_current = m_next++;
        if (!m_families.contains(m_current)) {
            m_families.insert(m_current, KoFontFamilySP(new KoFontFamily(m_representations.at(m_current))));
        }
        m_currentResource = m_families.value(m_current);
    }

    QString url() const override {
        if (m_currentResource.isNull()) {
            return QString();
        }
        return m_currentResource->filename();
    }

    KoResourceSP resourceImpl() const override {
        if (!m_withPreview.contains(m_current)) {
            const_cast<FontIterator*>(this)->makePreviewsFrom(m_current);
        }
        return m_currentResource;
    }

private:
    /**
     * Makes the previews of the font at @p index and the next few, on all
     * cores. Laying out and rendering the sample text takes most of the
     * time of listing fonts on a first start, which asks for them all in
     * turn; a later start asks for few, so only a small batch is made.
     */
    void makePreviewsFrom(int index)
    {
        const int batch = qMax(1, QThread::idealThreadCount()) * 2;
        QVector<KoFontFamilySP> families;
        for (int i = index; i < m_representations.size() && families.size() < batch; ++i) {
            if (m_withPreview.contains(i)) {
                continue;
            }
            if (!m_families.contains(i)) {
                m_families.insert(i, KoFontFamilySP(new KoFontFamily(m_representations.at(i))));
            }
            families.append(m_families.value(i));
            m_withPreview.insert(i);
        }
        QtConcurrent::blockingMap(families, [](KoFontFamilySP &family) {
            family->updateThumbnail();
        });
        // Only families still to come are kept; earlier ones are done with.
        for (auto it = m_families.begin(); it != m_families.end();) {
            it = it.key() < index ? m_families.erase(it) : std::next(it);
        }
    }

    bool m_isLoaded;
    QString m_resourceType;
    KoFontFamilySP m_currentResource;
    QList<KoFontFamilyWWSRepresentation> m_representations;
    int m_next {0};
    int m_current {-1};
    QHash<int, KoFontFamilySP> m_families;
    QSet<int> m_withPreview;
};

KoFontStorage::KoFontStorage(const QString &location)
    : KisStoragePlugin(location)
{
}

KoFontStorage::~KoFontStorage()
{
}

KisResourceStorage::ResourceItem KoFontStorage::resourceItem(const QString &url)
{
    KisResourceStorage::ResourceItem item;
    item.resourceType = ResourceType::FontFamilies;
    item.url = url;
    item.folder = location();
    item.lastModified =  QDateTime::fromMSecsSinceEpoch(0);
    return item;
}

KoResourceSP KoFontStorage::resource(const QString &url)
{
    KoFontFamilySP fam;
    QString familyName = url;
    QString prefix (ResourceType::FontFamilies+"/");
    if (familyName.startsWith(prefix)) {
        familyName.remove(0, prefix.size());
    }

    std::optional<KoFontFamilyWWSRepresentation> rep = KoFontRegistry::instance()->representationByFamilyName(familyName);
    if (rep) {
        fam.reset(new KoFontFamily(rep.value()));
        fam->updateThumbnail();
    }

    return fam;
}

QString KoFontStorage::resourceMd5(const QString &url)
{
    QString familyName = url;
    const QString prefix(ResourceType::FontFamilies + "/");
    if (familyName.startsWith(prefix)) {
        familyName.remove(0, prefix.size());
    }
    // The same checksum KoFontFamily gives itself, without building it
    // and its previews, which takes a good part of a first start.
    std::optional<KoFontFamilyWWSRepresentation> rep = KoFontRegistry::instance()->representationByFamilyName(familyName);
    return rep ? KoMD5Generator::generateHash(rep->fontFamilyName.toUtf8()) : QString();
}

bool KoFontStorage::supportsVersioning() const
{
    // Even though it doesn't make sense, this needs to support versioning, otherwise the thumbnail is never updated...
    return true;
}

QSharedPointer<KisResourceStorage::ResourceIterator> KoFontStorage::resources(const QString &resourceType)
{
    return QSharedPointer<KisResourceStorage::ResourceIterator>(new FontIterator(resourceType));
}

QSharedPointer<KisResourceStorage::TagIterator> KoFontStorage::tags(const QString &resourceType)
{
    return QSharedPointer<KisResourceStorage::TagIterator>(new FontTagIterator(QVector<KisTagSP>(), resourceType));
}

bool KoFontStorage::isValid() const
{
    return true;
}

bool KoFontStorage::loadVersionedResource(KoResourceSP resource)
{
    //Q_UNUSED(resource);
    resource->updateThumbnail();
    return true;
}
