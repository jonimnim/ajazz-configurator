# AjazzConfigurator

[Читать по-русски](README.ru.md)

AjazzConfigurator is an unofficial desktop utility for configuring AJAZZ keyboards on Linux and Windows. It currently supports the **AJAZZ MK87** over a USB cable (`0C45:8047`) or its original 2.4 GHz USB receiver (`0C45:FEFE`). Configuration and profiles are handled locally.

AJAZZ also offers a [web configurator](https://ajazz.driveall.cn/) with similar key, lighting, macro, and display controls. For model-specific drivers, see the [AJAZZ download page](https://www.a-jazz.com/en/col.jsp?id=159).

## Features

- **Keys and Fn layer** — remap keys to standard keys, shortcuts, mouse buttons, media controls, built-in MK87 actions, and macros. The application reads back a layer after writing it.
- **RGB lighting** — built-in effects, per-key colors, brightness, speed, direction, and a color picker with HEX and RGB inputs. The keyboard diagram previews edits locally, including approximate animations. Click **Write lighting** to apply them. Turning lighting off preserves the saved color palette.
- **Lighting schedule** — choose daytime and nighttime colors and their local times, then click **Write lighting**. Over USB the app sends temporary RGB frames for a gradual transition, including across midnight. The receiver applies the two chosen colors at their scheduled times and avoids repeatedly saving intermediate settings. The schedule runs in the tray. Manual changes take precedence until the next scheduled time or reconnection. Unsaved edits pause color changes.
  Disabling the schedule with **Write lighting** restores the effect and per-key palette saved when the schedule was enabled. When you also write manual lighting edits, those edits take precedence.
- **Macros** — edit up to 100 slots, record keyboard and mouse button events in the recording area, reorder events, and use recorded, fixed, or zero delays. Bind a macro to run once, repeat a set number of times, or loop until pressed again.
- **TFT display** — preview and edit frames for the 240 × 135 display, import images and GIFs, apply filters, export PNG frames, upload animations, and sync the clock. Optional FFmpeg video import reads up to 139 frames at 10 fps. The media library lasts for the current session.
- **Device settings** — view firmware information and battery level, set the sleep timer, or confirm a factory reset. The firmware check opens the AJAZZ web configurator.
- **Profiles and desktop integration** — import and export model-specific JSON profiles for key layers and lighting, use Russian or English with dark, light, or system themes, and control the window from the tray. Launching the application again restores the existing window.
- **Tray profiles** — use **Save to tray…** to name the current keyboard settings. Select a saved name under **Profiles** in the tray menu to write it to the connected keyboard. Applying a profile over the receiver keeps the current Fn mappings.
- **Battery and autostart** — under **Device**, enable a low-battery notification with a configurable threshold (10% by default) and choose whether login opens the main window or starts the app minimized.
- **Diagnostics** — the key tester counts presses, releases, automatic repeats and unusually quick repeats while its window has focus. The connection log records connection attempts and changes in device responsiveness and can be exported as a text file.

## Connect a keyboard

1. For a wired connection, use a USB data cable and switch the keyboard to USB mode. For wireless configuration, insert the original receiver, switch the keyboard to `2.4G`, and press a key to wake it.
2. Select **USB cable**, **2.4 GHz receiver**, or **Auto**, then click **Connect**. Auto tries the cable first.
3. Apply changes using the write buttons on the relevant page. Both connection modes work with the same settings stored on the keyboard.

The receiver supports lighting, the base layer, macros, the sleep timer, and battery information. The Fn layer is read-only over 2.4 GHz. Writing Fn mappings, controlling the TFT display, and performing a factory reset require the cable. Bluetooth configuration, music-reactive effects, and firmware flashing are outside the current feature set.

## Build and run on Linux

You need CMake, a C++17 compiler, and Qt 5.15 or Qt 6 with Widgets and Network. On Debian or Ubuntu, install the Qt 5 build dependencies:

```bash
sudo apt install build-essential cmake qtbase5-dev
git clone git@github.com:jonimnim/ajazz-configurator.git
cd ajazz-configurator
./build.sh
./build/ajazz-configurator
```

For CMake directly, use `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` followed by `cmake --build build --parallel`. You can also install the executable, icon, and desktop entry with `cmake --install build --prefix "$HOME/.local"`. The desktop entry expects the install's `bin` directory to be on your `PATH`.

### Device access

If Linux denies access to a configuration interface, the application asks for confirmation through the system polkit dialog. This requires `pkexec`, an active polkit authentication agent, and `setfacl` from the `acl` package. The permission applies to the selected device interface until it is disconnected.

To make supported devices accessible to the active local desktop session after reconnecting, install the supplied udev rule:

```bash
sudo install -m 0644 packaging/70-ajazz-configurator.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
```

Unplug and reconnect the cable or receiver after installing the rule. If GNOME hides the tray icon, check whether the session supports AppIndicator or StatusNotifier icons.

### Receiver disconnects after idle

If the MK87 starts working again only after you unplug and reinsert its receiver, open **Device → Receiver power management on Linux** and click **Disable USB autosuspend**. Confirm the change in the system polkit dialog and reconnect the receiver. The panel reads the current USB policy from Linux. **Autosuspend disabled** means the receiver stays awake while the system is running.

The application installs a persistent udev rule for the MK87 receiver (`0c45:fefe`). Use **Remove receiver power rule** and reconnect the receiver to undo the change. Any separately configured power policy can still affect the USB status shown in the panel. This setting is independent of the keyboard's own sleep timer.

## Build and run on Windows

Install CMake and a Qt 5.15 or Qt 6 kit that matches your compiler, such as MSVC or MinGW-w64. Open a shell for that toolchain. If CMake cannot find Qt, set `CMAKE_PREFIX_PATH` to the Qt kit directory. Select a compatible CMake generator when using MinGW.

```bat
build.bat
build\Release\ajazz-configurator.exe
```

With a single-configuration generator such as MinGW Makefiles, start `build\ajazz-configurator.exe` instead. The script runs `windeployqt` when it is on `PATH`. Windows uses the system HID interface. The Windows build and hardware paths have not yet been verified.

## Demo and diagnostics

From the repository root on Linux:

```bash
./build/ajazz-configurator --demo
./build/ajazz-configurator --verify-usb
./build/ajazz-configurator --verify-receiver
ctest --test-dir build --output-on-failure
```

Demo mode works without a keyboard. The verification commands read from a real device without writing settings. CTest exercises the wired and receiver protocols using simulated devices, so it does not require hardware.

## Roadmap

### Priorities

- **Automatic receiver reconnection** — reopen the connection after the keyboard wakes up or the 2.4 GHz receiver returns. Show whether the OS sees the receiver and whether the keyboard answers, then refresh settings after recovery.
- **Backup before factory reset** — include macros and sleep settings alongside key mappings and lighting, so they can be restored together after a reset.

### Further improvements

- **Review pending changes** — show which key assignments, macros, and lighting settings will be written, with an option to discard individual edits.
- **Searchable Fn reference** — list the keyboard's current Fn shortcuts and search by key or action.
- **Tray status** — show battery level, connection type, and the last applied profile in the tray tooltip.

## Project layout and credits

- `src/core/` contains device identifiers, transport interfaces, and single-instance handling.
- `src/platform/` contains native Linux and Windows HID code.
- `src/models/mk87/` contains the MK87 protocol, key layout, lighting preview, and TFT support.
- `src/widgets/` and `packaging/` contain the editors, translation resources, desktop assets, and the Linux udev rule.

The MK87 implementation draws on [published MK87 hardware research](https://github.com/w32394045-dotcom/ajazz-mk87). The turquoise icon adapts the AJAZZ mark from the [AJAZZ web configurator](https://ajazz.driveall.cn/).
