/*
 * SPDX-FileCopyrightText: 2026 SonicDE contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef METADATAWIDGET_H
#define METADATAWIDGET_H

#include "dolphin_export.h"

#include <KFileItem>
#include <KFileMetaData/Properties>

#include <QHash>
#include <QWidget>

class KRatingWidget;
class QCheckBox;
class QGridLayout;
class QLabel;
class QLineEdit;

/**
 * @brief Shows the details and metadata of one or more items.
 *
 * Used by the information panel and the tooltips. Properties read from the file
 * contents are extracted off the GUI thread; rating, tags and comment can be edited
 * and are stored on the files through KFileMetaData::UserMetaData.
 */
class DOLPHIN_EXPORT MetaDataWidget : public QWidget {
    Q_OBJECT

public:
    enum class DateFormat {
        Long,
        Short,
    };

    enum class ConfigurationMode {
        ReStart, ///< Show a checkbox for every row to choose the shown rows.
        Accept, ///< Save the choice made since ReStart and show the chosen rows.
        Cancel, ///< Drop the choice made since ReStart.
    };

    explicit MetaDataWidget(QWidget* parent = nullptr);
    ~MetaDataWidget() override;

    void setItems(const KFileItemList& items);
    KFileItemList items() const;

    void setDateFormat(DateFormat format);
    DateFormat dateFormat() const;

    /** Tooltips show the values without editors. */
    void setReadOnly(bool readOnly);

    void setConfigurationMode(ConfigurationMode mode);

Q_SIGNALS:
    void urlActivated(const QUrl& url);
    /** Is emitted once every row for @p items is shown, including extracted properties. */
    void metaDataRequestFinished(const KFileItemList& items);

private:
    struct Row {
        QString key;
        QString label;
        QWidget* value;
    };

    void rebuild();
    void clearRows();
    void addRow(const QString& key, const QString& label, QWidget* value);
    QLabel* valueLabel(const QString& text);
    QString formatDate(const QDateTime& dateTime) const;
    void addItemRows();
    void addPropertyRows(const KFileMetaData::PropertyMultiMap& properties);
    void addUserMetaDataRows();
    void applyRating(int rating);
    void applyTags(const QString& text);
    void applyComment(const QString& text);
    void announceChanges();

    KFileItemList m_items;
    DateFormat m_dateFormat = DateFormat::Long;
    bool m_readOnly = false;
    bool m_configuring = false;
    quint64 m_generation = 0;
    KFileMetaData::PropertyMultiMap m_properties;
    QStringList m_hiddenKeys;
    QGridLayout* m_layout;
    QList<Row> m_rows;
    QHash<QString, QCheckBox*> m_checkBoxes;
};

#endif
