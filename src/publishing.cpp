#include "publishing.h"

#include "drafts.h"

#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>

namespace {
const QString portalService = "org.freedesktop.portal.Desktop";
const QString portalPath = "/org/freedesktop/portal/desktop";
const QString requestInterface = "org.freedesktop.portal.Request";
}

Publishing::Publishing(Drafts &drafts, QObject *parent) : QObject(parent), m_drafts(drafts)
{
    connect(&m_drafts, &Drafts::audioChanged, this, &Publishing::audioChanged);
    connect(&m_drafts, &Drafts::activeChanged, this, [this] {
        emit audioChanged();
        setStatus({});
    });
}

QString Publishing::audioName() const
{
    return m_drafts.audioName();
}

void Publishing::attachAudio()
{
    if (m_drafts.editable())
        chooseFile(false);
}

void Publishing::saveAudio()
{
    if (!m_drafts.audioPath().isEmpty())
        chooseFile(true);
}

void Publishing::playAudio()
{
    const QString path = m_drafts.audioPath();
    if (path.isEmpty() || !QFile::exists(path))
        setStatus(tr("The attached recording could not be found."));
    else if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        setStatus(tr("Could not open the recording in your audio player."));
    else
        setStatus({});
}

void Publishing::copyBody()
{
    if (m_drafts.body().isEmpty())
        return;
    QGuiApplication::clipboard()->setText(m_drafts.body());
    setStatus(tr("Draft text copied."));
}

void Publishing::chooseFile(bool exportAudio)
{
    if (busy())
        return;
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setStatus(tr("The desktop file chooser is unavailable."));
        return;
    }

    const QString token = "draftroom_" + QUuid::createUuid().toString(QUuid::Id128);
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    const QString expected = portalPath + "/request/" + sender + '/' + token;
    if (!connectResponse(expected)) {
        setStatus(tr("Could not open the desktop file chooser."));
        return;
    }
    m_targetDraft = m_drafts.activeIndex();
    m_exportAudio = exportAudio;
    setStatus({});

    QVariantMap options{{"handle_token", token}, {"modal", true}};
    if (exportAudio)
        options.insert("current_name", audioName());
    auto message = QDBusMessage::createMethodCall(portalService, portalPath,
        "org.freedesktop.portal.FileChooser", exportAudio ? "SaveFile" : "OpenFile");
    message << QString() << (exportAudio ? tr("Save recording") : tr("Choose your recording")) << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, expected](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QDBusObjectPath> reply = *call;
        call->deleteLater();
        if (m_request != expected)
            return;
        if (reply.isError()) {
            closeRequest();
            setStatus(tr("The desktop file chooser could not be opened."));
        } else if (reply.value().path() != expected) {
            closeRequest();
            if (!connectResponse(reply.value().path()))
                setStatus(tr("Could not connect to the desktop file chooser."));
            else
                emit statusChanged();
        }
    });
}

bool Publishing::connectResponse(const QString &path)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.connect(portalService, path, requestInterface, "Response", this, SLOT(chooserResponse(uint,QVariantMap))))
        return false;
    m_request = path;
    return true;
}

void Publishing::closeRequest()
{
    auto bus = QDBusConnection::sessionBus();
    bus.disconnect(portalService, m_request, requestInterface, "Response", this, SLOT(chooserResponse(uint,QVariantMap)));
    m_request.clear();
}

void Publishing::chooserResponse(uint result, const QVariantMap &values)
{
    closeRequest();
    if (result == 1) {
        setStatus({});
        return;
    }
    const auto urls = qdbus_cast<QStringList>(values.value("uris"));
    const auto url = urls.isEmpty() ? QUrl() : QUrl(urls.first());
    if (result != 0 || !url.isLocalFile()) {
        setStatus(tr("The file chooser did not return a local file."));
        return;
    }
    if (m_drafts.activeIndex() != m_targetDraft) {
        setStatus(tr("The active draft changed. Choose the file for this draft again."));
        return;
    }
    if (m_exportAudio)
        exportTo(url.toLocalFile());
    else
        setStatus(m_drafts.attachAudio(url.toLocalFile()));
}

void Publishing::exportTo(const QString &destination)
{
    QFile source(m_drafts.audioPath());
    QSaveFile target(destination);
    if (!source.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly)) {
        setStatus(tr("Could not save the recording to the selected location."));
        return;
    }
    while (!source.atEnd()) {
        const auto chunk = source.read(1024 * 1024);
        if (chunk.isEmpty() || target.write(chunk) != chunk.size()) {
            setStatus(tr("Could not write the complete recording."));
            return;
        }
    }
    setStatus(target.commit() ? tr("Recording saved.") : tr("Could not save the recording."));
}

void Publishing::setStatus(const QString &status)
{
    m_status = status;
    emit statusChanged();
}
