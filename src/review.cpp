#include "review.h"

#include "drafts.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <algorithm>

class ReviewHighlighter : public QSyntaxHighlighter
{
public:
    explicit ReviewHighlighter(QObject *parent) : QSyntaxHighlighter(parent) {}

    struct Mark {
        int start;
        int end;
        bool style;
    };
    QVector<Mark> marks;

protected:
    void highlightBlock(const QString &text) override
    {
        const int offset = currentBlock().position();
        for (const auto &mark : marks) {
            const int start = std::max(mark.start - offset, 0);
            const int end = std::min(mark.end - offset, int(text.size()));
            if (start >= end)
                continue;
            QTextCharFormat format;
            format.setUnderlineStyle(QTextCharFormat::SingleUnderline);
            format.setUnderlineColor(QColor(mark.style ? "#9ad2c2" : "#ffab93"));
            setFormat(start, end - start, format);
        }
    }
};

Review::Review(Drafts &drafts, const QString &executable, QObject *parent)
    : QObject(parent), m_drafts(drafts), m_executable(executable),
      m_highlighter(new ReviewHighlighter(this))
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        stop(tr("Codex did not respond in time. Try again or review a shorter selection."));
    });
    connect(&m_process, &QProcess::started, this, [this] {
        m_process.write(m_input);
        m_process.closeWriteChannel();
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        m_process.readAllStandardOutput();
    });
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_errors = (m_errors + m_process.readAllStandardError()).right(16384);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_timeout.stop();
            m_directory.reset();
            m_busy = false;
            setStatus(tr("Could not start Codex. %1").arg(m_process.errorString()));
        }
    });
    connect(&m_process, &QProcess::finished, this, &Review::finish);
    connect(&m_drafts, &Drafts::bodyChanged, this, [this] {
        QTimer::singleShot(0, this, &Review::refreshFindings);
    });
}

Review::~Review()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.disconnect(this);
        m_process.kill();
        m_process.waitForFinished();
    }
}

void Review::attach(QQuickTextDocument *document)
{
    m_highlighter->setDocument(document ? document->textDocument() : nullptr);
}

bool Review::Finding::matches() const
{
    return !cursor.isNull() && cursor.selectedText() == excerpt;
}

void Review::loadDraft()
{
    m_round = m_drafts.review();
    m_findings.clear();
    const QString before = m_round.value("body").toString();
    const QString after = m_drafts.body();
    const int common = std::min(before.size(), after.size());
    int prefix = 0;
    while (prefix < common && before.at(prefix) == after.at(prefix))
        ++prefix;
    int suffix = 0;
    while (suffix < common - prefix && before.at(before.size() - 1 - suffix) == after.at(after.size() - 1 - suffix))
        ++suffix;

    const auto issues = m_round.value("findings").toArray();
    for (const auto &value : issues) {
        const auto issue = value.toObject();
        const QString excerpt = issue.value("excerpt").toString();
        const int originalStart = issue.value("start").toInt(-1);
        if (excerpt.isEmpty() || originalStart < 0 || before.mid(originalStart, excerpt.size()) != excerpt)
            continue;

        // Only restore ranges in unchanged parts of the saved text.
        int start = -1;
        if (originalStart <= prefix && excerpt.size() <= prefix - originalStart)
            start = originalStart;
        else if (originalStart >= before.size() - suffix)
            start = originalStart + (after.size() - before.size());
        QTextCursor cursor;
        if (start >= 0 && m_highlighter->document() && after.mid(start, excerpt.size()) == excerpt) {
            cursor = QTextCursor(m_highlighter->document());
            cursor.setPosition(start);
            cursor.setPosition(start + excerpt.size(), QTextCursor::KeepAnchor);
            cursor.setKeepPositionOnInsert(true);
        }
        m_findings.append({cursor, excerpt, issue.value("category").toString(),
                           issue.value("explanation").toString(), issue.value("hint").toString(),
                           issue.value("example").toString()});
    }
    refreshFindings();
    emit roundChanged();
    if (!m_busy)
        setStatus({});
}

void Review::start(int begin, int end)
{
    if (m_busy || !m_drafts.editable() || m_process.state() != QProcess::NotRunning)
        return;

    m_body = m_drafts.body();
    const int length = m_body.size();
    begin = std::clamp(begin, 0, length);
    end = std::clamp(end, begin, length);
    m_selection = begin != end;
    if (!m_selection) {
        begin = 0;
        end = length;
    }
    m_text = m_body.mid(begin, end - begin);
    if (m_text.trimmed().isEmpty()) {
        setStatus(tr("Write or select some text to review."));
        return;
    }

    QString program = m_executable.isEmpty() ? QStandardPaths::findExecutable("codex") : m_executable;
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable("codex", {QDir::homePath() + "/.local/bin",
            QDir::homePath() + "/.local/share/mise/command-wrappers/bin"});
    }
    if (program.isEmpty()) {
        setStatus(tr("Codex CLI was not found. Install it and sign in with codex login."));
        return;
    }

    m_directory = std::make_unique<QTemporaryDir>(QDir::temp().filePath("draftroom-XXXXXX"));
    QFile schema(":/review-schema.json");
    QFile prompt(":/review-prompt.txt");
    QFile schemaCopy(m_directory->filePath("schema.json"));
    if (!m_directory->isValid() || !prompt.open(QIODevice::ReadOnly) || !schema.open(QIODevice::ReadOnly) ||
        !schemaCopy.open(QIODevice::WriteOnly)) {
        m_directory.reset();
        setStatus(tr("Could not prepare the Codex review."));
        return;
    }
    const auto schemaData = schema.readAll();
    if (schemaCopy.write(schemaData) != schemaData.size() || !schemaCopy.flush()) {
        schemaCopy.close();
        m_directory.reset();
        setStatus(tr("Could not prepare the Codex review."));
        return;
    }
    schemaCopy.close();

    QJsonArray passages;
    m_passages.clear();
    for (const auto &line : m_text.split('\n')) {
        m_passages.append({begin, line});
        if (!line.trimmed().isEmpty())
            passages.append(QJsonObject{{"line", m_passages.size()}, {"text", line}});
        begin += line.size() + 1;
    }
    const auto previous = m_drafts.review();
    QJsonObject input{{"title", m_drafts.title()}, {"scope", m_selection ? "selection" : "draft"},
                      {"passages", passages}, {"previous_text", previous.value("text").toString()},
                      {"previous_assessment", previous.value("assessment").toString()}};
    m_input = prompt.readAll() + '\n' + QJsonDocument(input).toJson(QJsonDocument::Compact) + '\n';
    m_errors.clear();
    m_draftIndex = m_drafts.activeIndex();
    m_busy = true;
    setStatus(tr("Codex is reading your %1…").arg(m_selection ? tr("selection") : tr("draft")));
    m_process.setWorkingDirectory(m_directory->path());
    m_process.start(program, {"-a", "never", "exec", "--model", "gpt-6.2-sol", "--sandbox", "read-only",
                              "--ignore-user-config", "--ephemeral", "--skip-git-repo-check", "--json",
                              "--output-schema", schemaCopy.fileName(), "--output-last-message",
                              m_directory->filePath("result.json"), "-"});
    m_timeout.start(180000);
}

void Review::finish(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_timeout.stop();
    auto directory = std::move(m_directory);
    if (!m_busy)
        return;
    m_busy = false;
    if (exitCode != 0 || exitStatus != QProcess::NormalExit) {
        const QByteArray error = (m_errors + m_process.readAllStandardError()).toLower();
        if (error.contains("not logged in") || error.contains("authentication") || error.contains("unauthorized"))
            setStatus(tr("Codex needs a valid session. Run codex login and try again."));
        else if (error.contains("rate limit") || error.contains("usage limit"))
            setStatus(tr("Codex reached a usage limit. Try again later."));
        else
            setStatus(tr("Codex could not finish this review. Check that the CLI works and try again."));
        return;
    }

    QFile file(directory->filePath("result.json"));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 262144) {
        setStatus(tr("Codex did not return a readable review."));
        return;
    }
    auto result = QJsonDocument::fromJson(file.readAll()).object();
    if (result.value("assessment").toString().trimmed().isEmpty() || !result.value("findings").isArray()) {
        setStatus(tr("Codex did not return a readable review."));
        return;
    }

    const auto received = result.value("findings").toArray();
    QJsonArray findings;
    for (const auto &value : received) {
        auto item = value.toObject();
        const QString excerpt = item.value("excerpt").toString();
        const int line = item.value("line").toInt(0);
        if (line < 1 || line > m_passages.size() || excerpt.trimmed().isEmpty())
            continue;
        const auto &passage = m_passages.at(line - 1);
        const int offset = passage.text.indexOf(excerpt);
        if (offset < 0 || passage.text.indexOf(excerpt, offset + 1) >= 0)
            continue;
        item.insert("start", passage.position + offset);
        findings.append(item);
        if (findings.size() >= 6)
            break;
    }
    result.insert("findings", findings);
    result.insert("body", m_body);
    result.insert("text", m_text);
    result.insert("selection", m_selection);
    m_drafts.setReview(m_draftIndex, result);

    if (m_draftIndex != m_drafts.activeIndex()) {
        setStatus(tr("Review saved with the draft you checked."));
        return;
    }
    loadDraft();
    if (m_body != m_drafts.body())
        setStatus(tr("The draft changed during review. Run another pass to check your revision."));
    else if (findings.size() < received.size())
        setStatus(tr("Some notes could not be matched to the draft."));
}

void Review::cancel()
{
    if (m_busy)
        stop(tr("Review canceled."));
}

void Review::stop(const QString &message)
{
    m_busy = false;
    m_timeout.stop();
    m_process.kill();
    setStatus(message);
}

int Review::findingAt(int position) const
{
    for (int i = 0; i < m_findings.size(); ++i) {
        const auto &finding = m_findings.at(i);
        if (finding.matches() && position >= finding.cursor.selectionStart() && position < finding.cursor.selectionEnd())
            return i;
    }
    return -1;
}

int Review::findingStart(int index) const
{
    if (index >= 0 && index < m_findings.size() && m_findings.at(index).matches())
        return m_findings.at(index).cursor.selectionStart();
    return -1;
}

void Review::reveal(int index)
{
    if (index >= 0 && index < m_findings.size() && !m_findings.at(index).matches()) {
        m_findings[index].revealed = true;
        refreshFindings();
    }
}

void Review::refreshFindings()
{
    QVariantList view;
    m_highlighter->marks.clear();
    for (const auto &finding : m_findings) {
        const bool matches = finding.matches();
        if (matches) {
            const bool style = finding.category == "style" || finding.category == "clarity";
            m_highlighter->marks.append({finding.cursor.selectionStart(), finding.cursor.selectionEnd(), style});
        }
        view.append(QVariantMap{{"excerpt", finding.excerpt}, {"category", finding.category},
                                {"explanation", finding.explanation}, {"hint", finding.hint},
                                {"hasExample", !finding.example.isEmpty()}, {"located", matches},
                                {"example", finding.revealed && !matches ? finding.example : QString()}});
    }
    m_highlighter->rehighlight();
    if (view != m_view) {
        m_view = view;
        emit findingsChanged();
    }
}

void Review::setStatus(const QString &message)
{
    m_status = message;
    emit statusChanged();
}
