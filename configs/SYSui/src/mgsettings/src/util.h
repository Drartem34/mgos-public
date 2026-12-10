#pragma once
// Спільні хелпери: процеси (аналог subprocess), JSON-файли, шляхи.
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <functional>

using SaveCb = std::function<void(const QString &, const QJsonValue &)>;

inline QString homePath() { return QDir::homePath(); }
inline QString hp(const QString &rel) { return QDir::homePath() + "/" + rel; }

// Запустити й дочекатись (subprocess.run capture_output); повертає stdout
inline QString runCapture(const QString &prog, const QStringList &args, int timeoutMs = 3000, int *rc = nullptr) {
    QProcess p;
    p.start(prog, args);
    if (!p.waitForStarted(1500)) { if (rc) *rc = -1; return {}; }
    if (!p.waitForFinished(timeoutMs)) { p.kill(); p.waitForFinished(300); if (rc) *rc = -2; return QString::fromUtf8(p.readAllStandardOutput()); }
    if (rc) *rc = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput());
}
// subprocess.run(..., stdout=DEVNULL, stderr=DEVNULL)
inline int runQuiet(const QString &prog, const QStringList &args, int timeoutMs = 5000) {
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start(prog, args);
    if (!p.waitForStarted(1500)) return -1;
    if (!p.waitForFinished(timeoutMs)) { p.kill(); p.waitForFinished(300); return -2; }
    return p.exitCode();
}
// subprocess.Popen(..., DEVNULL): не чекаємо, процес переживає нас
inline void spawn(const QString &prog, const QStringList &args, bool newSession = false) {
    Q_UNUSED(newSession);
    QProcess p;
    p.setProgram(prog); p.setArguments(args);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.startDetached();
}
inline void spawnShell(const QString &cmd) { spawn("sh", {"-c", cmd}); }

inline QJsonObject readJsonFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
// атомарний запис (tmp + rename), як os.replace у Python
inline bool writeFileAtomic(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    return f.commit();
}
inline QString readText(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}
inline void notify(const QString &title, const QString &body = "") {
    spawn("notify-send", {"-a", "mgOS", title, body});
}
