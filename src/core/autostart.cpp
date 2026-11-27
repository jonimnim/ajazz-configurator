#include "core/autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {
#ifdef Q_OS_WIN
const auto RunKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
const auto EntryName = QStringLiteral("AjazzConfigurator");
#else
QString startupFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath("autostart/ajazz-configurator.desktop");
}
#endif
}

bool autostartEnabled() {
#ifdef Q_OS_WIN
    return QSettings(RunKey, QSettings::NativeFormat).contains(EntryName);
#else
    QFile file(startupFile());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const auto entry = file.readAll();
    return entry.contains("\nExec=") && !entry.contains("\nHidden=true");
#endif
}

bool setAutostartEnabled(bool enabled) {
    auto executable = QCoreApplication::applicationFilePath();
#ifdef Q_OS_WIN
    QSettings registry(RunKey, QSettings::NativeFormat);
    if (enabled) {
        const auto command = QString("\"%1\" --autostart").arg(QDir::toNativeSeparators(executable));
        if (executable.isEmpty() || command.size() > 260)
            return false;
        registry.setValue(EntryName, command);
    } else {
        registry.remove(EntryName);
    }
    registry.sync();
    return registry.status() == QSettings::NoError;
#else
    const auto path = startupFile();
    if (!enabled)
        return !QFile::exists(path) || QFile::remove(path);
    if (executable.isEmpty() || executable.contains('=') || executable.contains('\n') || executable.contains('\r'))
        return false;
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    // Desktop entry string escaping is applied before command-line unquoting.
    executable.replace("\\", "\\\\\\\\").replace("\"", "\\\\\"").replace("$", "\\\\$").replace("`", "\\\\`").replace("%", "%%");
    const auto entry = QString("[Desktop Entry]\nType=Application\nName=AjazzConfigurator\n"
                               "Exec=\"%1\" --autostart\nIcon=ajazz-configurator\nTerminal=false\n")
                           .arg(executable).toUtf8();
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(entry) == entry.size() && file.commit();
#endif
}
