#pragma once

#include "core/device_model.h"

#include <QByteArray>
#include <memory>
#include <stdexcept>
#include <utility>

class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const QByteArray& report) = 0;
    virtual QByteArray receive(int timeoutMs) = 0;
};

class HidPermissionRequired : public std::runtime_error {
public:
    HidPermissionRequired(QString devicePath, QString pinnedPath, unsigned int uid, std::shared_ptr<int> descriptor)
        : std::runtime_error("Доступ к служебному USB-интерфейсу запрещён."),
          devicePath(std::move(devicePath)), pinnedPath(std::move(pinnedPath)), uid(uid),
          descriptor_(std::move(descriptor)) {}

    const QString devicePath;
    const QString pinnedPath;
    const unsigned int uid;

private:
    // The pinned node must outlive the authorization process, even if it is unplugged.
    std::shared_ptr<int> descriptor_;
};

struct UsbConnection {
    const DeviceModel* model = nullptr;
    std::unique_ptr<Transport> transport;
    UsbChannel channel = UsbChannel::Configuration;
};

UsbConnection openUsbTransport(UsbChannel channel = UsbChannel::Configuration, const DeviceModel* requested = nullptr);
std::unique_ptr<Transport> openDemoTransport(UsbChannel channel = UsbChannel::Configuration);
