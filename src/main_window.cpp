#include "main_window.h"
#include "core/autostart.h"
#include "models/mk87/layout.h"
#include "models/mk87/lighting_preview.h"
#include "models/mk87/actions.h"
#include "models/mk87/display.h"
#include "widgets/color_wheel.h"
#include "widgets/key_tester.h"
#include "widgets/macro_editor.h"
#include "widgets/screen_editor.h"
#include "widgets/preferences.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QTextDocument>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QProcess>
#include <QThread>
#include <QTimeEdit>
#include <QTimer>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSlider>
#include <QStackedWidget>
#include <QTabWidget>
#include <QSystemTrayIcon>
#include <QStyleHints>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace {

QPushButton* button(const QString& text, QWidget* parent, const std::function<void()>& clicked) {
    auto* widget = new QPushButton(text, parent);
    QObject::connect(widget, &QPushButton::clicked, parent, clicked);
    return widget;
}

QColor colorAt(const QByteArray& buffer, int offset) {
    return QColor(byteAt(buffer, offset), byteAt(buffer, offset + 1), byteAt(buffer, offset + 2));
}

void showColor(QPushButton* colorButton, const QColor& color) {
    const auto textColor = qGray(color.rgb()) < 128 ? "#ffffff" : "#121724";
    colorButton->setStyleSheet(QString("background: %1; color: %2;").arg(color.name(), textColor));
}

QByteArray decodeHex(const QJsonObject& object, const QString& field, int length) {
    const auto text = object.value(field).toString().toLatin1();
    const auto decoded = QByteArray::fromHex(text);
    if (decoded.size() != length || decoded.toHex() != text.toLower())
        throw std::runtime_error("Не удалось прочитать профиль MK87.");
    return decoded;
}

QLabel* label(const QString& text, const char* style, QWidget* parent) {
    auto* widget = new QLabel(text, parent);
    widget->setObjectName(style);
    return widget;
}

QWidget* panel(QWidget* parent, QVBoxLayout*& layout) {
    auto* widget = new QWidget(parent);
    widget->setObjectName("panel");
    layout = new QVBoxLayout(widget);
    layout->setContentsMargins(15, 14, 15, 14);
    layout->setSpacing(10);
    return widget;
}

int normalizedLightingMode(int mode) {
    if (mode == 20 || mode == 21)
        return 128;
    return mode == 128 || (mode >= 0 && mode <= 19) ? mode : 0;
}

QStringList effectNames() {
    return {ui("Выключено"), ui("Постоянный цвет"), ui("Бегущая точка"), ui("Бегущая тень"),
            ui("Звёзды"), ui("Снег"), ui("Цветение"), ui("Дыхание"), ui("Цикл спектра"),
            ui("Цветной фонтан"), ui("Цветные полосы"), ui("Бегущая волна"), ui("Зигзаг"),
            ui("Отклик на нажатие"), ui("Двойной отклик"), ui("Расходящиеся волны"),
            ui("Поток"), ui("Горные волны"), ui("Косой дождь"), ui("Маятник")};
}

}

MainWindow::MainWindow(bool demo, QSystemTrayIcon* tray, bool allowAuthorization) : demo_(demo), tray_(tray) {
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { stopScheduledStream(); });
    setWindowTitle("AjazzConfigurator");
    resize(1320, 860);
    setMinimumSize(980, 710);
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* rail = new QWidget(this);
    rail->setObjectName("rail");
    rail->setFixedWidth(220);
    auto* railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(16, 20, 16, 18);
    railLayout->setSpacing(16);
    auto* brand = new QHBoxLayout;
    auto* mark = new QLabel(rail);
    mark->setPixmap(windowIcon().pixmap(32, 32));
    brand->addWidget(mark);
    brand->addWidget(label("AjazzConfigurator", "brand", rail), 1);
    railLayout->addLayout(brand);

    QVBoxLayout* deviceCardLayout;
    auto* deviceCard = panel(rail, deviceCardLayout);
    deviceName_ = label(ui("Клавиатура не выбрана"), "deviceName", deviceCard);
    deviceName_->setWordWrap(true);
    deviceCardLayout->addWidget(deviceName_);
    connection_ = label(ui("USB не подключён"), "connection", deviceCard);
    connection_->setWordWrap(true);
    deviceCardLayout->addWidget(connection_);
    connectionMode_ = new QComboBox(deviceCard);
    connectionMode_->addItems({ui("Авто"), ui("USB-кабель"), ui("Приёмник 2,4 ГГц")});
    connectionMode_->setAccessibleName(ui("Способ подключения"));
    deviceCardLayout->addWidget(connectionMode_);
    deviceCardLayout->addWidget(button(demo_ ? ui("Перезапустить демо") : ui("Подключить"), deviceCard,
                                       [this] { connectKeyboard(); }));
    railLayout->addWidget(deviceCard);

    const QStringList sections{ui("Клавиши"), ui("Подсветка"), ui("Макросы"), ui("TFT-экран"), ui("Устройство")};
    auto* navigation = new QButtonGroup(this);
    auto* links = new QVBoxLayout;
    links->setSpacing(4);
    for (int index = 0; index < sections.size(); ++index) {
        auto* entry = new QPushButton(sections.at(index), rail);
        entry->setObjectName("navButton");
        entry->setCheckable(true);
        entry->setCursor(Qt::PointingHandCursor);
        navigation->addButton(entry, index);
        links->addWidget(entry);
        connect(entry, &QPushButton::clicked, this, [this, index, sections] {
            workspace_->setCurrentIndex(index);
            pageTitle_->setText(sections.at(index));
            writeLightingButton_->setVisible(index == 1);
        });
    }
    railLayout->addLayout(links);
    railLayout->addStretch();
    QVBoxLayout* profileLayout;
    profileActions_ = panel(rail, profileLayout);
    profileLayout->addWidget(label(ui("Профили"), "sectionTitle", profileActions_));
    profileLayout->addWidget(button(ui("Открыть профиль"), profileActions_, [this] { perform([this] { loadProfile(); }); }));
    profileLayout->addWidget(button(ui("Экспорт профиля"), profileActions_, [this] { perform([this] { saveProfile(); }); }));
    profileLayout->addWidget(button(ui("Сохранить в трей…"), profileActions_, [this] { perform([this] { saveNamedProfile(); }); }));
    railLayout->addWidget(profileActions_);
    root->addWidget(rail);

    auto* content = new QWidget(this);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(24, 21, 24, 14);
    contentLayout->setSpacing(12);
    pageTitle_ = label(sections.at(1), "title", content);
    contentLayout->addWidget(pageTitle_);
    workspace_ = new QStackedWidget(content);
    for (auto* page : {keysPage(), lightingPage(), macrosPage(), screenPage(), devicePage()}) {
        auto* scroll = new QScrollArea(workspace_);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        connect(scroll->verticalScrollBar(), &QScrollBar::rangeChanged, scroll, [scroll](int minimum, int maximum) {
            scroll->setVerticalScrollBarPolicy(maximum > minimum ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
        });
        scroll->setWidget(page);
        workspace_->addWidget(scroll);
    }
    navigation->button(1)->setChecked(true);
    workspace_->setCurrentIndex(1);
    contentLayout->addWidget(workspace_, 1);

    writeLightingButton_ = button(ui("Записать подсветку"), content, [this] {
        perform([this] { writeLighting(); });
        updateScheduledLighting();
    });
    writeLightingButton_->setObjectName("primary");
    writeLightingButton_->setEnabled(false);
    contentLayout->addWidget(writeLightingButton_, 0, Qt::AlignRight);

    status_ = label({}, "status", content);
    status_->setWordWrap(true);
    contentLayout->addWidget(status_);
    root->addWidget(content, 1);
    connectKeyboard(allowAuthorization);
    auto* deviceTimer = new QTimer(this);
    connect(deviceTimer, &QTimer::timeout, this, [this] { pollDevice(); });
    deviceTimer->start(60000);
    auto* scheduleTimer = new QTimer(this);
    connect(scheduleTimer, &QTimer::timeout, this, [this] { updateScheduledLighting(); });
    scheduleTimer->start(2000);
    auto* lightingTimer = new QTimer(this);
    connect(lightingTimer, &QTimer::timeout, this, [this] { refreshLiveColors(); });
    lightingTimer->start(300);
    auto* previewTimer = new QTimer(this);
    connect(previewTimer, &QTimer::timeout, this, [this] {
        const int mode = effects_->checkedId();
        if (lightingEdited_ && mode >= 2 && mode <= 19 && brightness_->value() > 1
            && isEnabled() && isVisible() && workspace_->currentIndex() == 1)
            updateColors();
    });
    previewTimer->start(75);
    const auto refreshTheme = [this] {
        if (QSettings().value("interface/theme", 0).toInt() != 2)
            return;
        applyTheme(2);
        updateKeys();
        updateColors();
    };
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, refreshTheme, Qt::QueuedConnection);
#else
    connect(qApp, &QGuiApplication::paletteChanged, this, refreshTheme, Qt::QueuedConnection);
#endif
}

void MainWindow::closeForExit() {
    exiting_ = true;
    close();
    QCoreApplication::quit();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!exiting_ && !isEnabled()) {
        event->ignore();
        return;
    }
    if (!exiting_ && QSystemTrayIcon::isSystemTrayAvailable()) {
        event->ignore();
        hide();
        return;
    }
    stopScheduledStream();
    QWidget::closeEvent(event);
}

QWidget* MainWindow::keyboardGrid(QHash<int, QPushButton*>& buttons, const std::function<void(int)>& click) {
    auto* widget = new QWidget(this);
    widget->setObjectName("keyboardDeck");
    auto* grid = new QGridLayout(widget);
    grid->setContentsMargins(13, 13, 13, 13);
    grid->setSpacing(4);
    int rowIndex = 0;
    for (const auto& row : keyRows()) {
        int column = 0;
        for (const auto& key : row) {
            if (key.slot >= 0) {
                auto* item = button(QString::fromUtf8(key.name), widget, [click, key] { click(key.slot); });
                item->setObjectName("keycap");
                item->setMinimumHeight(38);
                item->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
                buttons.insert(key.slot, item);
                grid->addWidget(item, rowIndex, column, 1, key.width);
            }
            column += key.width;
        }
        if (rowIndex == 0) {
            auto* screen = label("TFT", "keyboardScreen", widget);
            screen->setAlignment(Qt::AlignCenter);
            screen->setToolTip(ui("Экран клавиатуры"));
            grid->addWidget(screen, rowIndex, column, 1, 12);
        }
        ++rowIndex;
    }
    for (int column = 0; column < grid->columnCount(); ++column)
        grid->setColumnStretch(column, 1);
    return widget;
}

QWidget* MainWindow::keysPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    auto* options = new QHBoxLayout;
    auto* layers = new QButtonGroup(page);
    for (const auto& name : {ui("Обычный слой"), ui("Слой Fn")}) {
        const int index = layers->buttons().size();
        auto* select = new QPushButton(name, page);
        select->setObjectName("effectButton");
        select->setCheckable(true);
        layers->addButton(select, index);
        select->setChecked(index == activeLayer_);
        connect(select, &QPushButton::clicked, this, [this, index] { activeLayer_ = index; updateKeys(); });
        options->addWidget(select);
    }
    options->addStretch();
    layout->addLayout(options);
    layout->addWidget(keyboardGrid(keys_, [this](int slot) { selectedKey_ = slot; updateKeys(); }));

    assignment_ = label({}, "sectionTitle", page);
    layout->addWidget(assignment_);
    auto* catalog = new QTabWidget(page);
    keyCatalog_ = catalog;
    catalog->setObjectName("keyCatalog");
    catalog->setMinimumHeight(275);
    catalog->setMaximumHeight(320);
    auto choose = [this](const QByteArray& entry) {
        chosenAction_ = entry;
        choiceLabel_->setText(ui("Выбрано: ") + describeEntry(entry));
    };
    auto addTiles = [&](const QString& name, const QVector<KeyAction>& actions, int columns) {
        auto* tiles = new QWidget(catalog);
        auto* grid = new QGridLayout(tiles);
        grid->setContentsMargins(10, 10, 10, 10);
        for (int index = 0; index < actions.size(); ++index) {
            const auto action = actions.at(index);
            auto* tile = button(action.name, tiles, [choose, action] { choose(action.entry); });
            tile->setObjectName("effectButton");
            tile->setToolTip(action.name);
            grid->addWidget(tile, index / columns, index % columns);
        }
        grid->setRowStretch((actions.size() + columns - 1) / columns, 1);
        auto* scroll = new QScrollArea(catalog);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidgetResizable(true);
        scroll->setWidget(tiles);
        catalog->addTab(scroll, name);
    };
    QVector<KeyAction> basic, extended;
    for (int usage = 4; usage <= 56; ++usage) {
        if (usage >= 40 && usage <= 44)
            continue;
        basic.append({usageName(usage), keyEntry(2, 0, usage)});
    }
    for (const auto& row : keyRows())
        for (const auto& key : row)
            if (key.slot >= 0 && key.slot != 85 && (key.usage < 4 || key.usage > 56 || (key.usage >= 40 && key.usage <= 44)))
                extended.append({usageName(key.usage), keyEntry(2, 0, key.usage)});
    for (const int usage : {70, 71, 72, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99})
        extended.append({usageName(usage), keyEntry(2, 0, usage)});
    addTiles(ui("Базовые"), basic, 10);
    addTiles(ui("Расширенные"), extended, 10);
    addTiles(ui("Мышь и медиа"), specialKeyActions(), 4);
    addTiles(ui("Функции MK87"), firmwareKeyActions(), 3);
    auto* macroPane = new QWidget(catalog);
    auto* macroOptions = new QHBoxLayout(macroPane);
    auto* macro = new QComboBox(macroPane);
    for (int index = 1; index <= 100; ++index)
        macro->addItem(QString(ui("Макрос %1")).arg(index));
    auto* playback = new QComboBox(macroPane);
    playback->addItems({ui("Один раз"), ui("Повторить заданное число раз"), ui("До повторного нажатия")});
    auto* repetitions = new QSpinBox(macroPane);
    repetitions->setRange(1, 255);
    repetitions->setEnabled(false);
    connect(playback, qOverload<int>(&QComboBox::currentIndexChanged), repetitions,
            [repetitions](int index) { repetitions->setEnabled(index == 1); });
    macroOptions->addWidget(macro);
    macroOptions->addWidget(playback);
    macroOptions->addWidget(repetitions);
    macroOptions->addWidget(button(ui("Выбрать макрос"), macroPane, [choose, macro, playback, repetitions] {
        const int mode = playback->currentIndex();
        choose(keyEntry(6, macro->currentIndex(), mode, mode == 1 ? repetitions->value() : 0));
    }));
    macroOptions->addStretch();
    catalog->addTab(macroPane, ui("Макросы"));

    auto* editor = new QHBoxLayout;
    choiceLabel_ = label({}, "muted", page);
    editor->addWidget(choiceLabel_, 1);
    auto* modifiers = new QHBoxLayout;
    modifierOne_ = new QComboBox(page);
    modifierTwo_ = new QComboBox(page);
    for (auto* modifier : {modifierOne_, modifierTwo_}) {
        modifier->addItem(ui("Без модификатора"), 0);
        for (int usage = 224; usage <= 231; ++usage)
            modifier->addItem(usageName(usage), usage);
        modifiers->addWidget(modifier);
    }
    modifiers->addStretch();
    layout->addLayout(modifiers);
    assignKeyButton_ = button(ui("Назначить"), page, [this] {
        auto entry = chosenAction_;
        if (entry.size() != 4)
            return;
        int first = modifierOne_->currentData().toInt();
        int second = modifierTwo_->currentData().toInt();
        if (first == 0)
            std::swap(first, second);
        if (first != 0) {
            if (byteAt(entry, 0) != 2 || first == second || byteAt(entry, 2) >= 224) {
                status_->setText(ui("Для сочетания выберите обычную клавишу и разные модификаторы."));
                return;
            }
            entry = keyEntry(7, first, second, byteAt(entry, 2));
        }
        if (entry == keyEntry(13, 0, 0, 1)
            && QMessageBox::question(this, ui("Заводской сброс"),
                   ui("Эта клавиша сможет сбросить настройки устройства. Назначить её?")) != QMessageBox::Yes)
            return;
        edited_.layers[activeLayer_].replace(selectedKey_ * 4, 4, entry);
        updateKeys();
        status_->setText(ui("Назначение подготовлено. Нажмите «Записать слой»."));
    });
    editor->addWidget(assignKeyButton_);
    writeLayerButton_ = button(ui("Записать слой"), page, [this] {
        perform([this] {
            const int layer = activeLayer_;
            baseline_.layers[layer] = keyboard_->applyLayer(layer == 1, baseline_.layers[layer], edited_.layers[layer]);
            edited_.layers[layer] = baseline_.layers[layer];
            updateKeys();
            status_->setText(ui("Слой сохранён и проверен чтением из клавиатуры."));
        });
    });
    writeLayerButton_->setObjectName("primary");
    editor->addWidget(writeLayerButton_);
    layout->addLayout(editor);
    layout->addWidget(catalog);
    layout->addStretch();
    return page;
}

void MainWindow::updateKeys() {
    const auto& matrix = edited_.layers[activeLayer_];
    if (matrix.isEmpty())
        return;
    const bool readOnly = keyboard_ && keyboard_->viaReceiver() && activeLayer_ == 1;
    assignKeyButton_->setEnabled(!readOnly);
    writeLayerButton_->setEnabled(!readOnly);
    keyCatalog_->setEnabled(!readOnly);
    modifierOne_->setEnabled(!readOnly);
    modifierTwo_->setEnabled(!readOnly);
    for (auto it = keys_.cbegin(); it != keys_.cend(); ++it) {
        const int slot = it.key();
        it.value()->setEnabled(slot != 85 && (activeLayer_ == 0 || slot < 1 || slot > 12));
        it.value()->setStyleSheet(slot == selectedKey_
            ? (darkTheme() ? "border: 1px solid #64e6c6; background: #24463f;"
                           : "border: 1px solid #258c71; background: #cceee4;") : "");
        it.value()->setToolTip(describeEntry(matrix.mid(slot * 4, 4)));
    }
    if (selectedKey_ == 85 || (activeLayer_ == 1 && selectedKey_ >= 1 && selectedKey_ <= 12)) {
        selectedKey_ = 42;
        keys_.value(selectedKey_)->setStyleSheet(darkTheme() ? "border: 1px solid #64e6c6; background: #24463f;"
                                                      : "border: 1px solid #258c71; background: #cceee4;");
    }
    const auto entry = matrix.mid(selectedKey_ * 4, 4);
    assignment_->setText((activeLayer_ == 1 ? QStringLiteral("Fn + ") : QString{}) +
                         keys_.value(selectedKey_)->text() + "  →  " + describeEntry(entry));
    const bool chord = byteAt(entry, 0) == 7;
    chosenAction_ = chord ? keyEntry(2, 0, byteAt(entry, 3)) : entry;
    choiceLabel_->setText(readOnly ? ui("Слой Fn по 2,4 ГГц доступен только для чтения. Подключите кабель для записи.")
                                   : ui("Выбрано: ") + describeEntry(chosenAction_));
    modifierOne_->setCurrentIndex(std::max(0, modifierOne_->findData(chord ? byteAt(entry, 1) : 0)));
    modifierTwo_->setCurrentIndex(std::max(0, modifierTwo_->findData(chord ? byteAt(entry, 2) : 0)));
}

QWidget* MainWindow::lightingPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    layout->setSpacing(13);

    previewNote_ = label(ui("Предпросмотр"), "muted", page);
    previewNote_->setWordWrap(true);
    layout->addWidget(previewNote_);
    layout->addWidget(keyboardGrid(ledKeys_, [this](int slot) {
        paintLightingKey(slot, paintColor_);
        selectLightingEffect(128);
    }));

    auto* settings = new QHBoxLayout;
    settings->setSpacing(12);
    QVBoxLayout* effectsLayout;
    auto* effectsPanel = panel(page, effectsLayout);
    effectsLayout->addWidget(label(ui("Эффекты"), "sectionTitle", effectsPanel));
    effects_ = new QButtonGroup(effectsPanel);

    const QStringList shortNames{ui("Выкл."), ui("Статика"), ui("Точка"), ui("Тень"), ui("Звёзды"), ui("Снег"), ui("Цветы"), ui("Дыхание"),
                                  ui("Спектр"), ui("Фонтан"), ui("Полосы"), ui("Волна"), ui("Зигзаг"), ui("Отклик"),
                                  ui("Двойной"), ui("Волны"), ui("Поток"), ui("Горы"), ui("Дождь"), ui("Маятник"), ui("Свои цвета")};
    const auto fullNames = effectNames();
    auto* effectGrid = new QGridLayout;
    effectGrid->setSpacing(5);
    for (int index = 0; index < shortNames.size(); ++index) {
        const int mode = index < fullNames.size() ? index : 128;
        auto* preset = new QPushButton(shortNames.at(index), effectsPanel);
        preset->setObjectName("effectButton");
        preset->setCheckable(true);
        preset->setCursor(Qt::PointingHandCursor);
        preset->setToolTip(mode == 128 ? ui("Цвет каждой клавиши") : fullNames.at(index));
        preset->setAccessibleName(preset->toolTip());
        preset->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        effects_->addButton(preset, mode);
        connect(preset, &QPushButton::clicked, this, [this, mode] { selectLightingEffect(mode); });
        effectGrid->addWidget(preset, index / 4, index % 4, 1, mode == 128 ? 4 : 1);
    }
    for (int index = 0; index < 4; ++index)
        effectGrid->setColumnStretch(index, 1);
    effects_->button(1)->setChecked(true);
    effectsLayout->addLayout(effectGrid);
    effectsLayout->addStretch();
    settings->addWidget(effectsPanel, 5);

    QVBoxLayout* levelsLayout;
    auto* levelsPanel = panel(page, levelsLayout);
    levelsLayout->addWidget(label(ui("Параметры"), "sectionTitle", levelsPanel));
    singleColor_ = new QCheckBox(ui("Один цвет"), levelsPanel);
    connect(singleColor_, &QCheckBox::toggled, this, [this] { markLightingEdited(); });
    levelsLayout->addWidget(singleColor_);

    auto addSlider = [this, levelsPanel, levelsLayout](const QString& name, int initial, bool brightness) {
        auto* row = new QHBoxLayout;
        row->addWidget(label(name, "muted", levelsPanel), 1);
        auto* value = label(QString::number(initial), "value", levelsPanel);
        row->addWidget(value);
        levelsLayout->addLayout(row);
        auto* slider = new QSlider(Qt::Horizontal, levelsPanel);
        slider->setAccessibleName(name);
        slider->setRange(1, 6);
        slider->setValue(initial);
        connect(slider, &QSlider::valueChanged, this, [this, value, brightness](int level) {
            value->setText(brightness && level == 1 ? ui("Выкл.") : QString::number(level));
            if (brightness && level > 1)
                lastLitBrightness_ = level;
            markLightingEdited();
        });
        levelsLayout->addWidget(slider);
        return slider;
    };
    brightness_ = addSlider(ui("Яркость"), 6, true);
    speed_ = addSlider(ui("Скорость"), 3, false);
    speed_->setEnabled(false);
    levelsLayout->addWidget(label(ui("Направление"), "muted", levelsPanel));
    direction_ = new QComboBox(levelsPanel);
    direction_->addItems({ui("Вправо"), ui("Влево"), ui("Вверх"), ui("Вниз")});
    direction_->setAccessibleName(ui("Направление"));
    connect(direction_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { markLightingEdited(); });
    levelsLayout->addWidget(direction_);
    levelsLayout->addStretch();
    settings->addWidget(levelsPanel, 3);

    QVBoxLayout* colorLayout;
    auto* colorPanel = panel(page, colorLayout);
    colorTitle_ = label(ui("Цвет эффекта"), "sectionTitle", colorPanel);
    colorLayout->addWidget(colorTitle_);
    auto* colorLine = new QHBoxLayout;
    hexColor_ = new QLineEdit(colorPanel);
    hexColor_->setAccessibleName("HEX");
    hexColor_->setMaxLength(7);
    hexColor_->setValidator(new QRegularExpressionValidator(QRegularExpression("#?[0-9A-Fa-f]{6}"), hexColor_));
    connect(hexColor_, &QLineEdit::textEdited, this, [this](const QString& text) {
        if (hexColor_->hasAcceptableInput())
            setLightingColor(QColor(text.startsWith('#') ? text : '#' + text), false);
    });
    connect(hexColor_, &QLineEdit::editingFinished, this, [this] {
        auto text = hexColor_->text();
        if (!text.startsWith('#'))
            text.prepend('#');
        const QColor color(text);
        if (color.isValid())
            setLightingColor(color);
        else
            syncColorControls();
    });
    colorLine->addWidget(hexColor_, 1);
    colorSample_ = button({}, colorPanel, [this] {
        const QColor color = QColorDialog::getColor(effects_->checkedId() == 128 ? paintColor_ : effectColor_, this);
        if (color.isValid())
            setLightingColor(color);
    });
    colorSample_->setFixedWidth(35);
    colorSample_->setAccessibleName(ui("Открыть палитру"));
    colorSample_->setToolTip(ui("Открыть палитру"));
    colorLine->addWidget(colorSample_);
    colorLayout->addLayout(colorLine);

    auto* channels = new QHBoxLayout;
    const QStringList channelNames{"R", "G", "B"};
    for (std::size_t channel = 0; channel < colorChannels_.size(); ++channel) {
        auto* input = new QSpinBox(colorPanel);
        input->setRange(0, 255);
        input->setButtonSymbols(QAbstractSpinBox::NoButtons);
        input->setAccessibleName(channelNames.at(int(channel)));
        input->setAlignment(Qt::AlignCenter);
        colorChannels_[channel] = input;
        channels->addWidget(label(channelNames.at(int(channel)), "muted", colorPanel));
        channels->addWidget(input, 1);
        connect(input, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
            setLightingColor(QColor(colorChannels_[0]->value(), colorChannels_[1]->value(), colorChannels_[2]->value()));
        });
    }
    colorLayout->addLayout(channels);

    colorWheel_ = new ColorWheel(colorPanel);
    colorWheel_->colorEdited = [this](const QColor& color) { setLightingColor(color); };
    colorLayout->addWidget(colorWheel_, 1);
    colorLayout->addWidget(button(ui("Залить все клавиши"), colorPanel, [this] {
        const auto color = effects_->checkedId() == 128 ? paintColor_ : effectColor_;
        paintColor_ = color;
        for (auto it = ledKeys_.cbegin(); it != ledKeys_.cend(); ++it)
            paintLightingKey(it.key(), color);
        selectLightingEffect(128);
    }));
    settings->addWidget(colorPanel, 3);
    layout->addLayout(settings);
    layout->addWidget(lightingSchedulePanel(page));
    layout->addStretch();
    paintColor_ = QColor("#5fe0c3");
    effectColor_ = Qt::white;
    syncColorControls();
    return page;
}

QWidget* MainWindow::lightingSchedulePanel(QWidget* parent) {
    QSettings settings;
    settings.beginGroup(demo_ ? "demoLightingSchedule" : "lightingSchedule");
    lightingSchedule_.enabled = settings.value("enabled", false).toBool();
    const auto readTime = [&settings](const char* key, const QTime& fallback) {
        const auto value = settings.value(key).toTime();
        return value.isValid() ? value : fallback;
    };
    const auto readColor = [&settings](const char* key, const QColor& fallback) {
        const QColor value(settings.value(key).toString());
        return value.isValid() ? value : fallback;
    };
    lightingSchedule_.dayStart = readTime("dayStart", lightingSchedule_.dayStart);
    lightingSchedule_.nightStart = readTime("nightStart", lightingSchedule_.nightStart);
    lightingSchedule_.dayColor = readColor("dayColor", lightingSchedule_.dayColor);
    lightingSchedule_.nightColor = readColor("nightColor", lightingSchedule_.nightColor);
    lightingSchedule_.enabled = lightingSchedule_.enabled && lightingSchedule_.dayStart != lightingSchedule_.nightStart;
    draftLightingSchedule_ = lightingSchedule_;

    QVBoxLayout* layout;
    auto* widget = panel(parent, layout);
    layout->addWidget(label(ui("Подсветка по времени суток"), "sectionTitle", widget));
    auto* enabled = new QCheckBox(ui("Менять цвет по расписанию"), widget);
    enabled->setChecked(lightingSchedule_.enabled);
    connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
        draftLightingSchedule_.enabled = checked;
        updateLightingWriteButton();
    });
    layout->addWidget(enabled);

    auto* form = new QFormLayout;
    const auto addPeriod = [this, widget, form](const QString& name, QTime& start, QColor& color) {
        auto* row = new QHBoxLayout;
        auto* time = new QTimeEdit(start, widget);
        time->setDisplayFormat("HH:mm");
        time->setAccessibleName(name);
        connect(time, &QTimeEdit::timeChanged, this, [this, &start](const QTime& value) {
            start = value;
            updateLightingWriteButton();
        });
        auto* swatch = new QPushButton(color.name().toUpper(), widget);
        swatch->setAccessibleName(ui("Выбрать цвет для периода «%1»").arg(name));
        showColor(swatch, color);
        connect(swatch, &QPushButton::clicked, this, [this, swatch, &color] {
            const auto selected = QColorDialog::getColor(color, this);
            if (selected.isValid()) {
                color = selected;
                swatch->setText(color.name().toUpper());
                showColor(swatch, color);
                updateLightingWriteButton();
            }
        });
        row->addWidget(time);
        row->addWidget(swatch);
        row->addStretch();
        form->addRow(name, row);
    };
    addPeriod(ui("День"), draftLightingSchedule_.dayStart, draftLightingSchedule_.dayColor);
    addPeriod(ui("Ночь"), draftLightingSchedule_.nightStart, draftLightingSchedule_.nightColor);
    layout->addLayout(form);

    auto* hint = new QLabel(ui("Переход по USB плавный. Через приёмник цвет меняется только в заданное время. Расписание работает по местному времени, пока приложение запущено."), widget);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    return widget;
}

void MainWindow::selectLightingEffect(int mode) {
    auto* effect = effects_->button(mode);
    if (!effect)
        effect = effects_->button(0);
    effect->setChecked(true);
    previewClock_.restart();
    const int selected = effects_->checkedId();
    const bool custom = selected == 128;
    if (!loadingLighting_ && mode != 0 && brightness_->value() == 1
        && byteAt(baseline_.lighting, 0) == 0)
        brightness_->setValue(lastLitBrightness_);
    singleColor_->setEnabled(!custom);
    speed_->setEnabled(selected >= 2 && selected <= 19);
    syncColorControls();
    markLightingEdited();
}

void MainWindow::markLightingEdited() {
    if (loadingLighting_)
        return;
    if (baseline_.lighting.size() != 16)
        return;
    const auto draft = lightingControls();
    const auto& saved = baseline_.lighting;
    const int savedMode = normalizedLightingMode(byteAt(saved, 0));
    const auto clampLevel = [](int level) { return std::clamp(level, 1, 6); };
    lightingEdited_ = edited_.colors != baseline_.colors
        || byteAt(draft, 0) != savedMode
        || draft.mid(1, 3) != saved.mid(1, 3)
        || draft.at(8) != saved.at(8)
        || byteAt(draft, 9) != (savedMode == 0 ? 1 : clampLevel(byteAt(saved, 9)))
        || byteAt(draft, 10) != clampLevel(byteAt(saved, 10))
        || byteAt(draft, 11) != (byteAt(saved, 11) <= 3 ? byteAt(saved, 11) : 0);
    updateLightingWriteButton();
    updateColors();
}

void MainWindow::updateLightingWriteButton() {
    writeLightingButton_->setEnabled(keyboard_ && (lightingEdited_ || draftLightingSchedule_ != lightingSchedule_));
}

bool MainWindow::showsSolidLighting() const {
    return effects_->checkedId() == 1 && singleColor_->isChecked();
}

void MainWindow::refreshLiveColors() {
    if (!keyboard_ || keyboard_->viaReceiver() || scheduledStreamActive_ || edited_.liveColors.isEmpty() || showsSolidLighting()
        || lightingEdited_ || !isEnabled() || !isVisible() || workspace_->currentIndex() != 1)
        return;
    try {
        const auto frame = keyboard_->readLiveColors();
        if (frame != edited_.liveColors) {
            edited_.liveColors = frame;
            updateColors();
        }
    } catch (const std::exception&) {
        edited_.liveColors.clear();
        previewNote_->setText(ui("Цвета устройства недоступны. Проверьте USB."));
    }
}

void MainWindow::syncColorControls(bool updateHex) {
    const bool custom = effects_->checkedId() == 128;
    const auto color = custom ? paintColor_ : effectColor_;
    colorTitle_->setText(custom ? ui("Цвет клавиш") : ui("Цвет эффекта"));
    if (updateHex)
        hexColor_->setText(color.name().toUpper());
    const std::array<int, 3> values{color.red(), color.green(), color.blue()};
    for (std::size_t channel = 0; channel < values.size(); ++channel) {
        const QSignalBlocker blocker(colorChannels_[channel]);
        colorChannels_[channel]->setValue(values[channel]);
    }
    colorWheel_->setColor(color);
    showColor(colorSample_, color);
}

void MainWindow::paintLightingKey(int slot, const QColor& color) {
    const int offset = slot * 4;
    if (colorAt(edited_.colors, offset + 1).rgb() != color.rgb())
        edited_.colors.replace(offset, 4, keyEntry(slot, color.red(), color.green(), color.blue()));
}

void MainWindow::setLightingColor(const QColor& color, bool updateHex) {
    if (effects_->checkedId() == 128) {
        paintColor_ = color;
    } else {
        effectColor_ = color;
        singleColor_->setChecked(true);
    }
    syncColorControls(updateHex);
    if (effects_->checkedId() != 128)
        markLightingEdited();
}

QByteArray MainWindow::lightingControls() const {
    auto values = edited_.lighting;
    values[0] = char(effects_->checkedId());
    values[1] = char(effectColor_.red());
    values[2] = char(effectColor_.green());
    values[3] = char(effectColor_.blue());
    values[8] = char(!singleColor_->isChecked());
    values[9] = char(effects_->checkedId() == 0 ? 1 : brightness_->value());
    values[10] = char(speed_->value());
    values[11] = char(direction_->currentIndex());
    return values;
}

void MainWindow::writeLighting() {
    const bool scheduleEdited = draftLightingSchedule_ != lightingSchedule_;
    const bool enablingSchedule = !lightingSchedule_.enabled && draftLightingSchedule_.enabled;
    const bool disablingSchedule = lightingSchedule_.enabled && !draftLightingSchedule_.enabled;
    if (scheduleEdited && draftLightingSchedule_.enabled
        && draftLightingSchedule_.dayStart == draftLightingSchedule_.nightStart) {
        status_->setText(ui("Укажите разное время начала дня и ночи."));
        return;
    }

    const bool manualEdit = lightingEdited_;
    if (manualEdit) {
        if (edited_.colors != baseline_.colors) {
            baseline_.colors = keyboard_->applyColors(baseline_.colors, edited_.colors);
            edited_.colors = baseline_.colors;
        }
        applyDeviceLighting(lightingControls());
        receiverLightingPeriod_.reset();
        scheduleRetryClock_.invalidate();
        if (lightingSchedule_.enabled)
            manualLightingPeriod_ = lightingSchedule_.periodAt(QDateTime::currentDateTime());
    }

    auto message = manualEdit ? ui("Настройки подсветки записаны.") : ui("Расписание подсветки сохранено.");
    if (scheduleEdited) {
        QSettings saved;
        saved.beginGroup(demo_ ? "demoLightingSchedule" : "lightingSchedule");
        if (enablingSchedule) {
            // Read the current device in case its lighting changed via the keyboard.
            const auto original = manualEdit ? baseline_ : keyboard_->readState();
            saved.setValue("previousEffect", original.lighting);
            saved.setValue("previousColors", original.colors);
        }
        if (disablingSchedule && !manualEdit) {
            auto effect = saved.value("previousEffect").toByteArray();
            const auto colors = saved.value("previousColors").toByteArray();
            if (effect.size() == 16 && colors.size() == 512) {
                const auto current = keyboard_->readState();
                baseline_.colors = current.colors == colors ? colors : keyboard_->applyColors(current.colors, colors);
                edited_.colors = baseline_.colors;
                const int mode = byteAt(effect, 0);
                if (mode == 20 || mode == 21)
                    effect[0] = char(128);
                effect[9] = char(std::clamp(byteAt(effect, 9), 1, 6));
                effect[10] = char(std::clamp(byteAt(effect, 10), 1, 6));
                applyDeviceLighting(effect);
                message = ui("Расписание отключено. Прежняя подсветка восстановлена.");
            } else {
                message = ui("Расписание отключено. Снимок прежней подсветки отсутствует.");
            }
        }
        if (disablingSchedule) {
            saved.remove("previousEffect");
            saved.remove("previousColors");
        }
        saved.setValue("enabled", draftLightingSchedule_.enabled);
        saved.setValue("dayStart", draftLightingSchedule_.dayStart);
        saved.setValue("nightStart", draftLightingSchedule_.nightStart);
        saved.setValue("dayColor", draftLightingSchedule_.dayColor.name());
        saved.setValue("nightColor", draftLightingSchedule_.nightColor.name());
        saved.sync();
        if (saved.status() != QSettings::NoError) {
            status_->setText(ui("Не удалось сохранить расписание подсветки."));
            return;
        }
        lightingSchedule_ = draftLightingSchedule_;
        manualLightingPeriod_.reset();
        receiverLightingPeriod_.reset();
        scheduleRetryClock_.invalidate();
        scheduledStreamStartFailed_ = false;
        if (manualEdit && lightingSchedule_.enabled)
            manualLightingPeriod_ = lightingSchedule_.periodAt(QDateTime::currentDateTime());
        updateLightingWriteButton();
    }
    status_->setText(message);
}

void MainWindow::applyDeviceLighting(const QByteArray& values) {
    baseline_.lighting = keyboard_->applyLighting(values);
    if (scheduledStreamActive_)
        QSettings().remove(demo_ ? "demoStreamRestoreEffect" : "streamRestoreEffect");
    scheduledStreamActive_ = false;
    edited_.lighting = baseline_.lighting;
    edited_.liveColors.clear();
    loadLightingControls();
    if (!showsSolidLighting()) {
        try {
            edited_.liveColors = keyboard_->readLiveColors();
        } catch (const std::exception&) {
            // The saved settings can still be previewed without a live frame.
        }
    }
    updateColors();
}

void MainWindow::updateScheduledLighting() {
    if (!lightingSchedule_.enabled || !keyboard_ || !deviceResponding_ || !isEnabled() || QApplication::activeModalWidget())
        return;
    const bool pending = lightingEdited_ || draftLightingSchedule_ != lightingSchedule_;
    if (pending && (!scheduledStreamActive_ || !scheduledStreamColor_.isValid()))
        return;
    const auto now = QDateTime::currentDateTime();
    const auto period = lightingSchedule_.periodAt(now);
    if (manualLightingPeriod_ == period || (scheduleRetryClock_.isValid() && !scheduleRetryClock_.hasExpired(60000)))
        return;

    auto values = baseline_.lighting;
    if (byteAt(values, 9) <= 1 || byteAt(values, 9) > 6)
        values[9] = char(lastLitBrightness_);
    values[10] = char(std::clamp(byteAt(values, 10), 1, 6));
    try {
        if (keyboard_->viaReceiver()) {
            if (receiverLightingPeriod_ == period)
                return;
            const auto color = period.second ? lightingSchedule_.dayColor : lightingSchedule_.nightColor;
            values[0] = 1;
            values[1] = char(color.red());
            values[2] = char(color.green());
            values[3] = char(color.blue());
            values[8] = 0;
            if (values != baseline_.lighting)
                applyDeviceLighting(values);
            receiverLightingPeriod_ = period;
            status_->setText(ui("Цвет по расписанию применён: %1.").arg(color.name().toUpper()));
        } else {
            if (scheduledStreamStartFailed_)
                return;
            const auto color = pending ? scheduledStreamColor_ : lightingSchedule_.colorAt(now);
            const auto scale = byteAt(values, 9) - 1;
            const bool starting = !scheduledStreamActive_;
            if (starting) {
                QSettings settings;
                settings.setValue(demo_ ? "demoStreamRestoreEffect" : "streamRestoreEffect", baseline_.lighting);
                settings.sync();
                if (settings.status() != QSettings::NoError)
                    throw std::runtime_error("Не удалось сохранить эффект перед запуском USB-подсветки.");
                // An uncertain mode write must be recovered on reconnect instead of repeated by the timer.
                scheduledStreamStartFailed_ = true;
                keyboard_->startLightingFrames(values);
                scheduledStreamStartFailed_ = false;
                scheduledStreamActive_ = true;
            }
            // The MK87 stops showing streamed frames after about five seconds without input.
            keyboard_->sendLightingFrame(color.red() * scale / 5, color.green() * scale / 5, color.blue() * scale / 5);
            if (starting || color != scheduledStreamColor_) {
                scheduledStreamColor_ = color;
                updateColors();
            }
            if (starting)
                status_->setText(ui("Плавная подсветка по USB включена."));
        }
    } catch (const std::exception& error) {
        scheduleRetryClock_.start();
        status_->setText(ui("Не удалось применить расписание подсветки. %1").arg(ui(error.what())));
    }
}

void MainWindow::stopScheduledStream() {
    if (!scheduledStreamActive_)
        return;
    auto effect = baseline_.lighting;
    effect[9] = char(std::clamp(byteAt(effect, 9), 1, 6));
    effect[10] = char(std::clamp(byteAt(effect, 10), 1, 6));
    try {
        applyDeviceLighting(effect);
    } catch (const std::exception& error) {
        logConnection(ui("Не удалось восстановить эффект после остановки USB-подсветки. %1").arg(ui(error.what())));
    }
    scheduledStreamActive_ = false;
}

void MainWindow::loadLightingControls() {
    loadingLighting_ = true;
    const auto& data = edited_.lighting;
    const int mode = byteAt(data, 0);
    effectColor_ = colorAt(data, 1);
    direction_->setCurrentIndex(byteAt(data, 11) <= 3 ? byteAt(data, 11) : 0);
    brightness_->setValue(byteAt(data, 9));
    speed_->setValue(byteAt(data, 10));
    singleColor_->setChecked(byteAt(data, 8) == 0);
    selectLightingEffect(normalizedLightingMode(mode));
    loadingLighting_ = false;
    markLightingEdited();
}

void MainWindow::updateColors() {
    if (edited_.colors.size() != 512)
        return;

    const int mode = effects_->checkedId();
    const bool stream = scheduledStreamActive_ && scheduledStreamColor_.isValid() && !lightingEdited_;
    const bool live = !stream && !lightingEdited_ && !showsSolidLighting() && edited_.liveColors.size() == 512;
    const auto draft = live ? QByteArray{} : lightingControls();
    const auto elapsed = previewClock_.isValid() ? previewClock_.elapsed() : 0;
    if (lightingEdited_ && mode == 128)
        previewNote_->setText(ui("Выберите цвет и нажмите клавишу. Изменения ещё не записаны."));
    else if (lightingEdited_ && mode >= 2 && mode <= 19)
        previewNote_->setText(ui("Предпросмотр анимации. Изменения ещё не записаны."));
    else if (lightingEdited_)
        previewNote_->setText(ui("Изменения ещё не записаны."));
    else if (stream)
        previewNote_->setText(ui("Плавная подсветка по USB"));
    else if (live && !demo_)
        previewNote_->setText(keyboard_ && keyboard_->viaReceiver() ? ui("Снимок цветов с клавиатуры по 2,4 ГГц")
                                                                  : ui("Фактические цвета с клавиатуры"));
    else
        previewNote_->setText(ui("Предпросмотр"));
    const int level = std::clamp(byteAt(baseline_.lighting, 9), 1, 6);
    const int scale = level == 1 ? lastLitBrightness_ - 1 : level - 1;
    const auto streamColor = stream ? QColor(scheduledStreamColor_.red() * scale / 5,
                                             scheduledStreamColor_.green() * scale / 5,
                                             scheduledStreamColor_.blue() * scale / 5) : QColor{};
    for (auto it = ledKeys_.cbegin(); it != ledKeys_.cend(); ++it) {
        const QColor color = stream ? streamColor
            : live ? colorAt(edited_.liveColors, it.key() * 4 + 1)
                   : previewKeyColor(it.key(), draft, edited_.colors, elapsed);
        const int weight = 24;
        auto tint = [weight](int base, int channel) {
            return (base * (100 - weight) + channel * weight) / 100;
        };
        const bool dark = darkTheme();
        const QColor bottom = color.value() == 0 && !dark ? QColor("#e6efed")
            : QColor(tint(dark ? 29 : 220, color.red()), tint(dark ? 40 : 233, color.green()),
                     tint(dark ? 44 : 231, color.blue()));
        const auto edge = color.value() > 0 ? color.name() : QStringLiteral("#37474f");
        const auto style = QString("background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %3, stop:1 %1); border-bottom: 2px solid %2;")
            .arg(bottom.name(), edge, dark ? "#202b30" : "#f2f7f6");
        if (it.value()->styleSheet() != style)
            it.value()->setStyleSheet(style);
        it.value()->setToolTip(ui("Цвет ") + color.name().toUpper());
    }
}

QWidget* MainWindow::macrosPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    auto* controls = new QHBoxLayout;
    macroSlot_ = new QComboBox(page);
    for (int index = 1; index <= 100; ++index)
        macroSlot_->addItem(QString(ui("Макрос %1")).arg(index));
    controls->addWidget(macroSlot_);
    controls->addWidget(button(ui("Прочитать макросы"), page, [this] {
        perform([this] {
            macros_ = keyboard_->readMacros();
            loadMacroEditor();
            status_->setText(ui("Макросы прочитаны. Выберите слот."));
        });
    }));
    controls->addStretch();
    layout->addLayout(controls);
    macroEditor_ = new MacroEditor(page);
    macroEditor_->changed = [this] { macroSlot_->setEnabled(false); };
    layout->addWidget(macroEditor_, 1);
    auto* insert = new QHBoxLayout;
    insert->addStretch();
    writeMacro_ = button(ui("Записать макрос"), page, [this] {
        perform([this] {
            if (macros_.isEmpty())
                throw std::runtime_error("Сначала прочитайте макросы с клавиатуры.");
            const int index = macroSlot_->currentIndex();
            const auto macro = macroEditor_->macro();
            if (macro.isEmpty() && !macros_.at(index).isEmpty()
                && QMessageBox::question(this, ui("Очистка макроса"), ui("Удалить события из выбранного слота?")) != QMessageBox::Yes)
                return;
            auto next = macros_;
            next[index] = macro;
            keyboard_->applyMacros(macros_, next);
            macros_ = next;
            loadMacroEditor();
            status_->setText(ui("Макрос сохранён. Назначьте этот слот во вкладке «Клавиши»."));
        });
    });
    insert->addWidget(writeMacro_);
    layout->addLayout(insert);
    connect(macroSlot_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        loadMacroEditor();
    });
    layout->addWidget(button(ui("Отменить правки макроса"), page, [this] { loadMacroEditor(); }), 0, Qt::AlignLeft);
    return page;
}

void MainWindow::loadMacroEditor() {
    const bool ready = !macros_.isEmpty();
    const auto data = ready ? macros_.at(macroSlot_->currentIndex()) : QByteArray{};
    macroEditor_->load(data);
    macroEditor_->setEnabled(ready);
    writeMacro_->setEnabled(ready);
    macroSlot_->setEnabled(true);
}

QWidget* MainWindow::devicePage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    QVBoxLayout* interfaceLayout;
    auto* interfacePanel = panel(page, interfaceLayout);
    interfaceLayout->addWidget(label(ui("Интерфейс"), "sectionTitle", interfacePanel));
    auto* preferences = new QFormLayout;
    auto* theme = new QComboBox(interfacePanel);
    theme->addItems({ui("Тёмная"), ui("Светлая"), ui("Системная")});
    theme->setCurrentIndex(std::clamp(QSettings().value("interface/theme", 0).toInt(), 0, 2));
    connect(theme, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        QSettings().setValue("interface/theme", index);
        applyTheme(index);
        updateKeys();
        updateColors();
    });
    preferences->addRow(ui("Тема"), theme);
    auto* language = new QComboBox(interfacePanel);
    language->addItem(ui("Русский"), "ru");
    language->addItem("English", "en");
    language->setCurrentIndex(QSettings().value("interface/language", "ru").toString() == "en" ? 1 : 0);
    connect(language, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, language] {
        QSettings().setValue("interface/language", language->currentData());
        status_->setText(ui("Перезапустите приложение, чтобы применить язык."));
    });
    preferences->addRow(ui("Язык"), language);
    auto* startup = new QCheckBox(ui("Запускать при входе в систему"), interfacePanel);
    startup->setChecked(!demo_ && autostartEnabled());
    startup->setEnabled(!demo_);
    auto* startupMode = new QComboBox(interfacePanel);
    startupMode->addItems({ui("Открыть окно"), ui("Запустить свёрнутым")});
    startupMode->setCurrentIndex(QSettings().value("interface/startMinimized", false).toBool() ? 1 : 0);
    startupMode->setEnabled(startup->isChecked());
    connect(startup, &QCheckBox::toggled, this, [this, startup, startupMode](bool enabled) {
        if (!setAutostartEnabled(enabled)) {
            const QSignalBlocker blocker(startup);
            startup->setChecked(autostartEnabled());
            status_->setText(ui("Не удалось изменить системный автозапуск."));
        }
        startupMode->setEnabled(startup->isChecked());
    });
    connect(startupMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [](int index) {
        QSettings().setValue("interface/startMinimized", index == 1);
    });
    preferences->addRow(startup);
    preferences->addRow(ui("При автозапуске"), startupMode);
    interfaceLayout->addLayout(preferences);
    layout->addWidget(interfacePanel);

    QVBoxLayout* batteryLayout;
    auto* batteryPanel = panel(page, batteryLayout);
    batteryLayout->addWidget(label(ui("Уведомления о заряде"), "sectionTitle", batteryPanel));
    const auto batteryGroup = demo_ ? "demoBattery/" : "battery/";
    batteryNotifications_ = QSettings().value(QString(batteryGroup) + "notifyLow", false).toBool();
    batteryThreshold_ = std::clamp(QSettings().value(QString(batteryGroup) + "threshold", 10).toInt(), 1, 100);
    auto* notifyLow = new QCheckBox(ui("Сообщать о низком заряде"), batteryPanel);
    notifyLow->setChecked(batteryNotifications_);
    auto* threshold = new QSpinBox(batteryPanel);
    threshold->setRange(1, 100);
    threshold->setSuffix("%");
    threshold->setValue(batteryThreshold_);
    threshold->setEnabled(batteryNotifications_);
    connect(notifyLow, &QCheckBox::toggled, this, [this, threshold, batteryGroup](bool enabled) {
        batteryNotifications_ = enabled;
        batteryWarned_ = false;
        threshold->setEnabled(enabled);
        QSettings().setValue(QString(batteryGroup) + "notifyLow", enabled);
        updateDeviceInfo();
    });
    connect(threshold, qOverload<int>(&QSpinBox::valueChanged), this, [this, batteryGroup](int value) {
        batteryThreshold_ = value;
        QSettings().setValue(QString(batteryGroup) + "threshold", value);
        updateDeviceInfo();
    });
    auto* batterySettings = new QFormLayout;
    batterySettings->addRow(notifyLow);
    batterySettings->addRow(ui("Порог уведомления"), threshold);
    batteryLayout->addLayout(batterySettings);
    layout->addWidget(batteryPanel);

    QVBoxLayout* deviceLayout;
    deviceControls_ = panel(page, deviceLayout);
    deviceLayout->addWidget(label(ui("Клавиатура"), "sectionTitle", deviceControls_));
    deviceInfo_ = new QLabel(deviceControls_);
    deviceLayout->addWidget(deviceInfo_);

    auto* settings = new QFormLayout;
    auto* timer = new QHBoxLayout;
    sleep_ = new QComboBox(page);
    sleep_->addItem(ui("Никогда"), 0);
    for (const int minutes : {1, 10, 20, 30})
        sleep_->addItem(QString(ui("%1 мин")).arg(minutes), minutes);
    timer->addWidget(sleep_);
    timer->addWidget(button(ui("Записать"), page, [this] {
        perform([this] {
            if (sleep_->currentIndex() < 0)
                throw std::runtime_error("Выберите время сна.");
            keyboard_->setSleep(sleep_->currentData().toInt());
            status_->setText(ui("Таймер сна сохранён."));
        });
    }));
    timer->addStretch();
    settings->addRow(ui("Таймер сна"), timer);
    deviceLayout->addLayout(settings);
    resetButton_ = button(ui("Сбросить настройки клавиатуры"), deviceControls_, [this] {
        if (QMessageBox::question(this, ui("Заводской сброс"),
                   ui("Сброс удалит назначения клавиш, макросы и настройки подсветки. Продолжить?"),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        perform([this] {
            keyboard_->factoryReset();
            status_->setText(ui("Команда сброса отправлена. Переподключение…"));
            QTimer::singleShot(400, this, [this] { connectKeyboard(); });
        });
    });
    deviceLayout->addWidget(resetButton_, 0, Qt::AlignLeft);
    layout->addWidget(deviceControls_);

#ifdef Q_OS_LINUX
    if (!demo_)
        layout->addWidget(receiverPowerPanel(page));
#endif

    QVBoxLayout* firmwareLayout;
    auto* firmware = panel(page, firmwareLayout);
    firmwareLayout->addWidget(label(ui("Обновления прошивки"), "sectionTitle", firmware));
    firmwareLayout->addWidget(button(ui("Проверить у AJAZZ"), firmware, [] {
        QDesktopServices::openUrl(QUrl("https://ajazz.driveall.cn/settings"));
    }), 0, Qt::AlignLeft);
    layout->addWidget(firmware);

    QVBoxLayout* diagnosticsLayout;
    auto* diagnostics = panel(page, diagnosticsLayout);
    diagnosticsLayout->addWidget(label(ui("Диагностика"), "sectionTitle", diagnostics));
    connectionHistory_ = QSettings().value(demo_ ? "demoConnectionHistory" : "connectionHistory").toStringList();
    connectionHistory_ = connectionHistory_.mid(std::max(0, int(connectionHistory_.size()) - 200));
    connectionLog_ = new QPlainTextEdit(connectionHistory_.join('\n'), diagnostics);
    connectionLog_->setReadOnly(true);
    connectionLog_->setMaximumBlockCount(200);
    connectionLog_->setAccessibleName(ui("Журнал подключений"));
    connectionLog_->setPlaceholderText(ui("Журнал подключений"));
    connectionLog_->setMinimumHeight(140);
    diagnosticsLayout->addWidget(connectionLog_);
    auto* diagnosticButtons = new QHBoxLayout;
    diagnosticButtons->addWidget(button(ui("Экспорт журнала…"), diagnostics, [this] { exportConnectionLog(); }));
    diagnosticButtons->addWidget(button(ui("Тест клавиш"), diagnostics, [this] { showKeyTester(this); }));
    diagnosticButtons->addStretch();
    diagnosticsLayout->addLayout(diagnosticButtons);
    layout->addWidget(diagnostics);
    layout->addStretch();
    return page;
}

#ifdef Q_OS_LINUX
QWidget* MainWindow::receiverPowerPanel(QWidget* parent) {
    static const QString ruleName = QStringLiteral("80-ajazz-configurator-receiver-power.rules");
    static const QString rulePath = QStringLiteral("/etc/udev/rules.d/") + ruleName;
    static const QString pkexec = QStringLiteral("/usr/bin/pkexec");
    const auto read = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.read(4096) : QByteArray{};
    };
    const auto rule = read(QStringLiteral(":/linux/") + ruleName);
    const auto script = read(QStringLiteral(":/linux/receiver-power.sh"));

    QVBoxLayout* layout;
    auto* widget = panel(parent, layout);
    layout->addWidget(label(ui("Энергосбережение приёмника в Linux"), "sectionTitle", widget));
    auto* hint = new QLabel(ui("Если MK87 теряет связь после простоя, запретите Linux автоматически усыплять USB-приёмник 2,4 ГГц. После изменения переподключите приёмник."), widget);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* state = new QLabel(widget);
    state->setWordWrap(true);
    layout->addWidget(state);
    auto* toggle = new QPushButton(widget);
    layout->addWidget(toggle, 0, Qt::AlignLeft);

    const auto refresh = [=] {
        const QFileInfo file(rulePath);
        const bool present = file.exists() || file.isSymLink();
        const bool managed = !rule.isEmpty() && !file.isSymLink() && file.isFile() && read(rulePath) == rule;
        if (present && !managed) {
            state->setText(ui("Файл правила уже существует и отличается от правила приложения."));
        } else {
            const QDir usb(QStringLiteral("/sys/bus/usb/devices"));
            QStringList powerModes;
            for (const auto& device : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const auto path = usb.filePath(device) + QLatin1Char('/');
                if (read(path + "idVendor").trimmed() != "0c45" || read(path + "idProduct").trimmed() != "fefe"
                    || read(path + "product").trimmed() != "2.4G Dongle")
                    continue;
                const auto power = read(path + "power/control").trimmed();
                if (power == "on")
                    powerModes.append(ui("автопереход в сон запрещён"));
                else if (power == "auto")
                    powerModes.append(ui("автопереход в сон разрешён"));
                else
                    powerModes.append(ui("режим неизвестен"));
            }
            state->setText(powerModes.isEmpty() ? ui("Приёмник MK87 не подключён.")
                                               : ui("Текущий режим USB: %1.").arg(powerModes.join(", ")));
        }
        toggle->setText(managed ? ui("Удалить правило энергосбережения") : ui("Отключить автосон USB"));
        toggle->setEnabled((!present || managed) && !rule.isEmpty() && !script.isEmpty());
        return managed;
    };
    refresh();
    auto* timer = new QTimer(widget);
    connect(timer, &QTimer::timeout, widget, [widget, refresh] {
        if (widget->isVisible())
            refresh();
    });
    timer->start(1500);

    connect(toggle, &QPushButton::clicked, this, [=] {
        const bool remove = refresh();
        if (!toggle->isEnabled() || authorization_)
            return;
        if (!QFileInfo(pkexec).isExecutable()) {
            status_->setText(ui("Для изменения правила udev нужен polkit (pkexec)."));
            return;
        }

        auto* process = new QProcess(this);
        authorization_ = process;
        setEnabled(false);
        status_->setText(ui("Подтвердите изменение правила udev в системном диалоге."));
        const auto finish = [=](const QString& message) {
            authorization_ = nullptr;
            process->deleteLater();
            setEnabled(true);
            refresh();
            status_->setText(message);
        };
        const auto failed = ui("Не удалось изменить правило udev. Проверьте polkit и службу udev.");
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                [=](int code, QProcess::ExitStatus exit) {
            if (exit == QProcess::NormalExit && code == 0) {
                finish(remove ? ui("Правило удалено. Переподключите приёмник, чтобы проверить режим USB.")
                              : ui("Правило установлено. Переподключите приёмник, чтобы применить его."));
            } else if (exit == QProcess::NormalExit && code == 126) {
                finish(ui("Изменение правила udev отменено."));
            } else {
                finish(failed);
            }
        });
        connect(process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                finish(failed);
        });
        process->start(pkexec, {"--disable-internal-agent", "/bin/sh", "-c", QString::fromUtf8(script),
                                "ajazz-receiver-power", remove ? "disable" : "enable", QString::fromUtf8(rule)});
    });
    return widget;
}
#endif

QWidget* MainWindow::screenPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    auto* actions = new QHBoxLayout;
    syncClockButton_ = button(ui("Синхронизировать время"), page, [this] {
        perform([this] {
            keyboard_->syncClock(QDateTime::currentDateTime());
            status_->setText(ui("Время компьютера отправлено на экран MK87."));
        });
    });
    actions->addWidget(syncClockButton_);
    actions->addStretch();
    uploadDisplayButton_ = button(ui("Загрузить на клавиатуру"), page, [this] { perform([this] { uploadDisplay(); }); });
    uploadDisplayButton_->setObjectName("primary");
    actions->addWidget(uploadDisplayButton_);
    layout->addLayout(actions);
    screenConnectionHint_ = label(ui("Для настройки TFT подключите клавиатуру кабелем."), "muted", page);
    screenConnectionHint_->hide();
    layout->addWidget(screenConnectionHint_);
    screenEditor_ = new ScreenEditor(page);
    screenEditor_->run = [this](const std::function<void()>& action) { perform(action); };
    screenEditor_->statusChanged = [this](const QString& status) { status_->setText(status); };
    layout->addWidget(screenEditor_);
    layout->addStretch();
    return page;
}

void MainWindow::uploadDisplay(bool allowAuthorization) {
    if (keyboard_->viaReceiver())
        throw std::runtime_error("Для настройки TFT подключите клавиатуру кабелем.");
    const auto& frames = screenEditor_->frames();
    if (frames.isEmpty())
        throw std::runtime_error("Сначала импортируйте изображение или видео.");
    const auto animation = prepareDisplayAnimation(
        frames, wordAt(baseline_.info, 22), byteAt(baseline_.info, 35) == 1);
    if (demo_) {
        status_->setText(QString(ui("Демо: подготовлено кадров — %1.")).arg(byteAt(animation, 0)));
        return;
    }
    if (allowAuthorization && QMessageBox::question(this, ui("Анимация на экране MK87"), ui("Заменить пользовательскую анимацию на клавиатуре?"))
        != QMessageBox::Yes)
        return;

    QProgressDialog progress(ui("Загрузка на экран MK87. Оставьте USB подключённым."), QString(), 0, 100, this);
    progress.setCancelButton(nullptr);
    progress.setWindowFlag(Qt::WindowCloseButtonHint, false);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    std::exception_ptr failure;
    auto worker = std::unique_ptr<QThread>(QThread::create([&] {
        try {
            auto display = openUsbTransport(UsbChannel::Screen, &keyboard_->model());
            writeDisplayAnimation(*display.transport, animation, [&progress](int percent) {
                QMetaObject::invokeMethod(&progress, [&progress, percent] { progress.setValue(percent); },
                                          Qt::QueuedConnection);
            });
        } catch (...) {
            failure = std::current_exception();
        }
    }));
    connect(worker.get(), &QThread::finished, &progress, &QProgressDialog::accept, Qt::QueuedConnection);
    worker->start();
    progress.exec();
    worker->wait();
    if (failure) {
        try {
            std::rethrow_exception(failure);
        } catch (const HidPermissionRequired& permission) {
            if (!allowAuthorization)
                throw;
            requestHidAccess(permission, [this] { perform([this] { uploadDisplay(false); }); });
            return;
        }
    }
    status_->setText(ui("Экран подтвердил загрузку. Выберите страницу анимации на клавиатуре."));
}

void MainWindow::connectKeyboard(bool allowAuthorization) {
    stopScheduledStream();
    manualLightingPeriod_.reset();
    receiverLightingPeriod_.reset();
    scheduleRetryClock_.invalidate();
    scheduledStreamStartFailed_ = false;
    lightingEdited_ = false;
    writeLightingButton_->setEnabled(false);
    for (int page = 0; page < workspace_->count() - 1; ++page)
        workspace_->widget(page)->setEnabled(false);
    deviceControls_->setEnabled(false);
    profileActions_->setEnabled(false);
    keyboard_.reset();
    deviceResponding_ = false;
    deviceName_->setText(ui("Клавиатура не выбрана"));
    connection_->setText(ui("USB не подключён"));
    perform([this, allowAuthorization] {
        const auto connect = [this](UsbChannel channel) {
            auto keyboard = std::make_unique<Keyboard>(
                demo_ ? UsbConnection{&mk87Model(), openDemoTransport(channel), channel} : openUsbTransport(channel));
            baseline_ = keyboard->readState();
            return keyboard;
        };
        std::unique_ptr<Keyboard> keyboard;
        const int choice = connectionMode_->currentIndex();
        try {
            if (choice == 2) {
                keyboard = connect(UsbChannel::Receiver);
            } else if (choice == 1 || demo_) {
                keyboard = connect(UsbChannel::Configuration);
            } else {
                try {
                    keyboard = connect(UsbChannel::Configuration);
                } catch (const std::exception& wiredError) {
                    try {
                        keyboard = connect(UsbChannel::Receiver);
                    } catch (const std::exception& receiverError) {
                        if (const auto* permission = dynamic_cast<const HidPermissionRequired*>(&wiredError))
                            throw *permission;
                        if (const auto* permission = dynamic_cast<const HidPermissionRequired*>(&receiverError))
                            throw *permission;
                        const auto message = QString("USB: %1\n2,4 GHz: %2").arg(ui(wiredError.what()), ui(receiverError.what()));
                        throw std::runtime_error(message.toUtf8().constData());
                    }
                }
            }
        } catch (const HidPermissionRequired& permission) {
            logConnection(ui("Для подключения требуется доступ к USB-интерфейсу."));
            if (!allowAuthorization)
                throw;
            requestHidAccess(permission, [this] { connectKeyboard(false); });
            return;
        } catch (const std::exception& error) {
            logConnection(ui("Ошибка подключения. %1").arg(ui(error.what())));
            throw;
        }
        edited_ = baseline_;
        keyboard_ = std::move(keyboard);
        const auto interrupted = QSettings().value(demo_ ? "demoStreamRestoreEffect" : "streamRestoreEffect").toByteArray();
        if (interrupted.size() == 16) {
            baseline_.lighting = interrupted;
            scheduledStreamActive_ = true;
            stopScheduledStream();
            edited_.lighting = baseline_.lighting;
        }
        updateKeys();
        loadLightingControls();
        updateColors();
        macros_.clear();
        loadMacroEditor();
        sleep_->setCurrentIndex(sleep_->findData(baseline_.sleepMinutes));
        const auto& info = baseline_.info;
        const bool radio = keyboard_->viaReceiver();
        screenEditor_->setFrameLimit(wordAt(info, 22));
        screenConnectionHint_->setVisible(radio);
        syncClockButton_->setEnabled(!radio);
        uploadDisplayButton_->setEnabled(!radio);
        resetButton_->setEnabled(!radio);
        resetButton_->setToolTip(radio ? ui("Для заводского сброса подключите клавиатуру кабелем.") : QString{});
        deviceName_->setText(QString::fromLatin1(keyboard_->model().name));
        deviceResponding_ = true;
        logConnection(ui("Подключено через %1 (%2).").arg(radio ? ui("Приёмник 2,4 ГГц") : ui("USB-кабель"),
                                                         keyboard_->model().usbId(keyboard_->channel())));
        status_->setText(demo_ ? ui("Изменения действуют в демонстрационном режиме.") : ui("Настройки клавиатуры прочитаны."));
        for (int page = 0; page < workspace_->count() - 1; ++page)
            workspace_->widget(page)->setEnabled(true);
        deviceControls_->setEnabled(true);
        profileActions_->setEnabled(true);
    });
    updateDeviceInfo();
    updateScheduledLighting();
}

void MainWindow::updateDeviceInfo() {
    if (!keyboard_ || !deviceResponding_)
        return;
    const auto& info = baseline_.info;
    const int level = byteAt(info, 17);
    const bool charging = byteAt(info, 18) == 1;
    const auto channel = keyboard_->viaReceiver() ? ui("Приёмник 2,4 ГГц") : ui("USB-кабель");
    const auto battery = level <= 100 ? ui("Заряд %1%").arg(level) : QString{};
    connection_->setText(demo_ ? ui("Демонстрационный режим") + " · " + channel
                               : (battery.isEmpty() ? channel : channel + " · " + battery));
    deviceInfo_->setText(ui("%1 · %2\nПрошивка %3 · Заряд %4%5")
        .arg(QString::fromLatin1(keyboard_->model().name), keyboard_->model().usbId(keyboard_->channel()))
        .arg(QString("%1.%2").arg(byteAt(info, 9), 0, 16).arg(byteAt(info, 8), 2, 16, QLatin1Char('0')))
        .arg(level <= 100 ? QString("%1%").arg(level) : ui("неизвестен"))
        .arg(charging ? ui(" · Заряжается") : QString{}));

    if (!batteryNotifications_ || charging || (level <= 100 && level >= batteryThreshold_))
        batteryWarned_ = false;
    else if (!batteryWarned_ && level < batteryThreshold_) {
        batteryWarned_ = true;
        const auto message = ui("Заряд клавиатуры опустился до %1%.").arg(level);
        status_->setText(message);
        if (tray_ && QSystemTrayIcon::supportsMessages())
            tray_->showMessage(ui("Низкий заряд клавиатуры"), message, QSystemTrayIcon::Warning);
    }
}

void MainWindow::pollDevice() {
    if (!keyboard_ || !isEnabled() || QApplication::activeModalWidget())
        return;
    try {
        baseline_.info = keyboard_->readDeviceInfo();
        if (!deviceResponding_)
            logConnection(ui("Клавиатура снова отвечает."));
        deviceResponding_ = true;
        updateDeviceInfo();
    } catch (const std::exception& error) {
        if (deviceResponding_)
            logConnection(ui("Клавиатура перестала отвечать. %1").arg(ui(error.what())));
        deviceResponding_ = false;
        connection_->setText(ui("Клавиатура не отвечает"));
        deviceInfo_->setText(ui("Клавиатура не отвечает"));
    }
}

void MainWindow::logConnection(const QString& event) {
    auto line = event;
    line.replace('\n', " / ").replace('\r', ' ');
    connectionHistory_.append(QDateTime::currentDateTime().toString(Qt::ISODate) + "  " + line);
    while (connectionHistory_.size() > 200)
        connectionHistory_.removeFirst();
    connectionLog_->appendPlainText(connectionHistory_.constLast());
    QSettings().setValue(demo_ ? "demoConnectionHistory" : "connectionHistory", connectionHistory_);
}

void MainWindow::exportConnectionLog() {
    const auto path = QFileDialog::getSaveFileName(this, ui("Экспорт журнала подключений"), "ajazz-connections.txt",
                                                  ui("Текстовые файлы (*.txt)"));
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    const auto data = connectionHistory_.join('\n').toUtf8() + '\n';
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    status_->setText(saved ? ui("Журнал подключений экспортирован.") : ui("Не удалось экспортировать журнал."));
}

void MainWindow::requestHidAccess(const HidPermissionRequired& permission, const std::function<void()>& retry) {
    const QString pkexec = "/usr/bin/pkexec";
    const QString setfacl = "/usr/bin/setfacl";
    if (!QFileInfo(pkexec).isExecutable() || !QFileInfo(setfacl).isExecutable()) {
        status_->setText(ui("Для запроса прав нужны polkit и setfacl. Можно установить правило udev из проекта."));
        return;
    }
    auto* process = new QProcess(this);
    authorization_ = process;
    status_->setText(ui("Подтвердите доступ к %1 в системном диалоге.").arg(permission.devicePath));
    const auto complete = [this, process, retry, permission](bool authorized, const QString& message) {
        if (authorization_ != process)
            return;
        authorization_ = nullptr;
        process->deleteLater();
        setEnabled(true);
        if (authorized)
            retry();
        else
            status_->setText(message.arg(permission.devicePath));
    };
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [complete](int code, QProcess::ExitStatus exit) {
        const bool ok = exit == QProcess::NormalExit && code == 0;
        complete(ok, code == 126 ? ui("Запрос доступа к %1 отменён.")
                                 : ui("Не удалось получить доступ к %1. Проверьте системный агент polkit или правило udev."));
    });
    connect(process, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            complete(false, ui("Не удалось начать запрос доступа к %1."));
    });
    process->start(pkexec, {"--disable-internal-agent", setfacl, "-m",
                            QString("u:%1:rw").arg(permission.uid), "--", permission.pinnedPath});
}

void MainWindow::perform(const std::function<void()>& operation) {
    setEnabled(false);
    setCursor(Qt::WaitCursor);
    try {
        operation();
    } catch (const std::exception& error) {
        status_->setText(ui(error.what()));
    }
    unsetCursor();
    setEnabled(authorization_ == nullptr);
}

void MainWindow::saveProfile() {
    const auto path = QFileDialog::getSaveFileName(this, ui("Экспорт настроек MK87"), "mk87.json",
                                                  ui("Профили MK87 (*.json)"));
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    const auto json = QJsonDocument(captureProfile()).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        throw std::runtime_error("Не удалось сохранить профиль.");
    status_->setText(ui("Профиль экспортирован."));
}

QJsonObject MainWindow::captureProfile() {
    const auto state = keyboard_->readState();
    const auto& effect = scheduledStreamActive_ ? baseline_.lighting : state.lighting;
    return {
        {"format", "ajazz-configurator"},
        {"version", 1},
        {"model", QString::fromLatin1(keyboard_->model().id)},
        {"base", QString::fromLatin1(state.layers[0].toHex())},
        {"fn", QString::fromLatin1(state.layers[1].toHex())},
        {"lighting", QString::fromLatin1(effect.toHex())},
        {"colors", QString::fromLatin1(state.colors.toHex())}
    };
}

void MainWindow::loadProfile() {
    const auto path = QFileDialog::getOpenFileName(this, ui("Открыть профиль MK87"), {}, ui("Профили MK87 (*.json)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 20000)
        throw std::runtime_error("Не удалось открыть профиль MK87.");
    stageProfile(QJsonDocument::fromJson(file.readAll()).object());
    status_->setText(ui("Профиль загружен для предпросмотра. Запишите нужные изменения во вкладках."));
}

void MainWindow::stageProfile(const QJsonObject& profile) {
    const auto format = profile.value("format").toString();
    const auto model = format == "ajazz-mk87-configurator" ? QStringLiteral("mk87") : profile.value("model").toString();
    if ((format != "ajazz-configurator" && format != "ajazz-mk87-configurator") || profile.value("version").toInt() != 1)
        throw std::runtime_error("Неподдерживаемый формат профиля.");
    if (model != QString::fromLatin1(keyboard_->model().id))
        throw std::runtime_error("Профиль относится к другой модели клавиатуры.");
    const auto base = decodeHex(profile, "base", 512);
    const auto fn = decodeHex(profile, "fn", 512);
    const auto lighting = decodeHex(profile, "lighting", 16);
    const auto colors = decodeHex(profile, "colors", 512);
    // Keep hardware-only slots and the physical Fn key mapped as on this device.
    for (const auto& row : keyRows()) {
        for (const auto& key : row) {
            if (key.slot < 0 || key.slot == 85)
                continue;
            const int offset = key.slot * 4;
            if (base.mid(offset, 4) != QByteArray(4, '\0'))
                edited_.layers[0].replace(offset, 4, base.mid(offset, 4));
            if ((key.slot < 1 || key.slot > 12) && fn.mid(offset, 4) != QByteArray(4, '\0'))
                edited_.layers[1].replace(offset, 4, fn.mid(offset, 4));
            edited_.colors.replace(offset, 4, colors.mid(offset, 4));
        }
    }
    edited_.lighting = lighting;
    updateKeys();
    loadLightingControls();
    updateColors();
}

void MainWindow::saveNamedProfile() {
    bool accepted = false;
    const auto name = QInputDialog::getText(this, ui("Профили трея"), ui("Имя профиля"),
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty())
        return;
    QSettings settings;
    const auto key = demo_ ? "demoTrayProfiles" : "trayProfiles";
    auto profiles = settings.value(key).toMap();
    if (profiles.contains(name) && QMessageBox::question(this, ui("Профили трея"),
            ui("Заменить профиль «%1»?").arg(name), QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes)
        return;
    profiles.insert(name, QJsonDocument(captureProfile()).toJson(QJsonDocument::Compact));
    settings.setValue(key, profiles);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        throw std::runtime_error("Не удалось сохранить профиль.");
    status_->setText(ui("Профиль «%1» добавлен в меню трея.").arg(name));
}

void MainWindow::removeNamedProfile() {
    QSettings settings;
    const auto key = demo_ ? "demoTrayProfiles" : "trayProfiles";
    auto profiles = settings.value(key).toMap();
    if (profiles.isEmpty())
        return;
    bool accepted = false;
    const auto name = QInputDialog::getItem(this, ui("Профили трея"), ui("Какой профиль удалить?"),
                                            profiles.keys(), 0, false, &accepted);
    if (!accepted)
        return;
    profiles.remove(name);
    settings.setValue(key, profiles);
    settings.sync();
    status_->setText(settings.status() == QSettings::NoError ? ui("Профиль «%1» удалён.").arg(name)
                                                            : ui("Не удалось удалить профиль."));
}

void MainWindow::updateTrayProfiles(QMenu* menu) {
    menu->clear();
    const auto profiles = QSettings().value(demo_ ? "demoTrayProfiles" : "trayProfiles").toMap();
    if (profiles.isEmpty()) {
        menu->addAction(ui("Сохранённых профилей нет"))->setEnabled(false);
        return;
    }
    for (auto it = profiles.cbegin(); it != profiles.cend(); ++it) {
        const auto name = it.key();
        const auto data = it.value().toByteArray();
        auto* action = menu->addAction(QString(name).replace("&", "&&"));
        action->setEnabled(keyboard_ && deviceResponding_ && isEnabled());
        connect(action, &QAction::triggered, this, [this, name, data] { applyNamedProfile(name, data); });
    }
    menu->addSeparator();
    auto* remove = menu->addAction(ui("Удалить профиль…"));
    remove->setEnabled(isEnabled());
    connect(remove, &QAction::triggered, this, [this] { removeNamedProfile(); });
}

void MainWindow::applyNamedProfile(const QString& name, const QByteArray& data) {
    if (!keyboard_ || !deviceResponding_)
        return;
    if (lightingEdited_ || draftLightingSchedule_ != lightingSchedule_
        || edited_.layers[0] != baseline_.layers[0] || edited_.layers[1] != baseline_.layers[1]) {
        if (isMinimized())
            showNormal();
        else
            show();
        raise();
        activateWindow();
        status_->setText(ui("Перед переключением профиля запишите или отмените текущие правки."));
        return;
    }
    perform([this, name, data] {
        stageProfile(QJsonDocument::fromJson(data).object());
        const bool skipFn = keyboard_->viaReceiver();
        if (skipFn)
            edited_.layers[1] = baseline_.layers[1];
        for (int layer = 0; layer < (skipFn ? 1 : 2); ++layer) {
            if (edited_.layers[layer] != baseline_.layers[layer]) {
                baseline_.layers[layer] = keyboard_->applyLayer(layer == 1, baseline_.layers[layer], edited_.layers[layer]);
                edited_.layers[layer] = baseline_.layers[layer];
            }
        }
        updateKeys();
        if (lightingEdited_)
            writeLighting();
        else if (scheduledStreamActive_)
            stopScheduledStream();
        if (lightingSchedule_.enabled)
            manualLightingPeriod_ = lightingSchedule_.periodAt(QDateTime::currentDateTime());
        const auto message = (skipFn ? ui("Профиль «%1» применён. Для записи Fn нужен кабель.")
                                     : ui("Профиль «%1» применён.")).arg(name);
        status_->setText(message);
        if (tray_ && !isVisible() && QSystemTrayIcon::supportsMessages())
            tray_->showMessage(ui("Профили трея"), message);
    });
}
