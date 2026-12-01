/*
    SPDX-FileCopyrightText: 2019 Ismael Asensio <isma.af@mgmail.com>
    SPDX-FileCopyrightText: 2025 Felix Ernst <felixernst@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DOLPHINQUERY_H
#define DOLPHINQUERY_H

#include "config-dolphin.h"
#include "dolphin_export.h"
#include "dolphin_searchsettings.h"

#include <QString>
#include <QUrl>

class DolphinQueryTest;

namespace Search
{

/** Specifies which locations the user expects to be searched for matches. */
enum class SearchLocations {
    FromHere, /// Search in m_searchUrl and its sub-folders.
    Everywhere, /// Search "Everywhere" as far as possible.
};

/** Specifies if items should be added to the search results when their file names or contents matches the search term. */
enum class SearchThrough {
    FileNames,
    FileContents, // This option currently also includes any searches that search both through FileContents and FileNames at once because we currently provide
                  // no option to toggle between only searching FileContents or FileContents & FileNames for any search tool.
};

enum class SearchTool {
    Filenamesearch, // Contrary to its name, it can actually also search in file contents.
};

/** @returns whether the @p urlScheme should be considered a search scheme. */
bool isSupportedSearchScheme(const QString &urlScheme);

/**
 * @brief An object that fully specifies a search configuration.
 *
 * A DolphinQuery encompasses all state information to uniquely identify a search. It describes the search term, search tool, search options, and requirements
 * towards results. As such it can fully contain all state information of the Search::Bar because the search bars only goal is configuring and then triggering
 * a search.
 *
 * The @a toUrl() method constructs a search URL from the DolphinQuery which Dolphin can open to start searching. Such a search URL can also be transformed
 * back into a DolphinQuery object through the DolphinQuery constructor.
 *
 * Most widgets in the search UI have a `updateState()` method that takes a DolphinQuery as an argument. These methods will update the components' state to be
 * in line with the DolphinQuery object's configuration.
 */
class DolphinQuery
{
public:
    /**
     * @brief Automagically constructs a DolphinQuery based on the given @p url.
     * @param url In the most usual case @p url is considered the search path and the DolphinQuery object is initialized based on saved user preferences.
     *            However, if the @p url has query information encoded in itself, which is supposed to be the case if the QUrl::scheme() of the @p url is
     *            "filenamesearch", this constructor retrieves all the information from the @p url and initializes the DolphinQuery
     *            with it.
     * @param backupSearchPath The last non-search location the user was on.
     *                         A DolphinQuery object should always be fully constructible from the main @p url parameter. However, the data encoded in @url
     *                         might not contain any search path, for example because the constructed DolphinQuery object is supposed to search "everywhere".
     *                         This is fine until this DolphinQuery object is switched to search in a specific location instead. In that case, this
     *                         @p backupSearchPath will become the new searchPath() of this DolphinQuery.
     */
    explicit DolphinQuery(const QUrl &url, const QUrl &backupSearchPath);

    /**
     * @returns a representation of this DolphinQuery as a QUrl. This QUrl can be opened in Dolphin to trigger a search that is identical to the conditions
     *          provided by this DolphinQuery object.
     */
    QUrl toUrl() const;

    void setSearchLocations(SearchLocations searchLocations);
    inline SearchLocations searchLocations() const
    {
        return m_searchLocations;
    };

    /**
     * Set this query to search in @p searchPath. However, if @a searchLocations() is set to "Everywhere", @p searchPath is effectively ignored because it is
     * assumed that searching everywhere also includes @p searchPath.
     */
    void setSearchPath(const QUrl &searchPath);
    /**
     * @returns in which specific directory this query will search if the search location is not set to "Everywhere". When searching "Everywhere" this url is
     *          ignored completely.
     */
    inline QUrl searchPath() const
    {
        return m_searchPath;
    };

    /**
     * Set whether search results should match the search term with their names or contain it in their file contents.
     */
    void setSearchThrough(SearchThrough searchThrough);
    inline SearchThrough searchThrough() const
    {
        return m_searchThrough;
    };

    /**
     * Set the search tool or backend that will be used to @p searchTool.
     */
    inline void setSearchTool(SearchTool searchTool)
    {
        m_searchTool = searchTool;
        // We do not remove any search parameters here, even if the new search tool does not support them. This is an attempt to avoid that we unnecessarily
        // throw away configuration data. Non-applicable search parameters will be lost when exporting this DolphinQuery to a URL,
        // but such an export won't happen if the changed DolphinQuery is not a valid search e.g. because the searchTerm().isEmpty() and every other search
        // parameter is not supported by the new search tool.
    };
    /** @returns the search tool to be used for this search. */
    inline SearchTool searchTool() const
    {
        return m_searchTool;
    };

    /**
     * Sets the search text the user entered into the search field to @p searchTerm.
     */
    inline void setSearchTerm(const QString &searchTerm)
    {
        m_searchTerm = searchTerm;
    };
    /** @return the search text the user entered into the search field. */
    inline QString searchTerm() const
    {
        return m_searchTerm;
    };

    bool operator==(const DolphinQuery &) const = default;

    /**
     * @returns a title to be used in user-facing situations to represent this DolphinQuery, such as "Query Results from 'importantFile'".
     */
    QString title() const;

private:
    /** Specifies which locations will be searched for the search terms. */
    SearchLocations m_searchLocations = SearchSettings::location() == QLatin1String("Everywhere") ? SearchLocations::Everywhere : SearchLocations::FromHere;

    /**
     * Specifies where searching will begin.
     * @note The value of this variable is ignored when this query is set to search "Everywhere".
     */
    QUrl m_searchPath;

    /** Specifies whether file names, file contents, or both will be searched for the search terms. */
    SearchThrough m_searchThrough = SearchSettings::what() == QLatin1String("FileContents") ? SearchThrough::FileContents : SearchThrough::FileNames;

    /** Specifies which search tool will be used for the search. */
    SearchTool m_searchTool = SearchTool::Filenamesearch;

    QString m_searchTerm;

    friend DolphinQueryTest;
};
}

#endif //DOLPHINQUERY_H
