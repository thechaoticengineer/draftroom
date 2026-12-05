#pragma once

#include <QDir>
#include <QJsonObject>
#include <QLockFile>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVector>

class Drafts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList titles READ titles NOTIFY titlesChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY activeChanged)
    Q_PROPERTY(QString title READ title NOTIFY activeChanged)
    Q_PROPERTY(QString body READ body NOTIFY activeChanged)
    Q_PROPERTY(bool editable READ editable CONSTANT)
    Q_PROPERTY(bool dirty READ dirty NOTIFY saveStatusChanged)
    Q_PROPERTY(QString error READ error NOTIFY saveStatusChanged)

public:
    explicit Drafts(const QString &directory, QObject *parent = nullptr);

    QStringList titles() const;
    int activeIndex() const { return m_active; }
    QString title() const { return current().title; }
    QString body() const { return current().body; }
    bool editable() const { return m_editable; }
    bool dirty() const { return m_dirty; }
    QString error() const { return m_error; }
    QJsonObject review() const { return current().review; }
    void setReview(int index, const QJsonObject &review);
    QString audioName() const { return current().audio.value("name").toString(); }
    QString audioPath() const;
    QString attachAudio(const QString &source);

    Q_INVOKABLE void setTitle(const QString &title);
    Q_INVOKABLE void setBody(const QString &body);
    Q_INVOKABLE bool openDraft(int index);
    Q_INVOKABLE void newDraft();
    Q_INVOKABLE bool save();

signals:
    void titlesChanged();
    void activeChanged();
    void bodyChanged();
    void audioChanged();
    void saveStatusChanged();

private:
    struct Draft {
        QString id;
        QString title;
        QString body;
        QJsonObject review;
        QJsonObject audio;
    };

    const Draft &current() const { return m_drafts.at(m_active); }
    Draft &current() { return m_drafts[m_active]; }
    bool load();
    void markDirty();

    QDir m_directory;
    QLockFile m_lock;
    QTimer m_autosave;
    QVector<Draft> m_drafts;
    int m_active = 0;
    bool m_editable = false;
    bool m_dirty = false;
    QString m_error;
};
