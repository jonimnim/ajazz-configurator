#pragma once

#include "core/lighting_schedule.h"
#include "models/mk87/keyboard.h"

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QWidget>
#include <array>
#include <functional>
#include <optional>

class ColorWheel;
class ScreenEditor;
class QButtonGroup;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QJsonObject;
class MacroEditor;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QProcess;
class QSpinBox;
class QSlider;
class QStackedWidget;
class QSystemTrayIcon;

class MainWindow final : public QWidget {
public:
    explicit MainWindow(bool demo, QSystemTrayIcon* tray = nullptr, bool allowAuthorization = true);
    void closeForExit();
    void updateTrayProfiles(QMenu* menu);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* keysPage();
    QWidget* lightingPage();
    QWidget* lightingSchedulePanel(QWidget* parent);
    QWidget* macrosPage();
    QWidget* screenPage();
    QWidget* devicePage();
#ifdef Q_OS_LINUX
    QWidget* receiverPowerPanel(QWidget* parent);
#endif
    QWidget* keyboardGrid(QHash<int, QPushButton*>& buttons, const std::function<void(int)>& click);
    void connectKeyboard(bool allowAuthorization = true);
    void updateDeviceInfo();
    void pollDevice();
    void logConnection(const QString& event);
    void exportConnectionLog();
    void requestHidAccess(const HidPermissionRequired& permission, const std::function<void()>& retry);
    void perform(const std::function<void()>& operation);
    void loadLightingControls();
    void syncColorControls(bool updateHex = true);
    void markLightingEdited();
    void updateLightingWriteButton();
    bool showsSolidLighting() const;
    void refreshLiveColors();
    void paintLightingKey(int slot, const QColor& color);
    void setLightingColor(const QColor& color, bool updateHex = true);
    void selectLightingEffect(int mode);
    QByteArray lightingControls() const;
    void applyDeviceLighting(const QByteArray& values);
    void updateScheduledLighting();
    void stopScheduledStream();
    void writeLighting();
    void updateKeys();
    void updateColors();
    void loadMacroEditor();
    void uploadDisplay(bool allowAuthorization = true);
    void loadProfile();
    void saveProfile();
    QJsonObject captureProfile();
    void stageProfile(const QJsonObject& profile);
    void saveNamedProfile();
    void removeNamedProfile();
    void applyNamedProfile(const QString& name, const QByteArray& data);

    bool demo_;
    QSystemTrayIcon* tray_;
    bool deviceResponding_ = false;
    bool batteryWarned_ = false;
    bool batteryNotifications_ = false;
    int batteryThreshold_ = 10;
    QStringList connectionHistory_;
    bool exiting_ = false;
    QProcess* authorization_ = nullptr;
    std::unique_ptr<Keyboard> keyboard_;
    DeviceState baseline_;
    DeviceState edited_;
    QVector<QByteArray> macros_;
    int selectedKey_ = 42;
    QColor effectColor_;
    QColor paintColor_;
    bool lightingEdited_ = false;
    bool loadingLighting_ = false;
    int lastLitBrightness_ = 6;
    QElapsedTimer previewClock_;
    LightingSchedule lightingSchedule_;
    LightingSchedule draftLightingSchedule_;
    std::optional<LightingSchedule::Period> manualLightingPeriod_;
    std::optional<LightingSchedule::Period> receiverLightingPeriod_;
    QElapsedTimer scheduleRetryClock_;
    QColor scheduledStreamColor_;
    bool scheduledStreamActive_ = false;
    bool scheduledStreamStartFailed_ = false;

    QLabel* connection_;
    QComboBox* connectionMode_;
    QLabel* status_;
    QLabel* deviceName_;
    QLabel* pageTitle_;
    QWidget* profileActions_;
    QStackedWidget* workspace_;
    int activeLayer_ = 1;
    QByteArray chosenAction_;
    QLabel* choiceLabel_;
    QComboBox* modifierOne_;
    QComboBox* modifierTwo_;
    QLabel* assignment_;
    QPushButton* assignKeyButton_;
    QPushButton* writeLayerButton_;
    QWidget* keyCatalog_;
    QHash<int, QPushButton*> keys_;
    QButtonGroup* effects_;
    QComboBox* direction_;
    QSlider* brightness_;
    QSlider* speed_;
    QCheckBox* singleColor_;
    QPushButton* colorSample_;
    QPushButton* writeLightingButton_;
    QLineEdit* hexColor_;
    std::array<QSpinBox*, 3> colorChannels_;
    ColorWheel* colorWheel_;
    QLabel* colorTitle_;
    QLabel* previewNote_;
    QHash<int, QPushButton*> ledKeys_;
    QComboBox* macroSlot_;
    MacroEditor* macroEditor_;
    QPushButton* writeMacro_;
    ScreenEditor* screenEditor_;
    QPushButton* syncClockButton_;
    QPushButton* uploadDisplayButton_;
    QLabel* screenConnectionHint_;
    QPushButton* resetButton_;
    QLabel* deviceInfo_;
    QPlainTextEdit* connectionLog_;
    QWidget* deviceControls_;
    QComboBox* sleep_;
};
