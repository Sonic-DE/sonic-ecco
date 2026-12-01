/*
 * SPDX-FileCopyrightText: 2026 SonicDE contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemviews/private/kfilemetadatarolesprovider.h"

#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/UserMetaData>

#include <QImage>
#include <QSize>
#include <QTemporaryDir>
#include <QTest>

class KFileMetaDataRolesProviderTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testUserMetaDataRoles();
    void testRolesNotRequested();
    void testExtractedDimensions();
    void testChangedFileIsReadAgain();
};

void KFileMetaDataRolesProviderTest::testUserMetaDataRoles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("rated.txt"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("text");
    file.close();

    KFileMetaData::UserMetaData metaData(path);
    if (!metaData.isSupported()) {
        QSKIP("The test folder's file system has no extended attributes");
    }
    QCOMPARE(metaData.setRating(8), KFileMetaData::UserMetaData::NoError);
    QCOMPARE(metaData.setTags({QStringLiteral("zebra"), QStringLiteral("apple")}), KFileMetaData::UserMetaData::NoError);
    QCOMPARE(metaData.setUserComment(QStringLiteral("a comment")), KFileMetaData::UserMetaData::NoError);

    const auto values = KFileMetaDataRolesProvider::instance().roleValues(path, QStringLiteral("text/plain"), {"rating", "tags", "comment"});
    QCOMPARE(values.value("rating").toString(), QStringLiteral("8"));
    QCOMPARE(values.value("tags").toString(), QStringLiteral("apple, zebra"));
    QCOMPARE(values.value("comment").toString(), QStringLiteral("a comment"));
}

void KFileMetaDataRolesProviderTest::testRolesNotRequested()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("plain.txt"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("text");
    file.close();

    QVERIFY(KFileMetaDataRolesProvider::instance().roleValues(path, QStringLiteral("text/plain"), {"text", "size"}).isEmpty());
}

void KFileMetaDataRolesProviderTest::testExtractedDimensions()
{
    if (KFileMetaData::ExtractorCollection().fetchExtractors(QStringLiteral("image/png")).isEmpty()) {
        QSKIP("No metadata extractor for PNG images is installed");
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("image.png"));
    QImage image(32, 16, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path, "PNG"));

    const auto values = KFileMetaDataRolesProvider::instance().roleValues(path, QStringLiteral("image/png"), {"dimensions", "width", "height"});
    QCOMPARE(values.value("dimensions").toSize(), QSize(32, 16));
}

void KFileMetaDataRolesProviderTest::testChangedFileIsReadAgain()
{
    if (KFileMetaData::ExtractorCollection().fetchExtractors(QStringLiteral("image/png")).isEmpty()) {
        QSKIP("No metadata extractor for PNG images is installed");
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("changing.png"));
    QImage image(32, 16, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path, "PNG"));
    const QSet<QByteArray> roles{"dimensions"};
    QCOMPARE(KFileMetaDataRolesProvider::instance().roleValues(path, QStringLiteral("image/png"), roles).value("dimensions").toSize(), QSize(32, 16));

    // A different size, so the cached properties no longer apply even within the same second.
    QImage larger(300, 200, QImage::Format_RGB32);
    larger.fill(Qt::blue);
    QVERIFY(larger.save(path, "PNG"));
    QCOMPARE(KFileMetaDataRolesProvider::instance().roleValues(path, QStringLiteral("image/png"), roles).value("dimensions").toSize(), QSize(300, 200));
}

QTEST_GUILESS_MAIN(KFileMetaDataRolesProviderTest)

#include "kfilemetadatarolesprovidertest.moc"
