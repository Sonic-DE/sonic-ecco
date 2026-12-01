/*
 * SPDX-FileCopyrightText: 2026 SonicDE contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "metadatawidget.h"

#include "kitemviews/private/kfilemetadatarolesprovider.h"

#include <KConfigGroup>
#include <KDirNotify>
#include <KFileMetaData/PropertyInfo>
#include <KFileMetaData/UserMetaData>
#include <KFormat>
#include <KIO/Global>
#include <KLocalizedString>
#include <KRatingWidget>
#include <KSharedConfig>

#include <QCheckBox>
#include <QCollator>
#include <QFuture>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QThreadPool>
#include <QtConcurrentRun>

namespace {
constexpr auto ConfigGroup = "MetaDataWidget";
constexpr auto HiddenKey = "HiddenProperties";

const QStringList& defaultHiddenKeys()
{
    static const QStringList keys{QStringLiteral("kfileitem#accessed"), QStringLiteral("kfileitem#owner"), QStringLiteral("kfileitem#permissions")};
    return keys;
}

QStringList splitTags(const QString& text)
{
    QStringList tags;
    const QStringList parts = text.split(QLatin1Char(','));
    for (const QString& part : parts) {
        const QString tag = part.trimmed();
        if (!tag.isEmpty() && !tags.contains(tag)) {
            tags.append(tag);
        }
    }
    return tags;
}
}

MetaDataWidget::MetaDataWidget(QWidget* parent)
    : QWidget(parent)
    , m_layout(new QGridLayout(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setColumnStretch(1, 1);
    m_hiddenKeys = KConfigGroup(KSharedConfig::openConfig(), QLatin1String(ConfigGroup)).readEntry(HiddenKey, defaultHiddenKeys());
}

MetaDataWidget::~MetaDataWidget() = default;

void MetaDataWidget::setItems(const KFileItemList& items)
{
    m_items = items;
    m_properties.clear();
    const quint64 generation = ++m_generation;
    rebuild();

    const KFileItem item = items.count() == 1 ? items.first() : KFileItem();
    if (item.isNull() || item.isDir() || item.localPath().isEmpty()) {
        // Nothing to extract: report completion once the caller is back in the event loop, as for extracted items.
        QMetaObject::invokeMethod(
            this,
            [this, generation]() {
                if (generation == m_generation) {
                    Q_EMIT metaDataRequestFinished(m_items);
                }
            },
            Qt::QueuedConnection);
        return;
    }

    QtConcurrent::run(QThreadPool::globalInstance(), &KFileMetaDataRolesProvider::extract, item.localPath(), item.mimetype())
        .then(this, [this, generation](const KFileMetaData::PropertyMultiMap& properties) {
            if (generation != m_generation) {
                return;
            }
            m_properties = properties;
            rebuild();
            Q_EMIT metaDataRequestFinished(m_items);
        });
}

KFileItemList MetaDataWidget::items() const
{
    return m_items;
}

void MetaDataWidget::setDateFormat(DateFormat format)
{
    if (m_dateFormat != format) {
        m_dateFormat = format;
        rebuild();
    }
}

MetaDataWidget::DateFormat MetaDataWidget::dateFormat() const
{
    return m_dateFormat;
}

void MetaDataWidget::setReadOnly(bool readOnly)
{
    if (m_readOnly != readOnly) {
        m_readOnly = readOnly;
        rebuild();
    }
}

void MetaDataWidget::setConfigurationMode(ConfigurationMode mode)
{
    switch (mode) {
    case ConfigurationMode::ReStart:
        m_configuring = true;
        break;
    case ConfigurationMode::Accept: {
        m_hiddenKeys.clear();
        for (auto it = m_checkBoxes.cbegin(); it != m_checkBoxes.cend(); ++it) {
            if (!it.value()->isChecked()) {
                m_hiddenKeys.append(it.key());
            }
        }
        KConfigGroup group(KSharedConfig::openConfig(), QLatin1String(ConfigGroup));
        group.writeEntry(HiddenKey, m_hiddenKeys);
        group.sync();
        m_configuring = false;
        break;
    }
    case ConfigurationMode::Cancel:
        m_configuring = false;
        break;
    }
    rebuild();
}

void MetaDataWidget::clearRows()
{
    m_checkBoxes.clear();
    m_rows.clear();
    while (QLayoutItem* layoutItem = m_layout->takeAt(0)) {
        delete layoutItem->widget();
        delete layoutItem;
    }
}

void MetaDataWidget::rebuild()
{
    clearRows();
    if (m_items.isEmpty()) {
        return;
    }

    addItemRows();
    addPropertyRows(m_properties);
    addUserMetaDataRows();

    int row = 0;
    for (const Row& entry : std::as_const(m_rows)) {
        if (m_configuring) {
            auto checkBox = new QCheckBox(entry.label, this);
            checkBox->setChecked(!m_hiddenKeys.contains(entry.key));
            m_checkBoxes.insert(entry.key, checkBox);
            m_layout->addWidget(checkBox, row, 0, Qt::AlignTop);
        } else if (m_hiddenKeys.contains(entry.key)) {
            delete entry.value;
            continue;
        } else {
            auto label = new QLabel(entry.label, this);
            label->setForegroundRole(QPalette::PlaceholderText);
            m_layout->addWidget(label, row, 0, Qt::AlignRight | Qt::AlignTop);
        }
        m_layout->addWidget(entry.value, row, 1);
        ++row;
    }
}

void MetaDataWidget::addRow(const QString& key, const QString& label, QWidget* value)
{
    m_rows.append({key, label, value});
}

QLabel* MetaDataWidget::valueLabel(const QString& text)
{
    auto label = new QLabel(text, this);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QString MetaDataWidget::formatDate(const QDateTime& dateTime) const
{
    return KFormat().formatRelativeDateTime(dateTime, m_dateFormat == DateFormat::Long ? QLocale::LongFormat : QLocale::ShortFormat);
}

void MetaDataWidget::addItemRows()
{
    if (m_items.count() > 1) {
        KIO::filesize_t totalSize = 0;
        for (const KFileItem& item : std::as_const(m_items)) {
            if (!item.isDir()) {
                totalSize += item.size();
            }
        }
        addRow(QStringLiteral("kfileitem#count"),
            i18nc("@label number of selected items", "Items:"),
            valueLabel(i18ncp("@info", "%1 item", "%1 items", m_items.count())));
        addRow(QStringLiteral("kfileitem#totalSize"), i18nc("@label", "Total size:"), valueLabel(KIO::convertSize(totalSize)));
        return;
    }

    const KFileItem& item = m_items.first();
    addRow(QStringLiteral("kfileitem#type"), i18nc("@label", "Type:"), valueLabel(item.mimeComment()));
    if (!item.isDir()) {
        addRow(QStringLiteral("kfileitem#size"), i18nc("@label", "Size:"), valueLabel(KIO::convertSize(item.size())));
    }
    if (item.isLink()) {
        addRow(QStringLiteral("kfileitem#linkDest"), i18nc("@label", "Link to:"), valueLabel(item.linkDest()));
    }
    const QDateTime modified = item.time(KFileItem::ModificationTime);
    if (modified.isValid()) {
        addRow(QStringLiteral("kfileitem#modified"), i18nc("@label", "Modified:"), valueLabel(formatDate(modified)));
    }
    const QDateTime created = item.time(KFileItem::CreationTime);
    if (created.isValid()) {
        addRow(QStringLiteral("kfileitem#created"), i18nc("@label", "Created:"), valueLabel(formatDate(created)));
    }
    const QDateTime accessed = item.time(KFileItem::AccessTime);
    if (accessed.isValid()) {
        addRow(QStringLiteral("kfileitem#accessed"), i18nc("@label", "Accessed:"), valueLabel(formatDate(accessed)));
    }
    addRow(QStringLiteral("kfileitem#owner"), i18nc("@label", "Owner:"), valueLabel(item.user()));
    addRow(QStringLiteral("kfileitem#permissions"), i18nc("@label", "Permissions:"), valueLabel(item.permissionsString()));
}

void MetaDataWidget::addPropertyRows(const KFileMetaData::PropertyMultiMap& properties)
{
    struct PropertyRow {
        QString key;
        QString label;
        QString text;
    };
    QList<PropertyRow> propertyRows;

    const QList<KFileMetaData::Property::Property> keys = properties.uniqueKeys();
    for (const KFileMetaData::Property::Property property : keys) {
        // Rating and comment are shown, and edited, with the user metadata below.
        if (property == KFileMetaData::Property::Rating || property == KFileMetaData::Property::Comment) {
            continue;
        }
        const KFileMetaData::PropertyInfo info(property);
        const QVariantList values = properties.values(property);
        QString text;
        if (values.count() == 1 && info.valueType() == QMetaType::Type::QDateTime) {
            text = formatDate(values.first().toDateTime());
        } else if (values.count() == 1) {
            text = info.formatAsDisplayString(values.first());
        } else {
            text = info.formatAsDisplayString(values);
        }
        if (!text.isEmpty()) {
            propertyRows.append({QStringLiteral("property#") + info.name(), i18nc("@label %1 is a property name", "%1:", info.displayName()), text});
        }
    }

    QCollator collator;
    std::sort(propertyRows.begin(), propertyRows.end(), [&collator](const PropertyRow& a, const PropertyRow& b) {
        return collator.compare(a.label, b.label) < 0;
    });
    for (const PropertyRow& propertyRow : std::as_const(propertyRows)) {
        addRow(propertyRow.key, propertyRow.label, valueLabel(propertyRow.text));
    }
}

void MetaDataWidget::addUserMetaDataRows()
{
    for (const KFileItem& item : std::as_const(m_items)) {
        if (item.localPath().isEmpty()) {
            return; // Only local files carry user metadata.
        }
    }

    // Several items show empty editors; a change applies to all of them.
    const bool single = m_items.count() == 1;
    const KFileMetaData::UserMetaData metaData(m_items.first().localPath());
    const int rating = single ? metaData.rating() : 0;
    const QStringList tags = single ? metaData.tags() : QStringList();
    const QString comment = single ? metaData.userComment() : QString();

    if (!m_readOnly || rating > 0) {
        auto ratingWidget = new KRatingWidget(this);
        ratingWidget->setMaxRating(10);
        ratingWidget->setHalfStepsEnabled(true);
        ratingWidget->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        ratingWidget->setRating(rating);
        if (m_readOnly) {
            ratingWidget->setAttribute(Qt::WA_TransparentForMouseEvents);
        } else {
            connect(ratingWidget, &KRatingWidget::ratingChanged, this, &MetaDataWidget::applyRating);
        }
        addRow(QStringLiteral("usermetadata#rating"), i18nc("@label", "Rating:"), ratingWidget);
    }

    if (m_readOnly) {
        if (!tags.isEmpty()) {
            addRow(QStringLiteral("usermetadata#tags"), i18nc("@label", "Tags:"), valueLabel(tags.join(QLatin1String(", "))));
        }
        if (!comment.isEmpty()) {
            addRow(QStringLiteral("usermetadata#comment"), i18nc("@label", "Comment:"), valueLabel(comment));
        }
    } else {
        auto tagsEdit = new QLineEdit(tags.join(QLatin1String(", ")), this);
        tagsEdit->setPlaceholderText(i18nc("@info:placeholder", "Add tags, separated by commas"));
        connect(tagsEdit, &QLineEdit::editingFinished, this, [this, tagsEdit]() {
            applyTags(tagsEdit->text());
        });
        addRow(QStringLiteral("usermetadata#tags"), i18nc("@label", "Tags:"), tagsEdit);

        auto commentEdit = new QLineEdit(comment, this);
        commentEdit->setPlaceholderText(i18nc("@info:placeholder", "Add a comment"));
        connect(commentEdit, &QLineEdit::editingFinished, this, [this, commentEdit]() {
            applyComment(commentEdit->text());
        });
        addRow(QStringLiteral("usermetadata#comment"), i18nc("@label", "Comment:"), commentEdit);
    }

    const QUrl originUrl = single ? metaData.originUrl() : QUrl();
    if (originUrl.isValid()) {
        auto originLabel = valueLabel(QStringLiteral("<a href=\"%1\">%2</a>").arg(originUrl.toString().toHtmlEscaped(), originUrl.toDisplayString().toHtmlEscaped()));
        originLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
        connect(originLabel, &QLabel::linkActivated, this, [this](const QString& link) {
            Q_EMIT urlActivated(QUrl(link));
        });
        addRow(QStringLiteral("usermetadata#originUrl"), i18nc("@label", "Downloaded from:"), originLabel);
    }
}

void MetaDataWidget::applyRating(int rating)
{
    for (const KFileItem& item : std::as_const(m_items)) {
        KFileMetaData::UserMetaData(item.localPath()).setRating(rating);
    }
    announceChanges();
}

void MetaDataWidget::applyTags(const QString& text)
{
    const QStringList tags = splitTags(text);
    for (const KFileItem& item : std::as_const(m_items)) {
        KFileMetaData::UserMetaData metaData(item.localPath());
        if (metaData.tags() != tags) {
            metaData.setTags(tags);
        }
    }
    announceChanges();
}

void MetaDataWidget::applyComment(const QString& text)
{
    for (const KFileItem& item : std::as_const(m_items)) {
        KFileMetaData::UserMetaData metaData(item.localPath());
        if (metaData.userComment() != text) {
            metaData.setUserComment(text);
        }
    }
    announceChanges();
}

void MetaDataWidget::announceChanges()
{
    // Views refresh changed items through KDirLister, which also re-reads their metadata roles.
    QList<QUrl> urls;
    urls.reserve(m_items.count());
    for (const KFileItem& item : std::as_const(m_items)) {
        urls.append(item.url());
    }
    org::kde::KDirNotify::emitFilesChanged(urls);
}

#include "moc_metadatawidget.cpp"
