#include "core/transport.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <cstddef>
#include <stdexcept>
#include <vector>

namespace {

class Handle {
public:
    explicit Handle(HANDLE value) : value_(value) {}
    ~Handle() { if (valid()) CloseHandle(value_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    HANDLE get() const { return value_; }
    bool valid() const { return value_ && value_ != INVALID_HANDLE_VALUE; }
    HANDLE release() { const auto value = value_; value_ = nullptr; return value; }

private:
    HANDLE value_;
};

class DeviceInfoSet {
public:
    explicit DeviceInfoSet(const GUID& guid)
        : value(SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)) {}
    ~DeviceInfoSet() { if (value != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(value); }
    HDEVINFO value;
};

class WindowsHid final : public Transport {
public:
    WindowsHid(HANDLE handle, int inputSize) : handle_(handle), inputSize_(inputSize) {}

    void send(const QByteArray& report) override {
        QByteArray buffer = report;
        if (transfer(buffer, 1000, true) != static_cast<DWORD>(report.size()))
            throw std::runtime_error("Не удалось отправить отчёт USB.");
    }

    QByteArray receive(int timeoutMs) override {
        QByteArray report(inputSize_, '\0');
        report.resize(static_cast<int>(transfer(report, timeoutMs, false)));
        return report;
    }

private:
    DWORD transfer(QByteArray& buffer, int timeoutMs, bool writing) {
        Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!event.valid())
            throw std::runtime_error("Не удалось создать событие USB.");
        OVERLAPPED operation{};
        operation.hEvent = event.get();
        DWORD count = 0;
        const auto length = static_cast<DWORD>(buffer.size());
        const BOOL complete = writing
            ? WriteFile(handle_.get(), buffer.data(), length, &count, &operation)
            : ReadFile(handle_.get(), buffer.data(), length, &count, &operation);
        if (complete)
            return count;
        if (GetLastError() != ERROR_IO_PENDING)
            throw std::runtime_error("USB-устройство недоступно.");
        const DWORD wait = WaitForSingleObject(event.get(), static_cast<DWORD>(timeoutMs));
        if (wait != WAIT_OBJECT_0) {
            CancelIoEx(handle_.get(), &operation);
            if (GetOverlappedResult(handle_.get(), &operation, &count, TRUE))
                return count;
            if (wait == WAIT_TIMEOUT)
                return 0;
            throw std::runtime_error("Ошибка ожидания USB.");
        }
        if (!GetOverlappedResult(handle_.get(), &operation, &count, FALSE))
            throw std::runtime_error("Не удалось завершить обмен по USB.");
        return count;
    }

    Handle handle_;
    int inputSize_;
};

const DeviceModel* identifyInterface(HANDLE handle, UsbChannel channel, const DeviceModel* requested) {
    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(handle, &attributes))
        return nullptr;
    const auto* model = findDeviceModel(attributes.VendorID, attributes.ProductID, channel);
    if (!model || (requested && requested != model))
        return nullptr;
    const auto& hidInterface = model->interfaceFor(channel);
    if (!hidInterface.inputSize)
        return nullptr;

    PHIDP_PREPARSED_DATA prepared = nullptr;
    if (!HidD_GetPreparsedData(handle, &prepared))
        return nullptr;
    HIDP_CAPS caps{};
    const auto status = HidP_GetCaps(prepared, &caps);
    HidD_FreePreparsedData(prepared);
    if (status != HIDP_STATUS_SUCCESS || caps.UsagePage != hidInterface.usagePage || caps.Usage != hidInterface.usage
        || caps.InputReportByteLength != hidInterface.inputSize || caps.OutputReportByteLength != hidInterface.outputSize)
        return nullptr;
    return model;
}

}

UsbConnection openUsbTransport(UsbChannel channel, const DeviceModel* requested) {
    GUID guid{};
    HidD_GetHidGuid(&guid);
    DeviceInfoSet devices(guid);
    if (devices.value == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Не удалось получить список USB HID.");
    bool denied = false;
    UsbConnection connection;
    int candidates = 0;
    for (DWORD index = 0; ; ++index) {
        SP_DEVICE_INTERFACE_DATA entry{};
        entry.cbSize = sizeof(entry);
        if (!SetupDiEnumDeviceInterfaces(devices.value, nullptr, &guid, index, &entry)) {
            if (GetLastError() == ERROR_NO_MORE_ITEMS)
                break;
            throw std::runtime_error("Ошибка перечисления устройств USB HID.");
        }
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(devices.value, &entry, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W))
            continue;
        std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(devices.value, &entry, detail, size, nullptr, nullptr))
            continue;
        Handle probe(CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, 0, nullptr));
        const auto* model = probe.valid() ? identifyInterface(probe.get(), channel, requested) : nullptr;
        if (!model)
            continue;
        if (++candidates > 1)
            throw std::runtime_error("Подключите только одну поддерживаемую клавиатуру AJAZZ.");
        Handle handle(CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr));
        if (handle.valid()) {
            connection = {model, std::make_unique<WindowsHid>(handle.get(), model->interfaceFor(channel).inputSize), channel};
            handle.release();
        } else {
            denied = true;
        }
    }
    if (connection.transport)
        return connection;
    if (denied)
        throw std::runtime_error("Интерфейс клавиатуры занят или недоступен. Закройте другой конфигуратор.");
    if (channel == UsbChannel::Receiver)
        throw std::runtime_error("Подключите штатный USB-приёмник MK87.");
    throw std::runtime_error("Подключите поддерживаемую клавиатуру AJAZZ кабелем и выберите USB-режим.");
}
