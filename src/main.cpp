#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStandardPaths>

#include "draftdocument.h"
#include "drafts.h"
#include "publishing.h"
#include "review.h"
#include "theme.h"

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("draftroom");
    QFile version(":/version.txt");
    if (!version.open(QIODevice::ReadOnly)) {
        qCritical("Could not read the Draftroom version.");
        return 1;
    }
    app.setApplicationVersion(QString::fromUtf8(version.readAll()).trimmed());
    app.setDesktopFileName("draftroom");
    app.setWindowIcon(QIcon::fromTheme("draftroom"));
    QQuickStyle::setStyle("Material");

    Drafts drafts(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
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
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
