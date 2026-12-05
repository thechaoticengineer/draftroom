#pragma once

#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTimer>
#include <QVariantList>
#include <memory>

class Drafts;
class DraftDocument;

class Review : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int score READ score NOTIFY roundChanged)
    Q_PROPERTY(QString assessment READ assessment NOTIFY roundChanged)
    Q_PROPERTY(QString progress READ progress NOTIFY roundChanged)
    Q_PROPERTY(bool selectionReview READ selectionReview NOTIFY roundChanged)
    Q_PROPERTY(QVariantList findings READ findings NOTIFY findingsChanged)

public:
    explicit Review(Drafts &drafts, DraftDocument &document, const QString &executable = {}, QObject *parent = nullptr);
    ~Review() override;

    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    int score() const;
    QString assessment() const { return m_round.value("assessment").toString(); }
    QString progress() const { return m_round.value("progress").toString(); }
    bool selectionReview() const { return m_round.value("selection").toBool(); }
    QVariantList findings() const { return m_view; }

    Q_INVOKABLE void loadDraft();
    Q_INVOKABLE void start(int begin, int end);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE int findingAt(int position) const;
    Q_INVOKABLE int findingAtPoint(qreal x, qreal y) const;
    Q_INVOKABLE int findingStart(int index) const;
    Q_INVOKABLE void reveal(int index);

signals:
    void statusChanged();
    void roundChanged();
    void findingsChanged();

private:
    struct Passage {
        int position;
        QString text;
    };
    struct Finding {
        QTextCursor cursor;
        QString excerpt;
        QString category;
        QString explanation;
        QString hint;
        QString example;
        bool revealed = false;
        bool matches() const;
    };

    void finish(int exitCode, QProcess::ExitStatus exitStatus);
    void stop(const QString &message);
    void refreshFindings();
    void setStatus(const QString &message);

    Drafts &m_drafts;
    DraftDocument &m_document;
    QString m_executable;
    QProcess m_process;
    QTimer m_timeout;
    std::unique_ptr<QTemporaryDir> m_directory;
    QByteArray m_input;
    QByteArray m_errors;
    int m_draftIndex = 0;
    QString m_body;
    QString m_text;
    bool m_selection = false;
    bool m_busy = false;
    QString m_status;
    QVector<Passage> m_passages;
    QJsonObject m_round;
    QVector<Finding> m_findings;
    QVariantList m_view;
};
