/*
 * SPDX-FileCopyrightText: 2012 Peter Penz <peter.penz19@gmail.com>
 * SPDX-FileCopyrightText: 2013 Vishesh Handa <me@vhanda.in>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kfilemetadatarolesprovider.h"

#include <KFileMetaData/Extractor>
#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/PropertyInfo>
#include <KFileMetaData/SimpleExtractionResult>
#include <KFileMetaData/UserMetaData>

#include <QCache>
#include <QCollator>
#include <QDateTime>
#include <QFileInfo>
#include <QMutex>
#include <QSize>

namespace {
QString tagsFromValues(const QStringList& values)
{
    if (values.size() == 1) {
        return values.at(0);
    }

    QStringList alphabeticalOrderTags = values;
    QCollator coll;
    coll.setNumericMode(true);
    std::sort(alphabeticalOrderTags.begin(), alphabeticalOrderTags.end(), [&](const QString& s1, const QString& s2) {
        return coll.compare(s1, s2) < 0;
    });
    return alphabeticalOrderTags.join(QLatin1String(", "));
}

using Property = KFileMetaData::Property::Property;
// Mapping from the KFM::Property to the KFileItemModel roles.
const QHash<Property, QByteArray>& propertyRoleMap()
{
    static const auto map = QHash<Property, QByteArray>{
        {Property::Rating, QByteArrayLiteral("rating")},
        {Property::Comment, QByteArrayLiteral("comment")},
        {Property::Title, QByteArrayLiteral("title")},
        {Property::Author, QByteArrayLiteral("author")},
        {Property::Publisher, QByteArrayLiteral("publisher")},
        {Property::PageCount, QByteArrayLiteral("pageCount")},
        {Property::WordCount, QByteArrayLiteral("wordCount")},
        {Property::LineCount, QByteArrayLiteral("lineCount")},
        {Property::Width, QByteArrayLiteral("width")},
        {Property::Height, QByteArrayLiteral("height")},
        {Property::ImageDateTime, QByteArrayLiteral("imageDateTime")},
        {Property::ImageOrientation, QByteArrayLiteral("orientation")},
        {Property::Artist, QByteArrayLiteral("artist")},
        {Property::Genre, QByteArrayLiteral("genre")},
        {Property::Album, QByteArrayLiteral("album")},
        {Property::Duration, QByteArrayLiteral("duration")},
        {Property::BitRate, QByteArrayLiteral("bitrate")},
        {Property::AspectRatio, QByteArrayLiteral("aspectRatio")},
        {Property::FrameRate, QByteArrayLiteral("frameRate")},
        {Property::ReleaseYear, QByteArrayLiteral("releaseYear")},
        {Property::TrackNumber, QByteArrayLiteral("track")},
        {Property::AudioCodec, QByteArrayLiteral("audioCodec")},
        {Property::VideoCodec, QByteArrayLiteral("videoCodec")},
        {Property::PixelFormat, QByteArrayLiteral("pixelFormat")},
        {Property::ColorSpace, QByteArrayLiteral("colorSpace")},
    };
    return map;
}

// Roles that need the file's contents to be read, as opposed to its extended attributes.
bool needsExtraction(const QSet<QByteArray>& roles)
{
    if (roles.contains("dimensions")) {
        return true;
    }
    for (const QByteArray& role : propertyRoleMap()) {
        if (roles.contains(role)) {
            return true;
        }
    }
    return false;
}
}

struct KFileMetaDataRolesProviderSingleton {
    KFileMetaDataRolesProvider instance;
};
Q_GLOBAL_STATIC(KFileMetaDataRolesProviderSingleton, s_fileMetaDataRolesProvider)

KFileMetaDataRolesProvider& KFileMetaDataRolesProvider::instance()
{
    return s_fileMetaDataRolesProvider->instance;
}

KFileMetaDataRolesProvider::~KFileMetaDataRolesProvider()
{
}

QSet<QByteArray> KFileMetaDataRolesProvider::roles() const
{
    return m_roles;
}

namespace {
// Extracted properties of recently read files, valid while the file's size and modification time
// are unchanged. Only kept in memory, so returning to a folder or a tooltip doesn't read the file again.
struct CachedProperties {
    QDateTime modified;
    qint64 size;
    KFileMetaData::PropertyMultiMap properties;
};
constexpr int MaxCachedFiles = 4000;
Q_GLOBAL_STATIC(QMutex, s_cacheMutex)
using PropertiesCache = QCache<QString, CachedProperties>;
Q_GLOBAL_STATIC_WITH_ARGS(PropertiesCache, s_cache, (MaxCachedFiles))
}

KFileMetaData::PropertyMultiMap KFileMetaDataRolesProvider::extract(const QString& path, const QString& mimeType)
{
    const QFileInfo info(path);
    const QDateTime modified = info.lastModified();
    const qint64 size = info.size();
    {
        QMutexLocker locker(s_cacheMutex());
        if (const CachedProperties* cached = s_cache()->object(path); cached && cached->modified == modified && cached->size == size) {
            return cached->properties;
        }
    }

    // Extractor plugins are loaded once per thread and used only by that thread.
    thread_local const KFileMetaData::ExtractorCollection collection;

    KFileMetaData::SimpleExtractionResult result(path, mimeType, KFileMetaData::ExtractionResult::ExtractMetaData);
    const QList<KFileMetaData::Extractor*> extractors = collection.fetchExtractors(mimeType);
    for (KFileMetaData::Extractor* extractor : extractors) {
        extractor->extract(&result);
    }
    const KFileMetaData::PropertyMultiMap properties = result.properties();

    QMutexLocker locker(s_cacheMutex());
    s_cache()->insert(path, new CachedProperties{modified, size, properties});
    return properties;
}

QHash<QByteArray, QVariant> KFileMetaDataRolesProvider::roleValues(const QString& path, const QString& mimeType, const QSet<QByteArray>& roles) const
{
    QHash<QByteArray, QVariant> values;

    using entry = std::pair<const KFileMetaData::Property::Property&, const QVariant&>;

    const KFileMetaData::PropertyMultiMap propMap = needsExtraction(roles) ? extract(path, mimeType) : KFileMetaData::PropertyMultiMap();
    auto rangeBegin = propMap.constKeyValueBegin();

    while (rangeBegin != propMap.constKeyValueEnd()) {
        auto key = (*rangeBegin).first;

        auto rangeEnd = std::find_if(rangeBegin, propMap.constKeyValueEnd(), [key](const entry& e) {
            return e.first != key;
        });

        const QByteArray role = propertyRoleMap().value(key);
        if (role.isEmpty() || !roles.contains(role)) {
            rangeBegin = rangeEnd;
            continue;
        }

        const KFileMetaData::PropertyInfo propertyInfo(key);
        auto distance = std::distance(rangeBegin, rangeEnd);
        if (distance > 1) {
            QVariantList list;
            list.reserve(static_cast<int>(distance));
            std::for_each(rangeBegin, rangeEnd, [&list](const entry& s) {
                list.append(s.second);
            });
            values.insert(role, propertyInfo.formatAsDisplayString(list));
        } else {
            if (propertyInfo.valueType() == QMetaType::Type::QDateTime) {
                // Let dolphin format later Dates
                values.insert(role, (*rangeBegin).second);
            } else if (key == Property::Rating) {
                values.insert(role, (*rangeBegin).second.toInt());
            } else {
                values.insert(role, propertyInfo.formatAsDisplayString((*rangeBegin).second));
            }
        }
        rangeBegin = rangeEnd;
    }

    if (roles.contains("dimensions")) {
        bool widthOk = false;
        bool heightOk = false;

        const int width = propMap.value(KFileMetaData::Property::Width).toInt(&widthOk);
        const int height = propMap.value(KFileMetaData::Property::Height).toInt(&heightOk);

        if (widthOk && heightOk && width >= 0 && height >= 0) {
            values.insert("dimensions", QSize(width, height));
        }
    }

    KFileMetaData::UserMetaData::Attributes attributes;
    if (roles.contains("tags")) {
        attributes |= KFileMetaData::UserMetaData::Tags;
    }
    if (roles.contains("rating")) {
        attributes |= KFileMetaData::UserMetaData::Rating;
    }
    if (roles.contains("comment")) {
        attributes |= KFileMetaData::UserMetaData::Comment;
    }
    if (roles.contains("originUrl")) {
        attributes |= KFileMetaData::UserMetaData::OriginUrl;
    }

    if (attributes == KFileMetaData::UserMetaData::None) {
        return values;
    }

    KFileMetaData::UserMetaData md(path);
    attributes = md.queryAttributes(attributes);

    if (attributes & KFileMetaData::UserMetaData::Tags) {
        values.insert("tags", tagsFromValues(md.tags()));
    }
    if (attributes & KFileMetaData::UserMetaData::Rating) {
        values.insert("rating", md.rating());
    }
    if (attributes & KFileMetaData::UserMetaData::Comment) {
        values.insert("comment", md.userComment());
    }
    if (attributes & KFileMetaData::UserMetaData::OriginUrl) {
        values.insert("originUrl", md.originUrl());
    }

    return values;
}

KFileMetaDataRolesProvider::KFileMetaDataRolesProvider()
{
    // Display roles filled from the extracted properties
    for (const auto& role : propertyRoleMap()) {
        m_roles.insert(role);
    }
    m_roles.insert("dimensions");

    // Display roles provided by UserMetaData
    m_roles.insert(QByteArrayLiteral("tags"));
    m_roles.insert(QByteArrayLiteral("rating"));
    m_roles.insert(QByteArrayLiteral("comment"));
    m_roles.insert(QByteArrayLiteral("originUrl"));
}
