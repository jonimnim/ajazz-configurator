#pragma once

#include "core/transport.h"

#include <QDateTime>
#include <QVector>

struct DeviceState {
    QByteArray info;
    QByteArray layers[2];
    QByteArray lighting;
    QByteArray colors;
    QByteArray liveColors;
    int sleepMinutes = 0;
};

int byteAt(const QByteArray& bytes, int index);
int wordAt(const QByteArray& bytes, int index);
QByteArray keyEntry(int page, int first = 0, int second = 0, int third = 0);

class Keyboard {
public:
    explicit Keyboard(UsbConnection connection);
    const DeviceModel& model() const { return *model_; }
    UsbChannel channel() const { return channel_; }
    bool viaReceiver() const { return channel_ == UsbChannel::Receiver; }
    DeviceState readState();
    QByteArray readDeviceInfo();
    QByteArray applyLayer(bool functionLayer, const QByteArray& baseline, const QByteArray& edited);
    QByteArray readLiveColors();
    QByteArray applyLighting(const QByteArray& edited);
    void startLightingFrames(const QByteArray& effect);
    void sendLightingFrame(int red, int green, int blue);
    QByteArray applyColors(const QByteArray& baseline, const QByteArray& edited);
    QVector<QByteArray> readMacros();
    void applyMacros(const QVector<QByteArray>& baseline, const QVector<QByteArray>& edited);
    void syncClock(const QDateTime& time);
    void setSleep(int minutes);
    void factoryReset();

private:
    void updateReceiverBattery(QByteArray& info);
    QByteArray exchange(int command, int address, int size, const QByteArray& out = {}, bool finish = true);
    int receiverBattery();
    const DeviceModel* model_;
    UsbChannel channel_;
    std::unique_ptr<Transport> transport_;
    int macroCapacity_ = 0;
};
