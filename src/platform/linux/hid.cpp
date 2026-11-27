#include "core/transport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <optional>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <stdexcept>
#include <unistd.h>

namespace {

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

std::optional<HidPermissionRequired> pinPermissionTarget(const QString& path, const QString& sysEntry,
                                                          const QString& expectedDevice) {
    const int fd = open(QFile::encodeName(path).constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return std::nullopt;
    auto descriptor = std::shared_ptr<int>(new int(fd), [](int* value) {
        close(*value);
        delete value;
    });
    struct stat status{};
    if (fstat(fd, &status) != 0 || !S_ISCHR(status.st_mode)
        || QFileInfo(sysEntry + "/device").canonicalFilePath() != expectedDevice)
        return std::nullopt;

    const auto nodeId = QByteArray::number(major(status.st_rdev)) + ':' + QByteArray::number(minor(status.st_rdev));
    if (readFile(sysEntry + "/dev").trimmed() != nodeId)
        return std::nullopt;
    const auto target = QString("/proc/%1/fd/%2").arg(QCoreApplication::applicationPid()).arg(fd);
    return HidPermissionRequired(path, target, getuid(), std::move(descriptor));
}

class LinuxHid final : public Transport {
public:
    LinuxHid(int fd, int inputSize) : fd_(fd), inputSize_(inputSize) {}
    ~LinuxHid() override { close(fd_); }

    void send(const QByteArray& report) override {
        if (write(fd_, report.constData(), report.size()) != report.size())
            throw std::runtime_error("Передача USB прервана.");
    }

    QByteArray receive(int timeoutMs) override {
        pollfd event{fd_, POLLIN, 0};
        const int result = poll(&event, 1, timeoutMs);
        if (result == 0 || (result < 0 && errno == EINTR))
            return {};
        if (result < 0 || (event.revents & (POLLERR | POLLHUP | POLLNVAL)))
            throw std::runtime_error("USB-устройство отключено.");
        QByteArray report(inputSize_, '\0');
        const auto size = read(fd_, report.data(), report.size());
        if (size < 0 && (errno == EAGAIN || errno == EINTR))
            return {};
        if (size <= 0)
            throw std::runtime_error("Не удалось прочитать ответ USB.");
        report.resize(static_cast<int>(size));
        return report;
    }

private:
    int fd_;
    int inputSize_;
};

}

UsbConnection openUsbTransport(UsbChannel channel, const DeviceModel* requested) {
    const QDir directory("/sys/class/hidraw");
    QString error;
    UsbConnection connection;
    std::optional<HidPermissionRequired> permission;
    int candidates = 0;
    for (const auto& name : directory.entryList({"hidraw*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto sysEntry = directory.filePath(name);
        const auto expectedDevice = QFileInfo(sysEntry + "/device").canonicalFilePath();
        if (expectedDevice.isEmpty())
            continue;
        const auto sys = expectedDevice + '/';
        const auto identity = readFile(sys + "uevent").split('\n');
        const auto prefix = QByteArrayLiteral("HID_ID=0003:");
        const DeviceModel* model = nullptr;
        for (const auto& line : identity) {
            if (!line.startsWith(prefix))
                continue;
            const auto ids = line.mid(prefix.size()).split(':');
            if (ids.size() == 2) {
                bool vendorOk = false, productOk = false;
                const auto vendor = ids[0].toUInt(&vendorOk, 16);
                const auto product = ids[1].toUInt(&productOk, 16);
                if (vendorOk && productOk)
                    model = findDeviceModel(vendor, product, channel);
            }
            break;
        }
        if (!model || (requested && requested != model))
            continue;

        const auto& hidInterface = model->interfaceFor(channel);
        if (!hidInterface.inputSize)
            continue;
        const char header[]{0x06, char(hidInterface.usagePage & 255), char(hidInterface.usagePage >> 8),
                            0x09, char(hidInterface.usage)};
        if (!readFile(sys + "report_descriptor").startsWith(QByteArray(header, sizeof(header))))
            continue;
        if (++candidates > 1)
            throw std::runtime_error("Подключите только одну поддерживаемую клавиатуру AJAZZ.");
        const auto path = QString("/dev/") + name;
        const int fd = open(QFile::encodeName(path).constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) {
            connection = {model, std::make_unique<LinuxHid>(fd, hidInterface.inputSize), channel};
        } else {
            const int openError = errno;
            if (openError == EACCES || openError == EPERM) {
                if (auto request = pinPermissionTarget(path, sysEntry, expectedDevice))
                    permission.emplace(std::move(*request));
            }
            error = QString("Не удалось открыть %1 (%2). Проверьте права USB.").arg(path, QString::fromLocal8Bit(std::strerror(openError)));
        }
    }
    if (connection.transport)
        return connection;
    if (permission)
        throw *permission;
    if (error.isEmpty())
        error = channel == UsbChannel::Receiver ? "Подключите штатный USB-приёмник MK87."
                                               : "Подключите поддерживаемую клавиатуру AJAZZ кабелем и выберите USB-режим.";
    throw std::runtime_error(error.toUtf8().constData());
}
