#pragma once

#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QVector>

class DraftDocument : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(int matchCount READ matchCount NOTIFY searchChanged)
    Q_PROPERTY(int matchNumber READ matchNumber NOTIFY searchChanged)
    Q_PROPERTY(int matchPosition READ matchPosition NOTIFY searchChanged)

public:
    struct ReviewMark {
        int start;
        int end;
        bool style;
    };

    explicit DraftDocument(QObject *parent = nullptr);

    int matchCount() const { return m_matches.size(); }
    int matchNumber() const { return m_activeMatch + 1; }
    int matchPosition() const;
    void setReviewMarks(QVector<ReviewMark> marks);

    Q_INVOKABLE void attach(QQuickTextDocument *quickDocument);
    Q_INVOKABLE void findText(const QString &query, int start);
    Q_INVOKABLE void stepMatch(int direction);
    Q_INVOKABLE int replaceMatches(const QString &replacement, bool all);

signals:
    void searchChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Match {
        int start;
        int end;
    };

    QVector<ReviewMark> m_reviewMarks;
    QString m_query;
    QVector<Match> m_matches;
    int m_activeMatch = -1;
};
