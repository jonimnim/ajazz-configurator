#include "core/device_model.h"

namespace {

constexpr DeviceModel Models[]{
    {"mk87", "AJAZZ MK87", 0x0C45, 0x8047, {0xFF68, 0x61, 65, 65}, {0xFF67, 0x61, 65, 4105}, 0xFEFE, {0xFF60, 0x61, 33, 33}},
};

}

const HidInterface& DeviceModel::interfaceFor(UsbChannel channel) const {
    if (channel == UsbChannel::Receiver)
        return receiver;
    return channel == UsbChannel::Screen ? screen : configuration;
}

QString DeviceModel::usbId(UsbChannel channel) const {
    return QString("%1:%2").arg(vendorId, 4, 16, QLatin1Char('0'))
                           .arg(channel == UsbChannel::Receiver ? receiverProductId : productId, 4, 16, QLatin1Char('0')).toUpper();
}

const DeviceModel* findDeviceModel(unsigned int vendorId, unsigned int productId, UsbChannel channel) {
    for (const auto& model : Models) {
        if (model.vendorId == vendorId
            && (channel == UsbChannel::Receiver ? model.receiverProductId : model.productId) == productId)
            return &model;
    }
    return nullptr;
}

const DeviceModel& mk87Model() { return Models[0]; }
