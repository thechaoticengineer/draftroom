#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QtTest>

#include "draftdocument.h"
#include "drafts.h"
#include "publishing.h"
#include "review.h"
#include "theme.h"

namespace {
const QString portalPath = "/org/freedesktop/portal/desktop";

class TestFileChooser : public QDBusVirtualObject
{
public:
    QString source;
    QString destination;
    QString currentName;

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.interface() != "org.freedesktop.portal.FileChooser" || message.arguments().size() != 3)
            return false;
        const auto options = qdbus_cast<QVariantMap>(message.arguments().at(2));
        const QString sender = message.service().mid(1).replace('.', '_');
        const auto request = portalPath + "/request/" + sender + '/' + options.value("handle_token").toString();
        const bool saving = message.member() == "SaveFile";
        if (saving)
            currentName = options.value("current_name").toString();

        connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(request))));
        auto response = QDBusMessage::createTargetedSignal(message.service(), request,
            "org.freedesktop.portal.Request", "Response");
        const QString path = saving ? destination : source;
        response << uint(0) << QVariantMap{{"uris", QStringList{QUrl::fromLocalFile(path).toString()}}};
        return connection.send(response);
    }
};
}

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

    void countsDraftBodiesAndTracksOnlySavedWriting()
    {
        QTemporaryDir directory;
        const QString body = QString::fromUtf8("One cafe\u0301.\nTwo 🙂");
        QFile library(directory.filePath("drafts.json"));
        QVERIFY(library.open(QIODevice::WriteOnly));
        const QJsonObject draft{{"id", "3e8b7187-0544-4a46-9e90-d42631928bf7"},
                                {"title", "An old draft"}, {"body", body}};
        const QJsonObject root{{"version", 1}, {"active", 0}, {"drafts", QJsonArray{draft}}};
        QVERIFY(library.write(QJsonDocument(root).toJson()) > 0);
        library.close();

        {
            Drafts drafts(directory.path());
            QVERIFY(drafts.editable());
            QCOMPARE(drafts.wordCount(), 3);
            QCOMPARE(drafts.characterCount(), 15);
            QCOMPARE(drafts.writingActivity().value("writingDays").toInt(), 0);

            drafts.setTitle("Edited title");
            drafts.setBody("A temporary edit");
            drafts.setBody(body);
            QVERIFY(drafts.save());
            drafts.newDraft();
            QCOMPARE(drafts.wordCount(), 0);
            QCOMPARE(drafts.characterCount(), 0);
            QVERIFY(drafts.save());
            QCOMPARE(drafts.writingActivity().value("writingDays").toInt(), 0);

            drafts.setBody("Done!");
            QCOMPARE(drafts.wordCount(), 1);
            QCOMPARE(drafts.characterCount(), 5);
            QCOMPARE(drafts.writingActivity().value("writingDays").toInt(), 0);
            QVERIFY(drafts.openDraft(0));
            QCOMPARE(drafts.wordCount(), 3);
            QCOMPARE(drafts.characterCount(), 15);
            drafts.setBody(body + "!");
            QVERIFY(drafts.save());
        }

        Drafts reopened(directory.path());
        const auto activity = reopened.writingActivity();
        QCOMPARE(activity.value("drafts").toInt(), 2);
        QCOMPARE(activity.value("words").toInt(), 4);
        QCOMPARE(activity.value("characters").toInt(), 21);
        QCOMPARE(activity.value("writingDays").toInt(), 1);
        QCOMPARE(activity.value("currentStreak").toInt(), 1);
        QCOMPARE(activity.value("longestStreak").toInt(), 1);
    }

    void tracksStreaksAndUpdatesActivityAfterASuccessfulSave()
    {
        QTemporaryDir directory;
        const auto today = QDate::currentDate();
        auto date = [today](int offset) { return today.addDays(offset).toString(Qt::ISODate); };
        const QJsonArray days{date(-6), date(-5), date(-4), date(-2), date(-1)};
        const QJsonObject draft{{"id", "12984a00-4dfa-4ab8-9bbc-7aa487a0be7a"}, {"title", ""}, {"body", "Old"}};
        const QJsonObject root{{"version", 1}, {"active", 0}, {"drafts", QJsonArray{draft}}, {"writingDays", days}};
        QFile library(directory.filePath("drafts.json"));
        QVERIFY(library.open(QIODevice::WriteOnly));
        QVERIFY(library.write(QJsonDocument(root).toJson()) > 0);
        library.close();

        Drafts drafts(directory.path());
        QVERIFY(drafts.editable());
        const auto activity = drafts.writingActivity();
        QCOMPARE(activity.value("writingDays").toInt(), 5);
        QCOMPARE(activity.value("currentStreak").toInt(), 2);
        QCOMPARE(activity.value("longestStreak").toInt(), 3);
        const auto calendar = activity.value("days").toList();
        const int todayIndex = calendar.size() - (8 - today.dayOfWeek());
        QVERIFY(!calendar.at(todayIndex).toMap().value("active").toBool());
        QVERIFY(calendar.at(todayIndex - 1).toMap().value("active").toBool());
        QVERIFY(!calendar.at(todayIndex - 3).toMap().value("active").toBool());

        QVERIFY(library.rename(directory.filePath("backup.json")));
        QVERIFY(QDir(directory.path()).mkdir("drafts.json"));
        drafts.setBody("");
        QVERIFY(!drafts.save());
        QCOMPARE(drafts.writingActivity().value("writingDays").toInt(), 5);
        QVERIFY(QDir(directory.path()).rmdir("drafts.json"));
        QVERIFY(library.rename(directory.filePath("drafts.json")));
        QVERIFY(drafts.save());
        const auto saved = drafts.writingActivity();
        QCOMPARE(saved.value("writingDays").toInt(), 6);
        QCOMPARE(saved.value("currentStreak").toInt(), 3);
        QCOMPARE(saved.value("longestStreak").toInt(), 3);
        QVERIFY(saved.value("days").toList().at(todayIndex).toMap().value("active").toBool());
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

    void showsLiveDraftCountsAndWritingActivity()
    {
        QTemporaryDir directory;
        Drafts drafts(directory.path());
        DraftDocument editorDocument;
        Review review(drafts, editorDocument, QCoreApplication::applicationFilePath());
        Publishing publishing(drafts);
        Theme theme;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("drafts", &drafts);
        engine.rootContext()->setContextProperty("editorDocument", &editorDocument);
        engine.rootContext()->setContextProperty("review", &review);
        engine.rootContext()->setContextProperty("publishing", &publishing);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(820, 500);
        auto *editor = window->findChild<QQuickItem *>("editor");
        auto *counts = window->findChild<QQuickItem *>("draftTextCounts");
        auto *button = window->findChild<QObject *>("activityButton");
        auto *dialog = window->findChild<QObject *>("writingActivity");
        auto *calendar = window->findChild<QQuickItem *>("writingCalendar");
        QVERIFY(editor && counts && button && dialog && calendar);
        QCOMPARE(counts->property("text").toString(), "0 words · 0 characters");
        QVERIFY(editor->setProperty("text", "Hello world"));
        QCOMPARE(counts->property("text").toString(), "2 words · 11 characters");

        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->property("activity").value<QVariantMap>().value("words").toInt(), 2);
        QVERIFY(drafts.save());
        QCOMPARE(dialog->property("activity").value<QVariantMap>().value("writingDays").toInt(), 1);
        QTRY_VERIFY(calendar->childrenRect().width() > 0);
        QVERIFY(calendar->childrenRect().width() <= calendar->width() + 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        drafts.newDraft();
        QCOMPARE(counts->property("text").toString(), "0 words · 0 characters");
    }

    void reviewsASelectionAndRevealsAnExampleOnRequest()
    {
        QTemporaryDir directory;
        const QString excerpt = QString::fromUtf8("I’m working");
        const QString line = excerpt + " on this since Monday.";
        const QString opening = QString::fromUtf8("On Monday, I took the long way home. 🚲\n\n");
        const QString closing = "\n\nIt was easier to start once I knew where the story would go.";
        Drafts drafts(directory.path());
        drafts.setTitle("A habit worth keeping");
        drafts.setBody(opening + line + closing);
        drafts.setReview(0, {{"assessment", "The opening is clear."}});
        DraftDocument editorDocument;
        Review review(drafts, editorDocument, QCoreApplication::applicationFilePath());
        Publishing publishing(drafts);
        Theme theme;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("drafts", &drafts);
        engine.rootContext()->setContextProperty("editorDocument", &editorDocument);
        engine.rootContext()->setContextProperty("review", &review);
        engine.rootContext()->setContextProperty("publishing", &publishing);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *editor = window->findChild<QQuickItem *>("editor");
        auto *button = window->findChild<QObject *>("reviewButton");
        auto *scope = window->findChild<QObject *>("reviewScope");
        QVERIFY(editor);
        QVERIFY(button);
        QVERIFY(scope);
        QCOMPARE(review.score(), 0);
        QCOMPARE(scope->property("text").toString(), "Full draft");
        drafts.setReview(0, {{"assessment", "The opening is clear."}, {"score", 7}});
        review.loadDraft();
        QCOMPARE(review.score(), 70);
        QCOMPARE(scope->property("text").toString(), "Overall score 70/100");
        const int start = opening.size();
        QVERIFY(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, start), Q_ARG(int, start + line.size())));
        QCOMPARE(button->property("text").toString(), "Review selection");
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(!review.busy());
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QCOMPARE(drafts.body(), opening + line + closing);
        QVERIFY(review.selectionReview());
        QCOMPARE(review.score(), 74);
        QCOMPARE(scope->property("text").toString(), "Selection score 74/100");
        QCOMPARE(review.findings().size(), 1);
        QCOMPARE(review.findingAt(start + 2), 0);
        QCOMPARE(review.findingStart(0), start);

        auto *document = editor->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        const auto formats = document->findBlock(start).layout()->formats();
        QVERIFY(std::any_of(formats.cbegin(), formats.cend(), [&excerpt](const auto &format) {
            return format.start == 0 && format.length == excerpt.size() && format.format.fontUnderline();
        }));
        editorDocument.findText("working", start);
        const auto overlappingFormats = document->findBlock(start).layout()->formats();
        QVERIFY(std::any_of(overlappingFormats.cbegin(), overlappingFormats.cend(), [&excerpt](const auto &format) {
            return format.start == excerpt.indexOf("working") && format.length == 7
                && format.format.fontUnderline() && format.format.background().style() != Qt::NoBrush;
        }));
        editorDocument.findText({}, 0);
        QVERIFY(review.findings().first().toMap().value("example").toString().isEmpty());
        const auto findExampleButton = [window]() -> QQuickItem * {
            QList<QQuickItem *> items{window->contentItem()};
            while (!items.isEmpty()) {
                auto *item = items.takeLast();
                if (item->objectName() == "showExampleButton")
                    return item;
                items.append(item->childItems());
            }
            return nullptr;
        };
        auto *showExample = findExampleButton();
        QVERIFY(showExample);
        QVERIFY(showExample->isVisible() && showExample->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(showExample, "clicked"));
        QCOMPARE(review.findings().first().toMap().value("example").toString(), "I’ve been working");
        QCOMPARE(drafts.body(), opening + line + closing);
        QCOMPARE(review.findingStart(0), start);

        QVERIFY(drafts.save());
        review.loadDraft();
        QVERIFY(review.findings().first().toMap().value("example").toString().isEmpty());
        showExample = findExampleButton();
        QVERIFY(showExample && showExample->isVisible() && showExample->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(showExample, "clicked"));
        QCOMPARE(review.findings().first().toMap().value("example").toString(), "I’ve been working");

        QVERIFY(QMetaObject::invokeMethod(editor, "deselect"));
        QVERIFY(window->setProperty("reviewOpen", false));
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto *tooltip = window->findChild<QObject *>("findingTooltip");
        QVERIFY(tooltip);
        QRectF caret;
        QVERIFY(QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, caret),
                                          Q_ARG(int, start + 5)));
        const auto underlined = editor->mapToScene(QPointF(caret.x() + 2, caret.center().y())).toPoint();
        QTest::mouseMove(window, underlined);
        QTRY_VERIFY(tooltip->property("opened").toBool());
        auto *explanation = window->findChild<QObject *>("hoverExplanation");
        auto *hint = window->findChild<QObject *>("hoverHint");
        QVERIFY(explanation && hint);
        QCOMPARE(explanation->property("text").toString(), "The action started on Monday and continues now.");
        QCOMPARE(hint->property("text").toString(), "Try the present perfect continuous to connect those two times.");

        const auto screenshot = qEnvironmentVariable("DRAFTROOM_SCREENSHOT");
        if (!screenshot.isEmpty()) {
            QVERIFY(drafts.save());
            QTRY_VERIFY(window->isExposed());
            QTRY_VERIFY(window->grabWindow().save(screenshot));
        }

        const auto blank = editor->mapToScene(QPointF(editor->width() - 44, caret.center().y())).toPoint();
        QTest::mouseMove(window, blank);
        QTRY_VERIFY(!tooltip->property("opened").toBool());

        QTextCursor edit(document);
        edit.setPosition(0);
        const QString prefix = QString("First draft.\n").repeated(40);
        edit.insertText(prefix);
        const int shifted = start + prefix.size();
        QTRY_COMPARE(review.findingStart(0), shifted);
        auto *scrollView = window->findChild<QObject *>("editorScroll");
        QVERIFY(scrollView);
        auto *viewport = scrollView->property("contentItem").value<QObject *>();
        QVERIFY(viewport);
        QTRY_VERIFY(viewport->property("contentHeight").toDouble() > viewport->property("height").toDouble());
        const auto scrollEnd = viewport->property("contentHeight").toDouble() - viewport->property("height").toDouble();
        QVERIFY(viewport->setProperty("contentY", scrollEnd));
        QVERIFY(QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, caret),
                                          Q_ARG(int, shifted + 5)));
        QTest::mouseMove(window, editor->mapToScene(QPointF(caret.x() + 2, caret.center().y())).toPoint());
        QTRY_VERIFY(tooltip->property("opened").toBool());

        edit.setPosition(shifted);
        edit.setPosition(shifted + excerpt.size(), QTextCursor::KeepAnchor);
        edit.insertText("I have been working");
        QTRY_COMPARE(review.findingStart(0), -1);
        QTRY_VERIFY(!review.findings().first().toMap().value("located").toBool());
        QTRY_VERIFY(!tooltip->property("opened").toBool());
        QCOMPARE(review.findings().first().toMap().value("example").toString(), "I’ve been working");
        QVERIFY(drafts.body().contains("I have been working"));
        QVERIFY(drafts.save());
    }

    void findsAndReplacesTextUsingTheEditorShortcuts()
    {
        QTemporaryDir directory;
        Drafts drafts(directory.path());
        const QString body = QString::fromUtf8("I took my bicycle out. 🚲 It was a quiet morning.\n")
            + QString("I kept going for another block.\n").repeated(60)
            + "QUIET evenings remind me to slow down.\nI let the quiet settle.";
        drafts.setTitle("A quiet day");
        drafts.setBody(body);
        DraftDocument editorDocument;
        Review review(drafts, editorDocument);
        Publishing publishing(drafts);
        Theme theme;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("drafts", &drafts);
        engine.rootContext()->setContextProperty("editorDocument", &editorDocument);
        engine.rootContext()->setContextProperty("review", &review);
        engine.rootContext()->setContextProperty("publishing", &publishing);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *editor = window->findChild<QObject *>("editor");
        auto *field = window->findChild<QObject *>("findField");
        auto *replacement = window->findChild<QObject *>("replaceField");
        auto *replaceAll = window->findChild<QObject *>("replaceAllButton");
        auto *count = window->findChild<QObject *>("findCount");
        auto *scrollView = window->findChild<QObject *>("editorScroll");
        QVERIFY(editor && field && replacement && replaceAll && count && scrollView);
        auto *viewport = scrollView->property("contentItem").value<QObject *>();
        QVERIFY(viewport);
        QVERIFY(editor->setProperty("cursorPosition", 0));
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(field->property("activeFocus").toBool());
        for (const auto key : {Qt::Key_Q, Qt::Key_U, Qt::Key_I, Qt::Key_E, Qt::Key_T})
            QTest::keyClick(window, key);
        QCOMPARE(count->property("text").toString(), "1 of 3");
        QCOMPARE(editorDocument.matchPosition(), body.indexOf("quiet"));

        QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(count->property("text").toString(), "3 of 3");
        QCOMPARE(editorDocument.matchPosition(), body.lastIndexOf("quiet"));
        QTRY_VERIFY(viewport->property("contentY").toDouble() > 0);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(count->property("text").toString(), "1 of 3");
        QTRY_COMPARE(viewport->property("contentY").toDouble(), 0.0);

        const int position = editorDocument.matchPosition();
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(editor->property("activeFocus").toBool());
        QVERIFY(!field->property("visible").toBool());
        QCOMPARE(editor->property("cursorPosition").toInt(), position);
        QCOMPARE(editorDocument.matchCount(), 0);
        QCOMPARE(drafts.body(), body);

        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Z);
        QCOMPARE(count->property("text").toString(), "No matches");
        drafts.newDraft();
        drafts.setTitle("Lemon zest");
        QCOMPARE(editorDocument.matchCount(), 0);
        auto *document = editor->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        QTextCursor edit(document);
        const QString original = "A zest for reading.\nMore zest for tea.\nTry ZEST today.";
        edit.insertText(original);
        QTRY_COMPARE(count->property("text").toString(), "1 of 3");

        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(editor->property("activeFocus").toBool());
        QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(replacement->property("activeFocus").toBool());
        QVERIFY(field->setProperty("text", "zest"));
        QVERIFY(replacement->setProperty("text", "spark"));

        const auto screenshot = qEnvironmentVariable("DRAFTROOM_SCREENSHOT");
        if (!screenshot.isEmpty())
            QTRY_VERIFY(window->grabWindow().save(screenshot));

        QTest::keyClick(window, Qt::Key_Return);
        const QString oneReplaced = "A spark for reading.\nMore zest for tea.\nTry ZEST today.";
        QCOMPARE(drafts.body(), oneReplaced);
        QCOMPARE(editorDocument.matchPosition(), oneReplaced.indexOf("zest"));
        QTRY_VERIFY(editor->property("activeFocus").toBool());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(drafts.body(), original);

        QVERIFY(replacement->setProperty("text", "ZEST!"));
        QVERIFY(QMetaObject::invokeMethod(replaceAll, "clicked"));
        QCOMPARE(drafts.body(), "A ZEST! for reading.\nMore ZEST! for tea.\nTry ZEST! today.");
        QCOMPARE(drafts.title(), "Lemon zest");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(drafts.body(), original);

        QVERIFY(replacement->setProperty("text", ""));
        QVERIFY(QMetaObject::invokeMethod(replaceAll, "clicked"));
        QCOMPARE(drafts.body(), "A  for reading.\nMore  for tea.\nTry  today.");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(drafts.body(), original);
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(field->property("activeFocus").toBool());
        QVERIFY(!replacement->property("visible").toBool());
    }

    void attachesAndExportsTheAuthorsRecording()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        TestFileChooser chooser;
        chooser.source = directory.filePath("My recording.wav");
        chooser.destination = directory.filePath("Saved recording.wav");
        const auto wave = QByteArray::fromHex("524946462600000057415645666d74201000000001000100"
                                              "401f0000803e00000200100064617461020000000000");
        QFile source(chooser.source);
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write(wave), wave.size());
        source.close();

        auto connection = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"),
                                                        "draftroom-test-portal");
        QVERIFY(connection.registerService("org.freedesktop.portal.Desktop"));
        QVERIFY(connection.registerVirtualObject(portalPath, &chooser));
        const auto library = directory.filePath("library");
        {
            Drafts drafts(library);
            Publishing publishing(drafts);
            drafts.setBody("My own words.");
            publishing.copyBody();
            QCOMPARE(QGuiApplication::clipboard()->text(), drafts.body());

            publishing.attachAudio();
            QTRY_VERIFY(!publishing.busy());
            QVERIFY2(!drafts.audioPath().isEmpty(), qPrintable(publishing.status()));
            QVERIFY(drafts.audioPath() != chooser.source);
            QCOMPARE(publishing.audioName(), "My recording.wav");
            publishing.saveAudio();
            QTRY_VERIFY(!publishing.busy());
            QCOMPARE(chooser.currentName, "My recording.wav");
            QCOMPARE(publishing.status(), "Recording saved.");

            QFile exported(chooser.destination);
            QVERIFY(exported.open(QIODevice::ReadOnly));
            QCOMPARE(exported.readAll(), wave);
            QVERIFY(source.open(QIODevice::ReadOnly));
            QCOMPARE(source.readAll(), wave);
            drafts.newDraft();
            QVERIFY(drafts.audioPath().isEmpty());
            QVERIFY(drafts.openDraft(0));
            QVERIFY(drafts.save());
        }
        Drafts reopened(library);
        QCOMPARE(reopened.audioName(), "My recording.wav");
        QVERIFY(QFile::exists(reopened.audioPath()));
        connection.unregisterObject(portalPath);
        QDBusConnection::disconnectFromBus("draftroom-test-portal");
    }

    void liveCodexReviewAndRevision()
    {
        if (qEnvironmentVariableIsEmpty("DRAFTROOM_LIVE_CODEX"))
            QSKIP("Set DRAFTROOM_LIVE_CODEX to run two reviews with the signed-in Codex CLI.");

        QTemporaryDir directory;
        Drafts drafts(directory.path());
        drafts.setTitle("Learning to run");
        drafts.setBody("I am working on this since Monday. Yesterday I go to the park. I enjoyed the quiet.");
        DraftDocument editorDocument;
        Review review(drafts, editorDocument);
        review.start(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!review.busy(), 90000);
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QVERIFY(review.score() >= 1 && review.score() <= 100);
        QVERIFY(!review.findings().isEmpty());

        drafts.setBody("I have been working on this since Monday. Yesterday I went to the park. I enjoyed the quiet.");
        review.start(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!review.busy(), 90000);
        QVERIFY2(!review.assessment().isEmpty(), qPrintable(review.status()));
        QVERIFY(review.score() >= 1 && review.score() <= 100);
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
        const QJsonObject response{{"score", 74},
                                   {"assessment", "The sequence is easy to follow. Check the tense when you describe a habit that started in the past."},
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
