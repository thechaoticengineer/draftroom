#include "draftdocument.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <algorithm>

DraftDocument::DraftDocument(QObject *parent) : QSyntaxHighlighter(parent)
{
}

void DraftDocument::attach(QQuickTextDocument *quickDocument)
{
    setDocument(quickDocument ? quickDocument->textDocument() : nullptr);
}

int DraftDocument::matchPosition() const
{
    return m_activeMatch < 0 ? -1 : m_matches.at(m_activeMatch).start;
}

void DraftDocument::findText(const QString &query, int start)
{
    m_query = query;
    m_matches.clear();
    m_activeMatch = -1;
    if (document() && !query.isEmpty()) {
        for (auto cursor = document()->find(query); !cursor.isNull();
             cursor = document()->find(query, cursor.selectionEnd())) {
            if (m_activeMatch < 0 && cursor.selectionStart() >= start)
                m_activeMatch = m_matches.size();
            m_matches.append({cursor.selectionStart(), cursor.selectionEnd()});
        }
        if (m_activeMatch < 0 && !m_matches.isEmpty())
            m_activeMatch = 0;
    }
    rehighlight();
    emit searchChanged();
}

void DraftDocument::stepMatch(int direction)
{
    if (m_matches.isEmpty())
        return;
    const auto previous = document()->findBlock(matchPosition());
    const int count = matchCount();
    m_activeMatch = (m_activeMatch + (direction < 0 ? count - 1 : 1)) % count;
    rehighlightBlock(previous);
    if (const auto current = document()->findBlock(matchPosition()); current != previous)
        rehighlightBlock(current);
    emit searchChanged();
}

int DraftDocument::replaceMatches(const QString &replacement, bool all)
{
    const QString query = m_query;
    findText(query, matchPosition());
    if (m_matches.isEmpty())
        return -1;

    // Work backwards through the original matches so edits do not shift the remaining ranges.
    const auto matches = m_matches;
    const int first = all ? 0 : m_activeMatch;
    const int last = all ? matchCount() - 1 : m_activeMatch;
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (int index = last; index >= first; --index) {
        const auto &match = matches.at(index);
        edit.setPosition(match.start);
        edit.setPosition(match.end, QTextCursor::KeepAnchor);
        if (edit.selectedText() == replacement)
            continue;
        if (replacement.isEmpty())
            edit.removeSelectedText();
        else
            edit.insertText(replacement);
    }
    edit.endEditBlock();

    const int position = edit.position();
    findText(query, position);
    return position;
}

void DraftDocument::setReviewMarks(QVector<ReviewMark> marks)
{
    m_reviewMarks = std::move(marks);
    rehighlight();
}

void DraftDocument::highlightBlock(const QString &text)
{
    const int offset = currentBlock().position();
    const int blockEnd = offset + text.size();
    for (const auto &mark : m_reviewMarks) {
        const int start = std::max(mark.start, offset);
        const int end = std::min(mark.end, blockEnd);
        if (start >= end)
            continue;
        QTextCharFormat underline;
        underline.setUnderlineStyle(QTextCharFormat::SingleUnderline);
        underline.setUnderlineColor(QColor(mark.style ? "#9ad2c2" : "#ffab93"));
        setFormat(start - offset, end - start, underline);
    }

    const auto first = std::lower_bound(m_matches.cbegin(), m_matches.cend(), offset,
        [](const Match &match, int position) { return match.start < position; });
    for (auto match = first; match != m_matches.cend() && match->start < blockEnd; ++match) {
        const bool active = match->start == matchPosition();
        const QColor background(active ? "#4f6b92" : "#304256");
        // Merge with the existing format so Codex underlines stay visible on matching text.
        for (int position = match->start - offset; position < std::min(match->end, blockEnd) - offset; ++position) {
            auto merged = format(position);
            merged.setBackground(background);
            setFormat(position, 1, merged);
        }
    }
}
