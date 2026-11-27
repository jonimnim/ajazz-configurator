#include "main_window.h"
#include "core/single_instance.h"
#include "widgets/preferences.h"
#include "models/mk87/keyboard.h"
#include "models/mk87/display.h"

#include <QApplication>
#include <QCoreApplication>
#include <QImage>
#include <QLocalSocket>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QTextStream>
#include <cstring>
#include <stdexcept>

namespace {

int exerciseReceiver(Keyboard& keyboard) {
    const auto initial = keyboard.readState();
    if (byteAt(initial.info, 17) != 100 || initial.liveColors.size() != 512)
        throw std::runtime_error("Receiver battery or color test failed");

    auto base = initial.layers[0];
    base.replace(42 * 4, 4, keyEntry(2, 0, 71));
    if (keyboard.applyLayer(false, initial.layers[0], base) != base)
        throw std::runtime_error("Receiver base layer write test failed");

    auto fn = initial.layers[1];
    fn.replace(42 * 4, 4, keyEntry(2, 0, 71));
    bool refused = false;
    try {
        keyboard.applyLayer(true, initial.layers[1], fn);
    } catch (const std::runtime_error& error) {
        refused = std::strstr(error.what(), "Fn") != nullptr;
    }
    if (!refused || keyboard.readState().layers[1] != initial.layers[1])
        throw std::runtime_error("Receiver Fn protection test failed");

    auto effect = initial.lighting;
    effect[0] = 0;
    if (byteAt(keyboard.applyLighting(effect), 9) != 1)
        throw std::runtime_error("Receiver lighting off test failed");
    effect[0] = 1;
    effect[1] = char(255);
    effect[2] = char(140);
    effect[3] = char(64);
    effect[8] = 0;
    effect[9] = 6;
    const auto steady = keyboard.applyLighting(effect);
    if (steady.left(4) != effect.left(4) || steady[8] != effect[8])
        throw std::runtime_error("Receiver steady color test failed");
    auto palette = initial.colors;
    palette.replace(49 * 4, 4, keyEntry(49, 255, 0, 0));
    if (keyboard.applyColors(initial.colors, palette) != palette)
        throw std::runtime_error("Receiver per-key RGB write test failed");

    const auto macros = keyboard.readMacros();
    auto withMacro = macros;
    withMacro[0] = QByteArray::fromHex("040000000a0004b00a000430");
    keyboard.applyMacros(macros, withMacro);
    if (keyboard.readMacros() != withMacro)
        throw std::runtime_error("Receiver macro write test failed");
    keyboard.setSleep(10);
    if (keyboard.readState().sleepMinutes != 10)
        throw std::runtime_error("Receiver sleep timer test failed");
    QTextStream(stdout) << "2.4 GHz mock read/write checks passed." << Qt::endl;
    return 0;
}

int verifyConnection(UsbChannel channel) {
    Keyboard keyboard(openUsbTransport(channel));
    const auto state = keyboard.readState();
    const auto macros = keyboard.readMacros();
    QTextStream(stdout) << keyboard.model().name << " " << keyboard.model().usbId(channel)
                        << ", layers: " << state.layers[0].size() << "/" << state.layers[1].size()
                        << ", lighting: " << state.lighting.size() << ", RGB: " << state.colors.size()
                        << ", macros: " << macros.size() << ", battery: " << byteAt(state.info, 17)
                        << Qt::endl;
    return 0;
}

int exercise(Keyboard& keyboard) {
    QTextStream output(stdout);
    LightingSchedule schedule;
    const QDate testDate(2026, 11, 27);
    const auto periodAt = [&schedule, testDate](int hour, int minute) {
        return schedule.periodAt(QDateTime(testDate, QTime(hour, minute), Qt::UTC));
    };
    if (periodAt(0, 0) != LightingSchedule::Period(testDate.addDays(-1), false)
        || periodAt(7, 59) != LightingSchedule::Period(testDate.addDays(-1), false)
        || periodAt(8, 0) != LightingSchedule::Period(testDate, true)
        || periodAt(21, 59) != LightingSchedule::Period(testDate, true)
        || periodAt(22, 0) != LightingSchedule::Period(testDate, false))
        throw std::runtime_error("Lighting schedule boundary test failed");
    schedule.dayColor = QColor(240, 200, 0);
    schedule.nightColor = QColor(0, 40, 120);
    const auto colorAt = [&schedule, testDate](int hour, int minute) {
        return schedule.colorAt(QDateTime(testDate, QTime(hour, minute), Qt::UTC));
    };
    if (colorAt(8, 0) != schedule.dayColor || colorAt(22, 0) != schedule.nightColor
        || colorAt(11, 30) != QColor(180, 160, 30) || colorAt(15, 0) != QColor(120, 120, 60)
        || colorAt(3, 0) != QColor(120, 120, 60))
        throw std::runtime_error("Lighting schedule RGB transition test failed");
    schedule.dayStart = QTime(22, 0);
    schedule.nightStart = QTime(8, 0);
    if (periodAt(7, 59) != LightingSchedule::Period(testDate.addDays(-1), true)
        || periodAt(8, 0) != LightingSchedule::Period(testDate, false)
        || periodAt(22, 0) != LightingSchedule::Period(testDate, true))
        throw std::runtime_error("Lighting schedule crossing midnight test failed");
    if (colorAt(3, 0) != QColor(120, 120, 60) || colorAt(18, 30) != QColor(180, 160, 30))
        throw std::runtime_error("Lighting schedule reversed RGB transition test failed");

    const auto state = keyboard.readState();
    auto macros = keyboard.readMacros();
    auto edited = state.layers[1];
    edited.replace(42 * 4, 4, keyEntry(2, 0, 71));
    if (keyboard.applyLayer(true, state.layers[1], edited) != edited)
        throw std::runtime_error("Fn layer test failed");
    auto effect = state.lighting;
    effect[9] = 4;
    if (byteAt(keyboard.applyLighting(effect), 9) != 4)
        throw std::runtime_error("RGB effect test failed");
    keyboard.startLightingFrames(effect);
    keyboard.sendLightingFrame(42, 116, 187);
    if (keyboard.readLiveColors().mid(49 * 4, 4) != keyEntry(49, 42, 116, 187))
        throw std::runtime_error("USB live lighting frame test failed");
    keyboard.applyLighting(effect);
    auto colors = state.colors;
    colors.replace(49 * 4, 4, keyEntry(49, 255, 0, 0));
    if (keyboard.applyColors(state.colors, colors) != colors)
        throw std::runtime_error("Per-key RGB test failed");
    auto custom = effect;
    custom[0] = char(128);
    if (byteAt(keyboard.applyLighting(custom), 0) != 128 || byteAt(keyboard.readState().lighting, 0) != 128)
        throw std::runtime_error("Custom mode readback test failed");
    auto off = custom;
    off[0] = 0;
    const auto offResult = keyboard.applyLighting(off);
    if (byteAt(offResult, 0) != 0 || byteAt(offResult, 9) != 1 || keyboard.readState().colors != colors)
        throw std::runtime_error("Custom lighting off and palette preservation test failed");
    const auto offFrame = keyboard.readLiveColors();
    for (int offset = 0; offset < offFrame.size(); offset += 4)
        if (offFrame.mid(offset + 1, 3) != QByteArray(3, '\0'))
            throw std::runtime_error("Off frame contains lit keys");
    keyboard.applyLighting(custom);
    if (byteAt(keyboard.readLiveColors(), 49 * 4 + 1) != 255)
        throw std::runtime_error("Custom palette restore test failed");
    auto newMacros = macros;
    newMacros[0] = QByteArray::fromHex("040000000a0004b00a000430");
    keyboard.applyMacros(macros, newMacros);
    keyboard.applyMacros(newMacros, macros);
    keyboard.setSleep(10);
    keyboard.syncClock(QDateTime::currentDateTime());
    const auto updated = keyboard.readState();
    if (updated.layers[0] != state.layers[0] || updated.sleepMinutes != 10)
        throw std::runtime_error("Device settings test failed");
    const QTemporaryDir images;
    const auto imagePath = images.filePath("screen.png");
    QImage image(240, 135, QImage::Format_RGB32);
    image.fill(Qt::red);
    if (!images.isValid() || !image.save(imagePath))
        throw std::runtime_error("Could not save display test image");
    const auto animation = prepareDisplayAnimation(imagePath, 140, false);
    if (byteAt(animation, 0) != 2 || byteAt(animation, 256) != 0 || byteAt(animation, 257) != 0xF8)
        throw std::runtime_error("Display RGB565 encoding test failed");
    auto screen = openDemoTransport();
    int progress = 0;
    writeDisplayAnimation(*screen, animation, [&progress](int value) { progress = value; });
    if (progress != 100)
        throw std::runtime_error("Display packet test failed");
    keyboard.factoryReset();
    const auto reset = keyboard.readState();
    if (reset.layers[0] != state.layers[0] || reset.layers[1] != state.layers[1]
        || reset.lighting != state.lighting || reset.colors != state.colors || reset.sleepMinutes != state.sleepMinutes)
        throw std::runtime_error("Factory reset test failed");
    output << "Read/write checks passed." << Qt::endl;
    return 0;
}

}

int main(int argc, char** argv) {
    const bool selfTest = argc == 2 && std::strcmp(argv[1], "--self-test") == 0;
    const bool selfTestReceiver = argc == 2 && std::strcmp(argv[1], "--self-test-receiver") == 0;
    const bool verifyUsb = argc == 2 && std::strcmp(argv[1], "--verify-usb") == 0;
    const bool verifyReceiver = argc == 2 && std::strcmp(argv[1], "--verify-receiver") == 0;
    if (selfTest || selfTestReceiver || verifyUsb || verifyReceiver) {
        QCoreApplication app(argc, argv);
        const auto channel = selfTestReceiver || verifyReceiver ? UsbChannel::Receiver : UsbChannel::Configuration;
        try {
            if (verifyUsb || verifyReceiver)
                return verifyConnection(channel);
            Keyboard keyboard({&mk87Model(), openDemoTransport(channel), channel});
            return selfTestReceiver ? exerciseReceiver(keyboard) : exercise(keyboard);
        } catch (const std::exception& error) {
            QTextStream(stderr) << error.what() << Qt::endl;
            return 1;
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName("AjazzConfigurator");
    app.setStyle("Fusion");
    app.setOrganizationName("AjazzConfigurator");
    SingleInstance instance;
    const auto startup = instance.start();
    if (startup == SingleInstance::Result::Activated || startup == SingleInstance::Result::Busy)
        return 0;
    if (startup == SingleInstance::Result::Error) {
        QMessageBox::critical(nullptr, "AjazzConfigurator", ui("Не удалось запустить защиту от повторного запуска."));
        return 1;
    }
    applyTheme(QSettings().value("interface/theme", 0).toInt());
    const QIcon icon(":/icons/ajazz-configurator.png");
    app.setWindowIcon(icon);
    const bool autostart = app.arguments().contains("--autostart");
    QSystemTrayIcon tray(icon);
    tray.show();
    MainWindow window(app.arguments().contains("--demo"), &tray, !autostart);

    QMenu trayMenu;
    auto* toggle = trayMenu.addAction(ui("Открыть конфигуратор"));
    auto* profiles = trayMenu.addMenu(ui("Профили"));
    QObject::connect(profiles, &QMenu::aboutToShow, &window, [&window, profiles] { window.updateTrayProfiles(profiles); });
    trayMenu.addSeparator();
    auto* quit = trayMenu.addAction(ui("Выход"));

    const auto showWindow = [&window] {
        if (window.isMinimized())
            window.showNormal();
        else
            window.show();
        window.raise();
        window.activateWindow();
    };
    QObject::connect(&instance.server(), &QLocalServer::newConnection, &window, [&instance, showWindow] {
        while (auto* connection = instance.server().nextPendingConnection()) {
            connection->close();
            connection->deleteLater();
        }
        showWindow();
    });
    const auto toggleWindow = [&window, showWindow] {
        if (window.isVisible() && !window.isMinimized())
            window.hide();
        else
            showWindow();
    };
    QObject::connect(&trayMenu, &QMenu::aboutToShow, &window, [&window, toggle, quit] {
        toggle->setText(window.isVisible() && !window.isMinimized() ? ui("Скрыть окно") : ui("Открыть конфигуратор"));
        toggle->setEnabled(window.isEnabled());
        quit->setEnabled(window.isEnabled());
    });
    QObject::connect(toggle, &QAction::triggered, &window, toggleWindow);
    QObject::connect(quit, &QAction::triggered, &window, &MainWindow::closeForExit);

    tray.setToolTip("AjazzConfigurator");
    tray.setContextMenu(&trayMenu);
    QObject::connect(&tray, &QSystemTrayIcon::activated, &window,
                     [&window, toggleWindow](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger && window.isEnabled())
            toggleWindow();
    });
    if (autostart && QSettings().value("interface/startMinimized", false).toBool()) {
        if (!QSystemTrayIcon::isSystemTrayAvailable())
            window.showMinimized();
    } else {
        window.show();
    }
    return app.exec();
}
