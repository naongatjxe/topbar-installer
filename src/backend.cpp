#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

namespace {

struct Plugin {
    const char *id;
    const char *anchor; // the bar widget to sit after; nullptr for not on the bar
    const char *fallback;
};

constexpr Plugin kPlugins[] = {
    {"naongagondwe.android-mount", "omarchy.tray", ""},
    {"tahayvr.theme-marketplace", "naongagondwe.android-mount", ""},
    {"naongagondwe.file-transfers", "tahayvr.theme-marketplace", ""},
    {"naongagondwe.agents", "omarchy.keyboard-layout", "naongagondwe.file-transfers"},
    {"naongagondwe.audio", "omarchy.mv7plus", "naongagondwe.agents"},
    {"wian47.removable-drives", nullptr, nullptr},
};

constexpr int kPluginCount = int(sizeof(kPlugins) / sizeof(kPlugins[0]));

bool copyDirectory(const QString &from, const QString &to) {
    QDir source(from);
    if (!source.exists() || !QDir().mkpath(to))
        return false;
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString relative = source.relativeFilePath(file);
        const QString target = QDir(to).filePath(relative);
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFile::copy(file, target))
            return false;
    }
    return true;
}

} // namespace

Backend::Backend(QObject *parent)
    : Backend(QDir::homePath() + "/.config/omarchy/plugins", QDir::homePath() + "/.config/omarchy/shell.json",
              QDir::homePath() + "/.local/state/omarchy/plugin-backups", {}, parent) {}

Backend::Backend(const QString &pluginsDir, const QString &shellJson, const QString &backupRoot,
                 const QString &binDirectory, QObject *parent)
    : QObject(parent), m_pluginsDir(pluginsDir), m_shellJson(shellJson), m_backupRoot(backupRoot),
      m_binDirectory(binDirectory) {
    refresh();
}

Backend::~Backend() = default;

QString Backend::command(const QString &name) const {
    if (!m_binDirectory.isEmpty()) {
        const QString local = m_binDirectory + "/" + name;
        return QFileInfo::exists(local) ? local : QString();
    }
    return QStandardPaths::findExecutable(name);
}

void Backend::setBusy(bool busy) {
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Backend::setStatus(const QString &status) {
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void Backend::appendLog(const QString &line) {
    if (line.isEmpty())
        return;
    m_log.append(line);
    emit logChanged();
}

bool Backend::shellLive() const {
    const QString shell = command("omarchy-shell");
    if (shell.isEmpty())
        return false;
    QProcess ping;
    ping.start(shell, {"shell", "ping"});
    if (!ping.waitForFinished(1200))
        return false;
    return ping.exitStatus() == QProcess::NormalExit && ping.exitCode() == 0;
}

QStringList Backend::barEntries() const {
    QStringList onBar;
    QFile file(m_shellJson);
    if (!file.open(QIODevice::ReadOnly))
        return onBar;
    const QJsonObject layout = QJsonDocument::fromJson(file.readAll()).object()
                                   .value("bar").toObject().value("layout").toObject();
    for (auto section = layout.begin(); section != layout.end(); ++section)
        for (const QJsonValue &value : section.value().toArray()) {
            const QString id = value.toObject().value("id").toString();
            if (!id.isEmpty())
                onBar << id;
        }
    return onBar;
}

void Backend::checkDependencies() {
    QStringList missing;
    if (command("gio").isEmpty())
        missing << "glib2";
    if (command("wl-copy").isEmpty())
        missing << "wl-clipboard";
    const bool hasMtp = QFileInfo::exists("/usr/lib/gvfsd-mtp") || QFileInfo::exists("/usr/lib/gvfs/gvfsd-mtp");
    if (!hasMtp)
        missing << "gvfs-mtp";

    const bool live = shellLive();
    const QString shellState = live ? QStringLiteral("running")
                                    : command("omarchy-shell").isEmpty() ? QStringLiteral("missing")
                                                                          : QStringLiteral("offline");
    if (missing != m_missingPackages) {
        m_missingPackages = missing;
        emit dependenciesChanged();
    }
    if (shellState != m_shellStatus) {
        m_shellStatus = shellState;
        emit dependenciesChanged();
    }
}

void Backend::refresh() {
    checkDependencies();
    m_barEntries = barEntries();

    QVariantMap state;
    for (const Plugin &plugin : kPlugins) {
        const QString id = QString::fromUtf8(plugin.id);
        QVariantMap entry;
        entry.insert("installed", QFileInfo::exists(m_pluginsDir + "/" + id + "/manifest.json"));
        entry.insert("onBar", m_barEntries.contains(id));
        entry.insert("wanted", plugin.anchor != nullptr);
        state.insert(id, entry);
    }
    m_state = state;
    emit pluginsChanged();
}

void Backend::run(const QString &program, const QStringList &arguments, Done done) {
    auto *process = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_binDirectory.isEmpty())
        env.insert("PATH", m_binDirectory + ":" + env.value("PATH"));
    process->setProcessEnvironment(env);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto finished = std::make_shared<bool>(false);
    auto complete = [process, done, finished](int code, QProcess::ExitStatus status) {
        if (*finished)
            return;
        *finished = true;
        const QByteArray output = process->readAll();
        process->deleteLater();
        done(code, status, output);
    };
    connect(process, &QProcess::finished, this, [complete](int code, QProcess::ExitStatus status) { complete(code, status); });
    connect(process, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            complete(-1, QProcess::CrashExit);
    });
    process->start(program, arguments);
}

void Backend::install() {
    if (m_busy)
        return;
    if (!m_temp.isValid()) {
        finish(false, tr("Could not create a temporary directory."));
        return;
    }
    m_log.clear();
    emit logChanged();
    setBusy(true);
    m_liveShell = shellLive();
    m_enableIndex = 0;
    m_validateIndex = 0;

    m_archivePath = m_temp.filePath("plugins.tar.gz");
    QFile target(m_archivePath);
    QFile source(":/plugins.tar.gz");
    if (!source.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly)) {
        finish(false, tr("Could not unpack the bundled plugins."));
        return;
    }
    target.write(source.readAll());
    target.close();

    setStatus(tr("Unpacking plugins…"));
    startExtract();
}

void Backend::startExtract() {
    const QString tar = command("tar");
    if (tar.isEmpty()) {
        finish(false, tr("The tar command is missing."));
        return;
    }
    QDir().mkpath(m_temp.filePath("extracted"));
    run(tar, {"-xzf", m_archivePath, "-C", m_temp.filePath("extracted")},
        [this](int code, QProcess::ExitStatus status, const QByteArray &) {
            if (status != QProcess::NormalExit || code != 0) {
                finish(false, tr("Could not unpack the bundled plugins."));
                return;
            }
            const QString out = m_temp.filePath("extracted");
            for (const Plugin &plugin : kPlugins) {
                if (!QFileInfo::exists(out + "/" + plugin.id + "/manifest.json")) {
                    finish(false, tr("The bundled archive is missing %1.").arg(QString::fromUtf8(plugin.id)));
                    return;
                }
            }
            copyPlugins();
        });
}

void Backend::copyPlugins() {
    if (!QDir().mkpath(m_pluginsDir)) {
        finish(false, tr("Could not create %1.").arg(m_pluginsDir));
        return;
    }
    const QString stamp = QString::number(QDateTime::currentDateTime().toSecsSinceEpoch());
    const QString out = m_temp.filePath("extracted");
    for (const Plugin &plugin : kPlugins) {
        const QString id = QString::fromUtf8(plugin.id);
        const QString dest = m_pluginsDir + "/" + id;
        if (QFileInfo::exists(dest)) {
            if (!QDir().mkpath(m_backupRoot)) {
                finish(false, tr("Could not create the backup directory %1.").arg(m_backupRoot));
                return;
            }
            const QString backup = m_backupRoot + "/" + id + "." + stamp;
            if (QDir(backup).exists())
                QDir(backup).removeRecursively();
            if (!copyDirectory(dest, backup)) {
                finish(false, tr("Could not back up %1.").arg(id));
                return;
            }
            appendLog(tr("Backed up %1").arg(id));
            QDir(dest).removeRecursively();
        }
        if (!copyDirectory(out + "/" + id, dest)) {
            finish(false, tr("Could not write %1.").arg(id));
            return;
        }
        appendLog(tr("Installed %1").arg(id));
    }

    setStatus(tr("Putting plugins back on the bar…"));
    if (m_liveShell) {
        m_barEntries = barEntries();
        startNextEnable();
    } else {
        updateShellJson();
        startValidate();
    }
}

void Backend::startNextEnable() {
    QList<int> active;
    for (int i = 0; i < kPluginCount; ++i)
        if (kPlugins[i].anchor)
            active << i;
    if (m_enableIndex >= active.size()) {
        startValidate();
        return;
    }
    const int index = active.at(m_enableIndex++);
    const QString id = QString::fromUtf8(kPlugins[index].id);
    QString anchor = QString::fromUtf8(kPlugins[index].anchor);
    const QString fallback = QString::fromUtf8(kPlugins[index].fallback);
    if (!m_barEntries.contains(anchor))
        anchor = fallback;
    QJsonObject placement;
    if (!anchor.isEmpty() && m_barEntries.contains(anchor))
        placement.insert("after", anchor);
    else
        placement.insert("section", "right");
    const QString placementJson = QString::fromUtf8(QJsonDocument(placement).toJson(QJsonDocument::Compact));
    run(command("omarchy-shell"), {"shell", "enablePlugin", id, placementJson},
        [this, id](int code, QProcess::ExitStatus status, const QByteArray &output) {
            if (status == QProcess::NormalExit && code == 0 && output.trimmed() == "ok") {
                appendLog(tr("Placed %1 on the bar").arg(id));
                m_barEntries << id;
            } else {
                appendLog(tr("Could not place %1 on the bar").arg(id));
            }
            QTimer::singleShot(0, this, [this] { startNextEnable(); });
        });
}

void Backend::updateShellJson() {
    QFile file(m_shellJson);
    QJsonObject root;
    if (file.open(QIODevice::ReadOnly))
        root = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    QJsonObject bar = root.value("bar").toObject();
    QJsonObject layout = bar.value("layout").toObject();

    auto remove = [&layout](const QString &id) {
        for (auto it = layout.begin(); it != layout.end(); ++it) {
            QJsonArray items = it.value().toArray();
            QJsonArray kept;
            for (const QJsonValue &value : items)
                if (value.toObject().value("id").toString() != id)
                    kept.append(value);
            it.value() = kept;
        }
    };
    auto place = [&layout](const QString &id, const QStringList &anchors) {
        for (const QString &anchor : anchors) {
            for (auto it = layout.begin(); it != layout.end(); ++it) {
                QJsonArray items = it.value().toArray();
                for (int i = 0; i < items.size(); ++i) {
                    if (items.at(i).toObject().value("id").toString() == anchor) {
                        QJsonObject entry;
                        entry.insert("id", id);
                        items.insert(i + 1, entry);
                        it.value() = items;
                        return;
                    }
                }
            }
        }
        QJsonArray right = layout.value("right").toArray();
        QJsonObject entry;
        entry.insert("id", id);
        right.append(entry);
        layout.insert("right", right);
    };

    for (const QString &id : {"naongagondwe.android-mount", "tahayvr.theme-marketplace",
                              "naongagondwe.file-transfers", "naongagondwe.agents", "naongagondwe.audio",
                              "omarchy.audio"})
        remove(id);
    place("naongagondwe.android-mount", {"omarchy.tray"});
    place("tahayvr.theme-marketplace", {"naongagondwe.android-mount"});
    place("naongagondwe.file-transfers", {"tahayvr.theme-marketplace", "naongagondwe.android-mount"});
    place("naongagondwe.agents", {"omarchy.keyboard-layout", "naongagondwe.file-transfers"});
    place("naongagondwe.audio", {"omarchy.mv7plus", "naongagondwe.agents"});

    bar.insert("layout", layout);
    root.insert("bar", bar);

    QSaveFile out(m_shellJson);
    out.setDirectWriteFallback(false);
    if (!QDir().mkpath(QFileInfo(m_shellJson).absolutePath()) || !out.open(QIODevice::WriteOnly)
        || out.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 || !out.commit()) {
        finish(false, tr("Could not update %1.").arg(m_shellJson));
        return;
    }
    appendLog(tr("Updated the bar layout in shell.json"));
}

void Backend::startValidate() {
    const QString omarchy = command("omarchy");
    static const QStringList ids = {"naongagondwe.android-mount", "naongagondwe.file-transfers",
                                    "naongagondwe.audio", "naongagondwe.agents",
                                    "tahayvr.theme-marketplace", "wian47.removable-drives"};
    if (omarchy.isEmpty() || m_validateIndex >= ids.size()) {
        if (m_liveShell) {
            setStatus(tr("Restarting the shell…"));
            run(omarchy, {"restart", "shell"}, [this](int code, QProcess::ExitStatus status, const QByteArray &) {
                if (status == QProcess::NormalExit && code == 0) {
                    appendLog(tr("Restarted the Omarchy shell"));
                    finish(true, tr("Topbar plugins installed."));
                } else {
                    appendLog(tr("The shell did not restart cleanly"));
                    finish(false, tr("Topbar plugins installed, but the shell did not restart. Restart it or log in to see them."));
                }
            });
        } else {
            finish(true, tr("Topbar plugins installed. Restart the shell or log in to see them."));
        }
        return;
    }
    const QString id = ids.at(m_validateIndex++);
    run(omarchy, {"plugin", "validate", m_pluginsDir + "/" + id},
        [this, id](int code, QProcess::ExitStatus status, const QByteArray &) {
            if (status == QProcess::NormalExit && code == 0)
                appendLog(tr("Validated %1").arg(id));
            else
                appendLog(tr("Validation reported an issue for %1").arg(id));
            startValidate();
        });
}

void Backend::finish(bool ok, const QString &message) {
    setStatus(message);
    setBusy(false);
    if (ok)
        refresh();
    emit finished(ok);
}

void Backend::installPackages() {
    if (m_busy)
        return;
    if (m_missingPackages.isEmpty()) {
        setStatus(tr("No missing packages."));
        return;
    }
    const QString pkexec = command("pkexec");
    if (pkexec.isEmpty()) {
        finish(false, tr("pkexec is missing; install the packages with pacman in a terminal."));
        return;
    }
    setBusy(true);
    m_log.clear();
    emit logChanged();
    setStatus(tr("Installing packages with administrator rights…"));
    const QStringList packages = m_missingPackages;
    run(pkexec, QStringList{"pacman", "-S", "--needed", "--noconfirm"} + packages,
        [this](int code, QProcess::ExitStatus status, const QByteArray &) {
            if (status == QProcess::NormalExit && code == 0) {
                appendLog(tr("Installed the missing packages"));
                finish(true, tr("Packages installed."));
            } else {
                finish(false, tr("Could not install the packages."));
            }
        });
}
