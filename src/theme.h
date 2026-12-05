#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

class Theme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    explicit Theme(QObject *parent = nullptr);
    ~Theme() override;

    QColor accent() const { return m_accent; }
    int radius() const { return m_radius; }

signals:
    void changed();

private:
    void refreshAccent();
    void queryRounding();

    QFileSystemWatcher m_watch;
    QTimer m_refresh;
    QTimer m_roundingPoll;
    QTimer m_roundingTimeout;
    QProcess m_hyprctl;
    QString m_hyprctlPath;
    QColor m_accent{"#FFD60A"};
    int m_radius = 0;
};
