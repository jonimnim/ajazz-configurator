#pragma once

#include "models/mk87/keyboard.h"

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QWidget>
#include <array>
#include <functional>

class ColorWheel;
class ScreenEditor;
class QButtonGroup;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class MacroEditor;
class QPushButton;
class QProcess;
class QSpinBox;
class QSlider;
class QStackedWidget;

class MainWindow final : public QWidget {
public:
    explicit MainWindow(bool demo);
    void closeForExit();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* keysPage();
    QWidget* lightingPage();
    QWidget* macrosPage();
    QWidget* screenPage();
    QWidget* devicePage();
    QWidget* keyboardGrid(QHash<int, QPushButton*>& buttons, const std::function<void(int)>& click);
    void connectKeyboard(bool allowAuthorization = true);
    void requestHidAccess(const HidPermissionRequired& permission, const std::function<void()>& retry);
    void perform(const std::function<void()>& operation);
    void loadLightingControls();
    void syncColorControls(bool updateHex = true);
    void markLightingEdited();
    void refreshLiveColors();
    void paintLightingKey(int slot, const QColor& color);
    void setLightingColor(const QColor& color, bool updateHex = true);
    void selectLightingEffect(int mode);
    QByteArray lightingControls() const;
    void writeLighting();
    void updateKeys();
    void updateColors();
    void loadMacroEditor();
    void uploadDisplay(bool allowAuthorization = true);
    void loadProfile();
    void saveProfile();

    bool demo_;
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
    QWidget* deviceControls_;
    QComboBox* sleep_;
};
