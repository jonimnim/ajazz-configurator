#pragma once

#include <QString>

enum class UsbChannel { Configuration, Screen, Receiver };

struct HidInterface {
    unsigned short usagePage;
    unsigned short usage;
    int inputSize;
    int outputSize;
};

struct DeviceModel {
    const char* id;
    const char* name;
    unsigned short vendorId;
    unsigned short productId;
    HidInterface configuration;
    HidInterface screen;
    unsigned short receiverProductId;
    HidInterface receiver;

    const HidInterface& interfaceFor(UsbChannel channel) const;
    QString usbId(UsbChannel channel = UsbChannel::Configuration) const;
};

const DeviceModel& mk87Model();
const DeviceModel* findDeviceModel(unsigned int vendorId, unsigned int productId, UsbChannel channel);
