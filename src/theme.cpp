#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

Theme::Theme(QObject *parent) : QObject(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(100);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_refresh, qOverload<>(&QTimer::start));
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_refresh, qOverload<>(&QTimer::start));
    connect(&m_refresh, &QTimer::timeout, this, &Theme::refreshAccent);
    refreshAccent();

    if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return;
    m_hyprctlPath = QStandardPaths::findExecutable("hyprctl");
    if (m_hyprctlPath.isEmpty())
        return;

    m_roundingTimeout.setSingleShot(true);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_hyprctl, &QProcess::kill);
    connect(&m_hyprctl, &QProcess::errorOccurred, &m_roundingTimeout, &QTimer::stop);
    connect(&m_hyprctl, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const int radius = QJsonDocument::fromJson(m_hyprctl.readAllStandardOutput())
                               .object().value("int").toInt(-1);
        m_hyprctl.readAllStandardError();
        if (code == 0 && status == QProcess::NormalExit && radius >= 0 && radius != m_radius) {
            m_radius = radius;
            emit changed();
        }
    });
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::queryRounding);
    m_roundingPoll.start(2000);
    queryRounding();
}

Theme::~Theme()
{
    if (m_hyprctl.state() != QProcess::NotRunning) {
        m_hyprctl.kill();
        m_hyprctl.waitForFinished();
    }
}

void Theme::refreshAccent()
{
    const auto watched = m_watch.files() + m_watch.directories();
    if (!watched.isEmpty())
        m_watch.removePaths(watched);

    const QString state = qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state");
    const QString omarchy = state + "/omarchy";
    const QString theme = omarchy + "/current/theme";
    const QString colors = theme + "/colors.toml";
    // Theme changes replace the symlink, which leaves watchers on the old file.
    for (const auto &path : {state, omarchy, omarchy + "/current", theme, colors}) {
        if (QFileInfo::exists(path))
            m_watch.addPath(path);
    }

    QColor accent("#FFD60A");
    QFile file(colors);
    if (file.open(QIODevice::ReadOnly)) {
        static const QRegularExpression pattern(R"(\baccent\s*=\s*["'](#[0-9a-fA-F]{6})["'])");
        const auto found = pattern.match(QString::fromUtf8(file.readAll()));
        if (found.hasMatch())
            accent = QColor(found.captured(1));
    }
    if (accent != m_accent) {
        m_accent = accent;
        emit changed();
    }
}

void Theme::queryRounding()
{
    if (m_hyprctl.state() == QProcess::NotRunning) {
        m_hyprctl.start(m_hyprctlPath, {"-j", "getoption", "decoration:rounding"});
        m_roundingTimeout.start(800);
    }
}
