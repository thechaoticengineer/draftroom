#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "drafts.h"

class DraftroomTests : public QObject
{
    Q_OBJECT

private slots:
    void autosavesAndReopensTheActiveDraft()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        {
            Drafts drafts(directory.path());
            QVERIFY(drafts.editable());
            drafts.setTitle("A walk home");
            drafts.setBody(QString::fromUtf8("I heard the café close.\nI kept walking."));
            QTRY_VERIFY(!drafts.dirty());
            drafts.newDraft();
            drafts.setTitle("Another day");
            drafts.setBody("I started again.");
            QVERIFY(drafts.save());
        }
        Drafts reopened(directory.path());
        QCOMPARE(reopened.activeIndex(), 1);
        QCOMPARE(reopened.title(), "Another day");
        QVERIFY(reopened.openDraft(0));
        QCOMPARE(reopened.title(), "A walk home");
        QCOMPARE(reopened.body(), QString::fromUtf8("I heard the café close.\nI kept walking."));
    }

    void rejectsAnotherWriterAndPreservesAnUnreadableLibrary()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        {
            Drafts first(directory.path());
            Drafts second(directory.path());
            QVERIFY(first.editable());
            QVERIFY(!second.editable());
        }
        QFile library(directory.filePath("drafts.json"));
        QVERIFY(library.open(QIODevice::WriteOnly));
        QCOMPARE(library.write("{broken"), 7);
        library.close();
        Drafts drafts(directory.path());
        QVERIFY(!drafts.editable());
        drafts.setBody("This must not replace the file.");
        QVERIFY(drafts.save());
        QVERIFY(library.open(QIODevice::ReadOnly));
        QCOMPARE(library.readAll(), "{broken");
    }
};

QTEST_MAIN(DraftroomTests)
#include "drafts-test.moc"
