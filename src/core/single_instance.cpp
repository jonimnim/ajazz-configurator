#include "core/single_instance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QThread>

SingleInstance::Result SingleInstance::start() {
    auto root = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (root.isEmpty())
        root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (root.isEmpty() || !QDir().mkpath(root))
        return Result::Error;

    root = QDir(root).canonicalPath();
    if (root.isEmpty())
        return Result::Error;
#ifdef Q_OS_WIN
    const auto token = QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
    const auto endpoint = QStringLiteral("ajazz-configurator-") + QString::fromLatin1(token);
#else
    const auto endpoint = QDir(root).filePath("ajazz.sock");
#endif

    lock_ = std::make_unique<QLockFile>(QDir(root).filePath("ajazz-configurator.lock"));
    lock_->setStaleLockTime(0);
    if (!lock_->tryLock(0)) {
        if (lock_->error() != QLockFile::LockFailedError)
            return Result::Error;

        // An existing process may still be starting its local listener.
        for (int attempt = 0; attempt < 20; ++attempt) {
            QLocalSocket client;
            client.connectToServer(endpoint);
            if (client.waitForConnected(50))
                return Result::Activated;
            QThread::msleep(25);
        }
        return Result::Busy;
    }

    server_.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(endpoint);
    if (!server_.listen(endpoint))
        qWarning("AjazzConfigurator: local activation unavailable; locking is still active.");
    return Result::Primary;
}
