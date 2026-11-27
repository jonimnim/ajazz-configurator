#include "models/mk87/keyboard.h"
#include "models/mk87/layout.h"

#include <QHash>
#include <QColor>
#include <algorithm>
#include <stdexcept>

namespace {

class DemoTransport final : public Transport {
public:
    explicit DemoTransport(UsbChannel channel) : channel_(channel) {
        QByteArray info(48, '\0');
        info[2] = 0;
        info[3] = 12;
        info[4] = 0x45;
        info[5] = 0x0C;
        info[6] = 0x47;
        info[7] = char(0x80);
        info[8] = 0x19;
        info[9] = 1;
        info[17] = 75;
        if (channel_ == UsbChannel::Receiver) {
            info[6] = char(0xFE);
            info[7] = char(0xFE);
            info[12] = 1;
            info[14] = 18;
            info[16] = 2;
            info[17] = 100;
        }
        info[22] = char(140);
        registers_.insert(0x10, info);

        QByteArray layer(512, '\0');
        QByteArray colors(512, '\0');
        for (const auto& row : keyRows()) {
            for (const auto& key : row) {
                if (key.slot < 0)
                    continue;
                layer.replace(key.slot * 4, 4, keyEntry(2, 0, key.usage));
                colors.replace(key.slot * 4, 4, keyEntry(key.slot, 48, 101, 238));
            }
        }
        registers_.insert(0x12, layer);
        layer.replace(42 * 4, 4, keyEntry(2, 0, 70));
        layer.replace(49 * 4, 4, keyEntry(3, 0xCD));
        layer.replace(50 * 4, 4, keyEntry(3, 0xB6));
        layer.replace(51 * 4, 4, keyEntry(3, 0xB5));
        registers_.insert(0x16, layer);
        registers_.insert(0x13, QByteArray::fromHex("013065eeff000000010603000000aa55"));
        registers_.insert(0x14, colors);
        registers_.insert(0x15, QByteArray(3072, '\0'));
        registers_.insert(0x11, QByteArray(56, '\0'));
    }

    void send(const QByteArray& report) override {
        if (report.size() == 4105) {
            if (report[1] != char(0xAA) || report[2] != 0x50
                || wordAt(report, 3) != screenIndex_++ || wordAt(report, 5) <= wordAt(report, 3)
                || report[7] != 0x50 || report[8] != 0x06)
                throw std::runtime_error("Invalid display report");
            reply_ = QByteArray(64, '\0');
            reply_[0] = 0x55;
            reply_[1] = 0x41;
            return;
        }
        const int size = channel_ == UsbChannel::Receiver ? 33 : 65;
        if (report.size() != size)
            throw std::runtime_error("Invalid mock HID packet size");
        const int command = byteAt(report, 2);
        if (command == 0x37 && channel_ == UsbChannel::Receiver) {
            reply_ = QByteArray(size - 1, '\0');
            reply_[0] = 0x55;
            reply_[1] = 0x37;
            reply_[3] = 0;
            return;
        }
        if (command == 0x0F && byteAt(report, 3) == 0xFF) {
            registers_ = DemoTransport(channel_).registers_;
            liveMode_ = 1;
            streamedFrame_.clear();
            return;
        }
        const int length = byteAt(report, 3);
        const int offset = wordAt(report, 4);
        const int start = 9;
        if (length > size - start || (channel_ == UsbChannel::Receiver && command == 0x26))
            throw std::runtime_error("Unsupported mock HID packet");
        if (command >= 0x21 && command <= 0x26) {
            registers_[command - 0x10].replace(offset, length, report.mid(start, length));
            if (command == 0x23) {
                liveMode_ = byteAt(registers_[0x13], 0);
                streamedFrame_.clear();
                if (liveMode_ == 128)
                    registers_[0x13][0] = 0;
            }
        }
        if (command == 0x32 && (liveMode_ == 20 || liveMode_ == 21)) {
            if (streamedFrame_.isEmpty())
                streamedFrame_ = QByteArray(512, '\0');
            for (int index = start; index < start + length; index += 4) {
                const int slot = byteAt(report, index);
                if (slot < 128)
                    streamedFrame_.replace(slot * 4, 4, report.mid(index, 4));
            }
        }
        reply_ = QByteArray(size - 1, '\0');
        reply_[0] = 0x55;
        reply_[1] = char(command);
        reply_[2] = char(length);
        if (channel_ != UsbChannel::Receiver || !offset) {
            reply_[3] = report[4];
            reply_[4] = report[5];
        }
        const auto data = (command == 0x33 ? liveFrame() : registers_.value(command)).mid(offset, length);
        std::copy(data.cbegin(), data.cend(), reply_.begin() + 8);
        if (channel_ == UsbChannel::Receiver && (offset / 24) % 2)
            reply_.prepend(char(0));
    }

    QByteArray receive(int) override {
        QByteArray result;
        result.swap(reply_);
        return result;
    }

private:
    QByteArray liveFrame() const {
        if (!streamedFrame_.isEmpty())
            return streamedFrame_;
        const auto effect = registers_.value(0x13);
        const auto custom = registers_.value(0x14);
        const int brightness = byteAt(effect, 9);
        QByteArray frame(512, '\0');
        for (int slot = 0; slot < 128; ++slot) {
            QColor color(Qt::black);
            if (brightness > 1 && liveMode_ == 128)
                color = QColor(byteAt(custom, slot * 4 + 1), byteAt(custom, slot * 4 + 2), byteAt(custom, slot * 4 + 3));
            else if (brightness > 1 && liveMode_ != 0)
                color = byteAt(effect, 8) == 0 ? QColor(byteAt(effect, 1), byteAt(effect, 2), byteAt(effect, 3))
                                               : QColor::fromHsv(slot * 13 % 360, 140, 231);
            frame.replace(slot * 4, 4, keyEntry(slot, color.red(), color.green(), color.blue()));
        }
        return frame;
    }

    UsbChannel channel_;
    QHash<int, QByteArray> registers_;
    int liveMode_ = 1;
    QByteArray reply_;
    QByteArray streamedFrame_;
    int screenIndex_ = 0;
};

}

std::unique_ptr<Transport> openDemoTransport(UsbChannel channel) {
    return std::make_unique<DemoTransport>(channel);
}
