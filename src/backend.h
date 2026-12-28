#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantMap>

#include <functional>

// Installs the backed-up Omarchy topbar plugins from the embedded archive and
// puts them back on the bar. All disk and process work happens on worker
// QProcesses, never with a blocking wait on the GUI thread.
class Backend : public QObject {
    Q_OBJECT
    // id -> { "installed": bool, "onBar": bool, "wanted": bool }
    Q_PROPERTY(QVariantMap pluginState READ pluginState NOTIFY pluginsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QStringList log READ log NOTIFY logChanged)
    Q_PROPERTY(QStringList missingPackages READ missingPackages NOTIFY dependenciesChanged)
    Q_PROPERTY(QString shellStatus READ shellStatus NOTIFY dependenciesChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    // Tests pass temp directories and fake commands, so nothing touches the
    // user's real plugins, shell config, or running shell.
    Backend(const QString &pluginsDir, const QString &shellJson, const QString &backupRoot, const QString &binDirectory,
            QObject *parent = nullptr);
    ~Backend() override;

    QVariantMap pluginState() const { return m_state; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QStringList log() const { return m_log; }
    QStringList missingPackages() const { return m_missingPackages; }
    QString shellStatus() const { return m_shellStatus; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install();
    Q_INVOKABLE void installPackages();

signals:
    void pluginsChanged();
    void busyChanged();
    void statusChanged();
    void logChanged();
    void dependenciesChanged();
    void finished(bool ok);

private:
    using Done = std::function<void(int exitCode, QProcess::ExitStatus status, const QByteArray &output)>;

    void setBusy(bool busy);
    void setStatus(const QString &status);
    void appendLog(const QString &line);
    QString command(const QString &name) const;
    bool shellLive() const;
    void checkDependencies();
    QStringList barEntries() const;
    void startExtract();
    void copyPlugins();
    void startNextEnable();
    void updateShellJson();
    void startValidate();
    void finish(bool ok, const QString &message);
    void run(const QString &program, const QStringList &arguments, Done done);

    QString m_pluginsDir;
    QString m_shellJson;
    QString m_backupRoot;
    QString m_binDirectory;
    QVariantMap m_state;
    bool m_busy = false;
    QString m_status;
    QStringList m_log;
    QStringList m_missingPackages;
    QString m_shellStatus;

    bool m_liveShell = false;
    QTemporaryDir m_temp;
    QString m_archivePath;
    int m_enableIndex = 0;
    int m_validateIndex = 0;
    QStringList m_barEntries;
};
