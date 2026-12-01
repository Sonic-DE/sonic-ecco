/*
 * SPDX-FileCopyrightText: 2012 Peter Penz <peter.penz19@gmail.com>
 * SPDX-FileCopyrightText: 2013 Vishesh Handa <me@vhanda.in>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KFILEMETADATAROLESPROVIDER_H
#define KFILEMETADATAROLESPROVIDER_H

#include "dolphin_export.h"

#include <KFileMetaData/Properties>

#include <QHash>
#include <QSet>
#include <QVariant>

/**
 * @brief Allows accessing metadata of a file by providing KFileItemModel roles.
 *
 * Is a helper class for KFileItemModelRolesUpdater to retrieve roles that
 * are only accessible by reading the file's metadata. Extraction reads the
 * file itself, so callers run roleValues() and extract() outside the GUI thread;
 * both are safe to call from several threads at once.
 */
class DOLPHIN_EXPORT KFileMetaDataRolesProvider {
public:
    static KFileMetaDataRolesProvider& instance();
    virtual ~KFileMetaDataRolesProvider();

    /**
     * @return Roles that can be provided by KFileMetaDataRolesProvider.
     */
    QSet<QByteArray> roles() const;

    /**
     * @return Values for the roles \a roles that can be determined from the
     *         local file \a path of type \a mimeType.
     */
    QHash<QByteArray, QVariant> roleValues(const QString& path, const QString& mimeType, const QSet<QByteArray>& roles) const;

    /**
     * @return The metadata properties of the local file \a path of type \a mimeType.
     */
    static KFileMetaData::PropertyMultiMap extract(const QString& path, const QString& mimeType);

protected:
    KFileMetaDataRolesProvider();

private:
    QSet<QByteArray> m_roles;

    friend struct KFileMetaDataRolesProviderSingleton;
};

#endif
