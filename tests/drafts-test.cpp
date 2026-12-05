#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QtTest>

#include "drafts.h"
#include "review.h"
#include "theme.h"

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

    void reviewsASelectionAndWaitsForAnAttempt()
    {
        QTemporaryDir directory;
        const QString excerpt = QString::fromUtf8("I’m working");
        const QString line = excerpt + " on this since Monday.";
        const QString opening = QString::fromUtf8("On Monday, I took the long way home. 🚲\n\n");
        const QString closing = "\n\nIt was easier to start once I knew where the story would go.";
        Drafts drafts(directory.path());
        drafts.setTitle("A habit worth keeping");
        drafts.setBody(opening + line + closing);
        Review review(drafts, QCoreApplication::applicationFilePath());
        Theme theme;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("drafts", &drafts);
        engine.rootContext()->setContextProperty("review", &review);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *editor = window->findChild<QObject *>("editor");
        auto *button = window->findChild<QObject *>("reviewButton");
        QVERIFY(editor);
        QVERIFY(button);
        const int start = opening.size();
        QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, start), Q_ARG(int, start + line.size())));
        QCOMPARE(button->property("text").toString(), "Review selection");
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(!review.busy());
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QCOMPARE(drafts.body(), opening + line + closing);
        QVERIFY(review.selectionReview());
        QCOMPARE(review.findings().size(), 1);
        QCOMPARE(review.findingAt(start + 2), 0);
        QCOMPARE(review.findingStart(0), start);

        auto *document = editor->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        const auto formats = document->findBlock(start).layout()->formats();
        QVERIFY(std::any_of(formats.cbegin(), formats.cend(), [&excerpt](const auto &format) {
            return format.start == 0 && format.length == excerpt.size() && format.format.fontUnderline();
        }));
        review.reveal(0);
        QVERIFY(review.findings().first().toMap().value("example").toString().isEmpty());

        const auto screenshot = qEnvironmentVariable("DRAFTROOM_SCREENSHOT");
        if (!screenshot.isEmpty()) {
            QVERIFY(QMetaObject::invokeMethod(editor, "deselect"));
            QVERIFY(drafts.save());
            QTRY_VERIFY(window->isExposed());
            QTRY_VERIFY(window->grabWindow().save(screenshot));
        }

        QTextCursor edit(document);
        edit.setPosition(0);
        edit.insertText("First draft.\n\n");
        const int shifted = start + QString("First draft.\n\n").size();
        QTRY_COMPARE(review.findingStart(0), shifted);
        edit.setPosition(shifted);
        edit.setPosition(shifted + excerpt.size(), QTextCursor::KeepAnchor);
        edit.insertText("I have been working");
        QTRY_COMPARE(review.findingStart(0), -1);
        QTRY_VERIFY(!review.findings().first().toMap().value("located").toBool());
        review.reveal(0);
        QCOMPARE(review.findings().first().toMap().value("example").toString(), "I’ve been working");
        QVERIFY(drafts.body().contains("I have been working"));
        QVERIFY(drafts.save());
    }

    void liveCodexReviewAndRevision()
    {
        if (qEnvironmentVariableIsEmpty("DRAFTROOM_LIVE_CODEX"))
            QSKIP("Set DRAFTROOM_LIVE_CODEX to run two reviews with the signed-in Codex CLI.");

        QTemporaryDir directory;
        Drafts drafts(directory.path());
        drafts.setTitle("Learning to run");
        drafts.setBody("I am working on this since Monday. Yesterday I go to the park. I enjoyed the quiet.");
        Review review(drafts);
        review.start(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!review.busy(), 90000);
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QVERIFY(!review.findings().isEmpty());

        drafts.setBody("I have been working on this since Monday. Yesterday I went to the park. I enjoyed the quiet.");
        review.start(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!review.busy(), 90000);
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QVERIFY(!review.progress().isEmpty());
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && QByteArray(argv[1]) == "-a") {
        QFile input;
        if (!input.open(stdin, QIODevice::ReadOnly))
            return 1;
        const auto prompt = input.readAll();
        const auto data = QJsonDocument::fromJson(prompt.sliced(prompt.lastIndexOf('\n', -2) + 1)).object();
        if (data.value("scope").toString() != "selection" || data.value("passages").toArray().size() != 1)
            return 1;
        const QJsonObject sample{{"line", 1}, {"category", "grammar"}, {"excerpt", "I’m working"},
                                 {"explanation", "The action started on Monday and continues now."},
                                 {"hint", "Try the present perfect continuous to connect those two times."},
                                 {"example", "I’ve been working"}};
        auto unmatched = sample;
        unmatched.insert("excerpt", "This quotation is absent.");
        QJsonArray findings{sample};
        if (qEnvironmentVariableIsEmpty("DRAFTROOM_SCREENSHOT"))
            findings.append(unmatched);
        const QJsonObject response{{"assessment", "The sequence is easy to follow. Check the tense when you describe a habit that started in the past."},
                                   {"progress", ""}, {"findings", findings}};
        for (int i = 1; i + 1 < argc; ++i) {
            if (QByteArray(argv[i]) == "--output-last-message") {
                QFile output(QString::fromLocal8Bit(argv[i + 1]));
                const auto json = QJsonDocument(response).toJson();
                return output.open(QIODevice::WriteOnly) && output.write(json) == json.size() ? 0 : 1;
            }
        }
        return 1;
    }

    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");
    DraftroomTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "drafts-test.moc"
