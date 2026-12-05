#pragma once

#include <QObject>
#include <QVariantMap>

class Drafts;

class Publishing : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString audioName READ audioName NOTIFY audioChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit Publishing(Drafts &drafts, QObject *parent = nullptr);

    QString audioName() const;
    bool busy() const { return !m_request.isEmpty(); }
    QString status() const { return m_status; }

    Q_INVOKABLE void attachAudio();
    Q_INVOKABLE void saveAudio();
    Q_INVOKABLE void playAudio();
    Q_INVOKABLE void copyBody();

signals:
    void audioChanged();
    void statusChanged();

private slots:
    void chooserResponse(uint result, const QVariantMap &values);

private:
    void chooseFile(bool exportAudio);
    bool connectResponse(const QString &path);
    void closeRequest();
    void exportTo(const QString &destination);
    void setStatus(const QString &status);

    Drafts &m_drafts;
    QString m_request;
    QString m_status;
    int m_targetDraft = 0;
    bool m_exportAudio = false;
};
