#include "drafts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QTextBoundaryFinder>
#include <QUuid>
#include <algorithm>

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
        m_drafts.append({QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, {}, {}, {}});
    m_savedBody = body();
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
        const auto body = item.value("body").toString();
        loaded.append({id, item.value("title").toString(), body,
                       item.value("review").toObject(), item.value("audio").toObject(), countText(body)});
    }
    for (const auto &entry : root.value("writingDays").toArray()) {
        const auto date = QDate::fromString(entry.toString(), Qt::ISODate);
        if (date.isValid())
            m_writingDays.insert(date);
    }
    m_drafts = std::move(loaded);
    m_active = active;
    return true;
}

Drafts::TextCounts Drafts::countText(const QString &text)
{
    TextCounts counts;
    QTextBoundaryFinder words(QTextBoundaryFinder::Word, text);
    for (; words.position() >= 0; words.toNextBoundary()) {
        if (words.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem))
            ++counts.words;
    }
    QTextBoundaryFinder characters(QTextBoundaryFinder::Grapheme, text);
    while (characters.toNextBoundary() >= 0)
        ++counts.characters;
    return counts;
}

QVariantMap Drafts::writingActivity() const
{
    qint64 words = 0;
    qint64 characters = 0;
    for (const auto &draft : m_drafts) {
        words += draft.counts.words;
        characters += draft.counts.characters;
    }

    const auto today = QDate::currentDate();
    const auto yesterday = today.addDays(-1);
    QDate lastDay;
    int currentStreak = 0;
    int longestStreak = 0;
    int streak = 0;
    for (const auto &day : m_writingDays) {
        streak = lastDay.addDays(1) == day ? streak + 1 : 1;
        longestStreak = std::max(longestStreak, streak);
        if (day == yesterday || day == today)
            currentStreak = streak;
        lastDay = day;
    }

    const auto firstDay = today.addMonths(-12).addDays(1);
    const int leadingDays = firstDay.dayOfWeek() - 1;
    const int dayCount = firstDay.daysTo(today) + 1;
    const int weekCount = (leadingDays + dayCount + 6) / 7;
    const QLocale locale;
    QVariantList days;
    QVariantList months;
    days.reserve(weekCount * 7);
    for (int index = 0; index < weekCount * 7; ++index) {
        const auto day = firstDay.addDays(index - leadingDays);
        if (day < firstDay || day > today) {
            days.append(QVariantMap{});
            continue;
        }
        days.append(QVariantMap{{"date", locale.toString(day, QLocale::LongFormat)},
                                {"active", m_writingDays.count(day) != 0}});
        if (day.day() == 1) {
            months.append(QVariantMap{{"week", index / 7},
                                      {"name", locale.standaloneMonthName(day.month(), QLocale::ShortFormat)}});
        }
    }

    return {{"drafts", m_drafts.size()}, {"words", words}, {"characters", characters},
            {"writingDays", qint64(m_writingDays.size())}, {"currentStreak", currentStreak},
            {"longestStreak", longestStreak}, {"weeks", weekCount}, {"days", days}, {"months", months}};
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
    current().counts = countText(body);
    markDirty();
    emit bodyChanged();
    emit textCountsChanged();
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
        m_savedBody = body();
        markDirty();
        emit activeChanged();
        emit textCountsChanged();
    }
    return true;
}

void Drafts::newDraft()
{
    if (!m_editable || !save())
        return;
    m_drafts.append({QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, {}, {}, {}});
    m_active = m_drafts.size() - 1;
    m_savedBody = body();
    markDirty();
    emit titlesChanged();
    emit activeChanged();
    emit textCountsChanged();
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
    const auto today = QDate::currentDate();
    const bool newWritingDay = body() != m_savedBody && m_writingDays.count(today) == 0;
    QJsonArray writingDays;
    for (const auto &day : m_writingDays)
        writingDays.append(day.toString(Qt::ISODate));
    if (newWritingDay)
        writingDays.append(today.toString(Qt::ISODate));

    const QJsonObject root{{"version", 1}, {"active", m_active}, {"drafts", rows},
                           {"writingDays", writingDays}};
    const auto data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    QSaveFile file(m_directory.filePath("drafts.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        m_error = tr("Could not save your draft. %1").arg(file.errorString());
        emit saveStatusChanged();
        return false;
    }

    m_savedBody = body();
    if (newWritingDay)
        m_writingDays.insert(today);
    m_error.clear();
    m_dirty = false;
    emit saveStatusChanged();
    if (newWritingDay)
        emit writingDaysChanged();
    return true;
}
