#include "drafts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QUuid>

Drafts::Drafts(const QString &directory, QObject *parent)
    : QObject(parent), m_directory(directory), m_lock(m_directory.filePath("draftroom.lock"))
{
    m_autosave.setSingleShot(true);
    m_autosave.setInterval(350);
    connect(&m_autosave, &QTimer::timeout, this, &Drafts::save);

    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        m_error = tr("Could not create the draft library.");
    } else if (!m_lock.tryLock()) {
        m_error = m_lock.error() == QLockFile::LockFailedError
            ? tr("Draftroom is already open for this library.")
            : tr("Could not lock the draft library.");
    } else if (!load()) {
        m_error = tr("Could not read the draft library at %1.").arg(m_directory.absolutePath());
    } else {
        m_editable = true;
    }

    if (m_drafts.isEmpty())
        m_drafts.append({QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, {}, {}});
}

bool Drafts::load()
{
    QFile file(m_directory.filePath("drafts.json"));
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const auto root = QJsonDocument::fromJson(file.readAll()).object();
    const auto rows = root.value("drafts").toArray();
    const int active = root.value("active").toInt(-1);
    if (root.value("version").toInt() != 1 || active < 0 || active >= rows.size())
        return false;

    QVector<Draft> loaded;
    for (const auto &row : rows) {
        const auto item = row.toObject();
        const auto id = item.value("id").toString();
        if (QUuid(id).isNull() || !item.value("title").isString() || !item.value("body").isString())
            return false;
        loaded.append({id, item.value("title").toString(), item.value("body").toString(),
                       item.value("review").toObject(), item.value("audio").toObject()});
    }
    m_drafts = std::move(loaded);
    m_active = active;
    return true;
}

QStringList Drafts::titles() const
{
    QStringList result;
    for (const auto &draft : m_drafts)
        result.append(draft.title.trimmed().isEmpty() ? tr("Untitled draft") : draft.title);
    return result;
}

void Drafts::setTitle(const QString &title)
{
    if (!m_editable || title == current().title)
        return;
    current().title = title;
    markDirty();
    emit titlesChanged();
}

void Drafts::setBody(const QString &body)
{
    if (!m_editable || body == current().body)
        return;
    current().body = body;
    markDirty();
    emit bodyChanged();
}

void Drafts::setReview(int index, const QJsonObject &review)
{
    m_drafts[index].review = review;
    markDirty();
}

QString Drafts::audioPath() const
{
    const auto name = current().audio.value("file").toString();
    if (name.isEmpty() || name == "." || name == ".." || QFileInfo(name).fileName() != name)
        return {};
    return m_directory.filePath("audio/" + name);
}

QString Drafts::attachAudio(const QString &source)
{
    const QFileInfo original(source);
    if (!m_editable || !original.isFile() || original.size() == 0)
        return tr("Choose a nonempty audio file.");
    const auto mime = QMimeDatabase().mimeTypeForFile(original).name();
    if (!mime.startsWith("audio/") && mime != "application/ogg")
        return tr("Choose an audio file such as MP3, M4A, or WAV.");

    if (!m_directory.mkpath("audio"))
        return tr("Could not create the audio folder.");
    const QString fileName = QUuid::createUuid().toString(QUuid::WithoutBraces)
        + (original.suffix().isEmpty() ? QString() : "." + original.suffix());
    const QString copy = m_directory.filePath("audio/" + fileName);
    QFile file(source);
    if (!file.copy(copy))
        return tr("Could not copy the recording. %1").arg(file.errorString());

    const auto oldAudio = current().audio;
    const auto oldPath = audioPath();
    current().audio = {{"file", fileName}, {"name", original.fileName()}};
    markDirty();
    if (!save()) {
        current().audio = oldAudio;
        QFile::remove(copy);
        return tr("Could not save the recording with this draft.");
    }
    if (!oldPath.isEmpty())
        QFile::remove(oldPath);
    emit audioChanged();
    return {};
}

bool Drafts::openDraft(int index)
{
    if (!m_editable || index < 0 || index >= m_drafts.size() || !save())
        return false;
    if (index != m_active) {
        m_active = index;
        markDirty();
        emit activeChanged();
    }
    return true;
}

void Drafts::newDraft()
{
    if (!m_editable || !save())
        return;
    m_drafts.append({QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, {}, {}});
    m_active = m_drafts.size() - 1;
    markDirty();
    emit titlesChanged();
    emit activeChanged();
}

void Drafts::markDirty()
{
    m_autosave.start();
    if (!m_dirty) {
        m_dirty = true;
        emit saveStatusChanged();
    }
}

bool Drafts::save()
{
    if (!m_dirty)
        return true;
    m_autosave.stop();

    QJsonArray rows;
    for (const auto &draft : m_drafts) {
        rows.append(QJsonObject{{"id", draft.id}, {"title", draft.title}, {"body", draft.body},
                                {"review", draft.review}, {"audio", draft.audio}});
    }
    const QJsonObject root{{"version", 1}, {"active", m_active}, {"drafts", rows}};
    const auto data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    QSaveFile file(m_directory.filePath("drafts.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        m_error = tr("Could not save your draft. %1").arg(file.errorString());
        emit saveStatusChanged();
        return false;
    }

    m_error.clear();
    m_dirty = false;
    emit saveStatusChanged();
    return true;
}
