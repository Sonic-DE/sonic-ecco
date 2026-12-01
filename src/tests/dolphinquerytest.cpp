/*
    SPDX-FileCopyrightText: 2019 Ismael Asensio <isma.af@mgmail.com>
    SPDX-FileCopyrightText: 2025 Felix Ernst <felixernst@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "search/dolphinquery.h"

#include <QTest>

#include <QStandardPaths>
#include <QUrl>

class DolphinQueryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void testExportImport();
};

void DolphinQueryTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

/**
 * Tests whether exporting a DolphinQuery object to a URL and then constructing a DolphinQuery object from that URL recreates the same DolphinQuery.
 */
void DolphinQueryTest::testExportImport()
{
    /// Initialize the DolphinQuery with some standard settings.
    const QUrl searchPath1{"file:///someNonExistentUrl"};
    Search::DolphinQuery query{searchPath1, searchPath1};
    query.setSearchLocations(Search::SearchLocations::FromHere);
    QVERIFY(query.searchLocations() == Search::SearchLocations::FromHere);
    query.setSearchThrough(Search::SearchThrough::FileNames);
    QVERIFY(query.searchThrough() == Search::SearchThrough::FileNames);
    query.setSearchTool(Search::SearchTool::Filenamesearch);
    QVERIFY(query.searchTool() == Search::SearchTool::Filenamesearch);
    QVERIFY(Search::isSupportedSearchScheme(query.toUrl().scheme()));
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath1)); // Export then import

    /// Test that exporting and importing works as expected no matter which aspect we change.
    query.setSearchThrough(Search::SearchThrough::FileContents);
    QVERIFY(query.searchThrough() == Search::SearchThrough::FileContents);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath1)); // Export then import

    constexpr QLatin1String searchTerm1{"abc"};
    query.setSearchTerm(searchTerm1);
    QVERIFY(query.searchTerm() == searchTerm1);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath1)); // Export then import

    query.setSearchThrough(Search::SearchThrough::FileNames);
    QVERIFY(query.searchThrough() == Search::SearchThrough::FileNames);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath1)); // Export then import

    QVERIFY(query.searchPath() == searchPath1);
    const QUrl searchPath2{"file:///someNonExistentUrl2"};
    query.setSearchPath(searchPath2);
    QVERIFY(query.searchPath() == searchPath2);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), QUrl{})); // Export then import. The QUrl{} fallback does not matter because otherUrl is imported.

    query.setSearchLocations(Search::SearchLocations::Everywhere);
    QVERIFY(query.searchLocations() == Search::SearchLocations::Everywhere);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath2)); // Export then import. searchPath2 is required to match as the fallback.

    QVERIFY(query.searchTerm() == searchTerm1);
    constexpr QLatin1String searchTerm2{"xyz"};
    query.setSearchTerm(searchTerm2);
    QVERIFY(query.searchTerm() == searchTerm2);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), searchPath2)); // Export then import

    QVERIFY(query.searchLocations() == Search::SearchLocations::Everywhere);
    query.setSearchLocations(Search::SearchLocations::FromHere);
    QVERIFY(query.searchLocations() == Search::SearchLocations::FromHere);
    QVERIFY(query.searchPath() == searchPath2);
    QVERIFY(query == Search::DolphinQuery(query.toUrl(), QUrl{})); // Export then import. The QUrl{} fallback does not matter because searchPath2 is imported.
}

QTEST_MAIN(DolphinQueryTest)

#include "dolphinquerytest.moc"
