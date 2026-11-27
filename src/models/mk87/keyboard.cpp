#include "models/mk87/keyboard.h"
#include "models/mk87/layout.h"

#include <QElapsedTimer>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace {

constexpr int HeaderSize = 8;
constexpr int MatrixSize = 512;
constexpr int MacroDirectorySize = 400;
constexpr int MacroCount = 100;

void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

bool keysAreLit(const QByteArray& frame) {
    for (int slot = 0; slot < 128; ++slot) {
        if (slot != 85 && slot != 97 && slot != 98
            && (frame[slot * 4 + 1] || frame[slot * 4 + 2] || frame[slot * 4 + 3]))
            return true;
    }
    return false;
}

QByteArray mergeEntries(const QByteArray& baseline, const QByteArray& edited, QByteArray live) {
    require(baseline.size() == MatrixSize && edited.size() == MatrixSize && live.size() == MatrixSize,
            "Неверная длина таблицы MK87.");
    for (int offset = 0; offset < MatrixSize; offset += 4) {
        const auto oldEntry = baseline.mid(offset, 4);
        const auto newEntry = edited.mid(offset, 4);
        if (oldEntry == newEntry)
            continue;
        const auto liveEntry = live.mid(offset, 4);
        require(liveEntry == oldEntry || liveEntry == newEntry,
                "Настройка изменилась на клавиатуре. Переподключитесь и повторите изменение.");
        live.replace(offset, 4, newEntry);
    }
    return live;
}

}

int byteAt(const QByteArray& bytes, int index) { return static_cast<unsigned char>(bytes.at(index)); }

int wordAt(const QByteArray& bytes, int index) {
    return byteAt(bytes, index) | (byteAt(bytes, index + 1) << 8);
}

QByteArray keyEntry(int page, int first, int second, int third) {
    const char bytes[]{char(page), char(first), char(second), char(third)};
    return QByteArray(bytes, 4);
}

Keyboard::Keyboard(UsbConnection connection)
    : model_(connection.model), channel_(connection.channel), transport_(std::move(connection.transport)) {
    require(model_ && transport_, "Не удалось открыть интерфейс клавиатуры.");
    require(model_ == &mk87Model(), "Протокол этой модели пока не поддерживается.");
    require(channel_ != UsbChannel::Screen, "Интерфейс экрана нельзя использовать для настройки клавиатуры.");
}

QByteArray Keyboard::exchange(int command, int address, int size, const QByteArray& out, bool finish) {
    require(address >= 0 && size > 0 && address + size <= 65536 && (out.isEmpty() || out.size() == size),
            "Неверная длина команды MK87.");
    const auto& hid = model_->interfaceFor(channel_);
    const int reportPayload = hid.outputSize - 1 - HeaderSize;
    QByteArray response;
    response.reserve(size);
    for (int offset = 0; offset < size; offset += reportPayload) {
        const int length = std::min(reportPayload, size - offset);
        const int position = address + offset;
        QByteArray packet(hid.outputSize, '\0');
        packet[1] = char(0xAA);
        packet[2] = char(command);
        packet[3] = char(length);
        packet[4] = char(position & 255);
        packet[5] = char(position >> 8);
        packet[7] = char(finish && offset + length == size);
        if (!out.isEmpty())
            std::copy_n(out.constData() + offset, length, packet.data() + 9);
        transport_->send(packet);

        QElapsedTimer timer;
        timer.start();
        bool matched = false;
        for (auto remaining = 750 - timer.elapsed(); remaining > 0; remaining = 750 - timer.elapsed()) {
            auto report = transport_->receive(static_cast<int>(remaining));
            if (report.size() == hid.inputSize && report[0] == '\0')
                report.remove(0, 1);
            if (report.size() != hid.inputSize - 1 || byteAt(report, 0) != 0x55
                || byteAt(report, 1) != command)
                continue;
            const int replyAddress = wordAt(report, 3);
            // Requests are serialized; the receiver can send an ACK without an address.
            if (replyAddress != position && !(viaReceiver() && replyAddress == 0))
                continue;
            response.append(report.constData() + 8, length);
            matched = true;
            break;
        }
        require(matched, viaReceiver() ? "MK87 не ответила. Выберите 2,4 ГГц, разбудите клавиатуру и подключитесь снова."
                                      : "Клавиатура не ответила. Проверьте USB и переподключитесь.");
    }
    return response;
}

QByteArray Keyboard::readDeviceInfo() {
    auto info = exchange(0x10, 0, 48);
    const int product = wordAt(info, 6);
    require(wordAt(info, 4) == model_->vendorId &&
                (product == model_->productId || (viaReceiver() && product == model_->receiverProductId)),
            "Устройство сообщило неподдерживаемый USB ID.");
    if (viaReceiver())
        require(wordAt(info, 12) == 1 && wordAt(info, 14) == 18 && byteAt(info, 16) == 2,
                "Приёмник не подтвердил, что с ним сейчас связана MK87 в режиме 2,4 ГГц.");
    updateReceiverBattery(info);
    return info;
}

DeviceState Keyboard::readState() {
    DeviceState result;
    result.info = readDeviceInfo();
    macroCapacity_ = wordAt(result.info, 2);
    result.layers[0] = exchange(0x12, 0, MatrixSize);
    result.layers[1] = exchange(0x16, 0, MatrixSize);
    result.lighting = exchange(0x13, 0, 16);
    result.colors = exchange(0x14, 0, MatrixSize);
    result.liveColors = readLiveColors();
    if (byteAt(result.lighting, 0) == 0 && keysAreLit(result.liveColors))
        result.lighting[0] = char(128);
    result.sleepMinutes = byteAt(exchange(0x11, 0, 56), 3);
    return result;
}

void Keyboard::updateReceiverBattery(QByteArray& info) {
    if (viaReceiver()) {
        const int deviceLevel = byteAt(info, 17);
        const int receiverLevel = receiverBattery();
        // Some receivers leave the battery byte in RGB565 replies at zero.
        if (receiverLevel > 0)
            info[17] = char(receiverLevel);
        else if (deviceLevel == 0 || deviceLevel > 100)
            info[17] = char(0xFF);
    }
}

int Keyboard::receiverBattery() {
    // The first wireless RGB565 report also carries the battery level.
    const auto& hid = model_->receiver;
    QByteArray request(hid.outputSize, '\0');
    request[1] = char(0xAA);
    request[2] = 0x37;
    try {
        transport_->send(request);
        QElapsedTimer timer;
        timer.start();
        for (auto remaining = 250 - timer.elapsed(); remaining > 0; remaining = 250 - timer.elapsed()) {
            auto reply = transport_->receive(static_cast<int>(remaining));
            if (reply.isEmpty())
                break;
            if (reply.size() == hid.inputSize && reply[0] == '\0')
                reply.remove(0, 1);
            if (reply.size() == hid.inputSize - 1 && byteAt(reply, 0) == 0x55
                && byteAt(reply, 1) == 0x37 && byteAt(reply, 2) == 0 && byteAt(reply, 3) <= 100)
                return byteAt(reply, 3);
        }
    } catch (const std::runtime_error&) {
        // Device info can provide the level when the receiver omits it here.
    }
    return -1;
}

QByteArray Keyboard::applyLayer(bool functionLayer, const QByteArray& baseline, const QByteArray& edited) {
    constexpr int readCommands[]{0x12, 0x16};
    constexpr int writeCommands[]{0x22, 0x26};
    const int readCommand = readCommands[functionLayer];
    const auto live = exchange(readCommand, 0, MatrixSize);
    const auto next = mergeEntries(baseline, edited, live);
    if (next != live) {
        require(!functionLayer || !viaReceiver(), "Слой Fn по 2,4 ГГц доступен только для чтения. Подключите кабель для записи.");
        exchange(writeCommands[functionLayer], 0, MatrixSize, next);
    }
    const auto verified = exchange(readCommand, 0, MatrixSize);
    require(verified == next, "Клавиатура вернула другой слой. Переподключитесь перед следующей записью.");
    return verified;
}

QByteArray Keyboard::readLiveColors() {
    QByteArray request(MatrixSize, '\0');
    for (int slot = 0; slot < 128; ++slot)
        request[slot * 4] = char(slot);
    return exchange(0x33, 0, MatrixSize, request);
}

QByteArray Keyboard::applyLighting(const QByteArray& edited) {
    require(edited.size() == 16 && byteAt(edited, 9) >= 1 && byteAt(edited, 9) <= 6
            && byteAt(edited, 10) >= 1 && byteAt(edited, 10) <= 6,
            "Неверные параметры подсветки.");
    const auto live = exchange(0x13, 0, 16);
    QByteArray expected = live;
    for (const int index : {0, 1, 2, 3, 8, 9, 10, 11})
        expected[index] = edited.at(index);
    expected[14] = char(0xAA);
    expected[15] = char(0x55);
    const int mode = byteAt(expected, 0);
    // MK87 v1.19 also reports mode 0 while a saved custom effect is active.
    if (mode == 0)
        expected[9] = 1;
    if (viaReceiver() || mode == 0 || mode == 128 || expected != live)
        exchange(0x23, 0, 16, expected);

    auto verified = exchange(0x13, 0, 16);
    const int reportedMode = byteAt(verified, 0);
    if (mode == 0)
        require(reportedMode == 0 && !keysAreLit(readLiveColors()), "Клавиши всё ещё светятся после выключения.");
    else if (mode == 20 || mode == 21 || mode == 128)
        require(reportedMode == 0 || reportedMode == 20 || reportedMode == 21 || reportedMode == 128,
                "Клавиатура не выбрала пользовательскую подсветку.");
    else
        require(reportedMode == mode, "Клавиатура вернула другой режим подсветки.");
    require(verified[9] == expected[9], "Клавиатура вернула другую яркость подсветки.");
    if (mode == 128)
        verified[0] = char(128);
    // Wireless readback can report the previous RGB fields even after a successful write.
    if (viaReceiver())
        for (const int index : {1, 2, 3, 8})
            verified[index] = expected.at(index);
    return verified;
}

void Keyboard::startLightingFrames(const QByteArray& effect) {
    require(!viaReceiver(), "Поток кадров подсветки доступен только по USB.");
    auto stream = effect;
    stream[0] = 20;
    applyLighting(stream);
}

void Keyboard::sendLightingFrame(int red, int green, int blue) {
    require(!viaReceiver(), "Поток кадров подсветки доступен только по USB.");
    QByteArray frame;
    for (const auto& row : keyRows())
        for (const auto& key : row)
            if (key.slot >= 0)
                frame.append(keyEntry(key.slot, red, green, blue));
    exchange(0x32, 0, int(frame.size()), frame);
}

QByteArray Keyboard::applyColors(const QByteArray& baseline, const QByteArray& edited) {
    const auto live = exchange(0x14, 0, MatrixSize);
    const auto next = mergeEntries(baseline, edited, live);
    if (next != live)
        exchange(0x24, 0, MatrixSize, next);
    const auto verified = exchange(0x14, 0, MatrixSize);
    require(verified == next, "Клавиатура вернула другую таблицу цветов.");
    return verified;
}

QVector<QByteArray> Keyboard::readMacros() {
    require(macroCapacity_ >= MacroDirectorySize && macroCapacity_ < 65535,
            "Клавиатура не сообщила поддерживаемый объём памяти макросов.");
    const auto directory = exchange(0x15, 0, MacroDirectorySize);
    QVector<QByteArray> result(MacroCount);
    for (int index = 0; index < MacroCount; ++index) {
        const int position = wordAt(directory, index * 4);
        require(wordAt(directory, index * 4 + 2) == 0, "Некорректный адрес макроса.");
        if (position == 0)
            continue;
        require(position >= MacroDirectorySize && position <= macroCapacity_ - 4,
                "Адрес макроса выходит за пределы памяти.");
        const auto header = exchange(0x15, position, 4);
        const int encodedCount = wordAt(header, 0);
        const int length = 4 + encodedCount * 2;
        require(encodedCount % 2 == 0 && position + length <= macroCapacity_, "Некорректный размер макроса.");
        result[index] = exchange(0x15, position, length);
    }
    return result;
}

void Keyboard::applyMacros(const QVector<QByteArray>& baseline, const QVector<QByteArray>& edited) {
    require(baseline.size() == MacroCount && edited.size() == MacroCount, "Неверное число слотов макросов.");
    require(readMacros() == baseline, "Макросы изменились на устройстве. Загрузите их заново.");
    if (edited == baseline)
        return;

    QByteArray directory(MacroDirectorySize, '\0');
    QByteArray data;
    for (int index = 0; index < MacroCount; ++index) {
        const auto& macro = edited.at(index);
        if (macro.isEmpty())
            continue;
        require(macro.size() >= 4 && macro.size() == 4 + wordAt(macro, 0) * 2,
                "Некорректный формат макроса.");
        const int address = MacroDirectorySize + data.size();
        require(address + macro.size() <= macroCapacity_, "Макросы не помещаются в память клавиатуры.");
        directory[index * 4] = char(address & 255);
        directory[index * 4 + 1] = char(address >> 8);
        data.append(macro);
    }
    exchange(0x25, 0, directory.size(), directory, data.isEmpty());
    if (!data.isEmpty())
        exchange(0x25, directory.size(), data.size(), data);
    require(readMacros() == edited, "Не удалось подтвердить записанные макросы.");
}

void Keyboard::syncClock(const QDateTime& time) {
    require(!viaReceiver(), "Для настройки TFT подключите клавиатуру кабелем.");
    const auto date = time.date();
    const auto clock = time.time();
    const char data[]{0x5A, 1, 0x5A, char(date.year() % 100), char(date.month()), char(date.day()),
                      char(clock.hour()), char(clock.minute()), char(clock.second()), char(date.dayOfWeek() % 7)};
    exchange(0x34, 0, sizeof(data), QByteArray(data, sizeof(data)));
}

void Keyboard::setSleep(int minutes) {
    require(minutes == 0 || minutes == 1 || minutes == 10 || minutes == 20 || minutes == 30,
            "Неподдерживаемое время сна.");
    auto settings = exchange(0x11, 0, 56);
    settings[3] = char(minutes);
    exchange(0x21, 0, settings.size(), settings);
    require(byteAt(exchange(0x11, 0, 56), 3) == minutes, "Не удалось подтвердить таймер сна.");
}

void Keyboard::factoryReset() {
    require(!viaReceiver(), "Для заводского сброса подключите клавиатуру кабелем.");
    QByteArray report(65, '\0');
    report[1] = char(0xAA);
    report[2] = 0x0F;
    report[3] = char(0xFF);
    transport_->send(report);
}
