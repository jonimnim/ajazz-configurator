#include "widgets/macro_editor.h"
#include "widgets/preferences.h"
#include "models/mk87/keyboard.h"
#include "models/mk87/layout.h"

#include <QComboBox>
#include <QEvent>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>

namespace {
constexpr int MaxEvents = 667;

const QVector<QPair<QString, int>>& mouseChoices() {
    static const QVector<QPair<QString, int>> options{
        {ui("Левый клик"), 1}, {ui("Правый клик"), 2}, {ui("Средний клик"), 4}, {ui("Назад"), 8}, {ui("Вперёд"), 16}
    };
    return options;
}

int keyboardUsage(int key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return key - Qt::Key_A + 4;
    if (key >= Qt::Key_1 && key <= Qt::Key_9)
        return key - Qt::Key_1 + 30;
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        return key - Qt::Key_F1 + 58;
    switch (key) {
    case Qt::Key_0: return 39;
    case Qt::Key_Return: case Qt::Key_Enter: return 40;
    case Qt::Key_Escape: return 41;
    case Qt::Key_Backspace: return 42;
    case Qt::Key_Tab: case Qt::Key_Backtab: return 43;
    case Qt::Key_Space: return 44;
    case Qt::Key_Minus: return 45;
    case Qt::Key_Equal: return 46;
    case Qt::Key_BracketLeft: return 47;
    case Qt::Key_BracketRight: return 48;
    case Qt::Key_Backslash: return 49;
    case Qt::Key_Semicolon: return 51;
    case Qt::Key_Apostrophe: return 52;
    case Qt::Key_QuoteLeft: return 53;
    case Qt::Key_Comma: return 54;
    case Qt::Key_Period: return 55;
    case Qt::Key_Slash: return 56;
    case Qt::Key_CapsLock: return 57;
    case Qt::Key_Insert: return 73;
    case Qt::Key_Home: return 74;
    case Qt::Key_PageUp: return 75;
    case Qt::Key_Delete: return 76;
    case Qt::Key_End: return 77;
    case Qt::Key_PageDown: return 78;
    case Qt::Key_Right: return 79;
    case Qt::Key_Left: return 80;
    case Qt::Key_Down: return 81;
    case Qt::Key_Up: return 82;
    case Qt::Key_Control: return 224;
    case Qt::Key_Shift: return 225;
    case Qt::Key_Alt: return 226;
    case Qt::Key_Meta: return 227;
    default: return 0;
    }
}

int mouseUsage(Qt::MouseButton button) {
    switch (button) {
    case Qt::LeftButton: return 1;
    case Qt::RightButton: return 2;
    case Qt::MiddleButton: return 4;
    case Qt::BackButton: return 8;
    case Qt::ForwardButton: return 16;
    default: return 0;
    }
}

QString eventName(int usage, int flags) {
    if ((flags & 0x70) == 0x30)
        return usageName(usage);
    if ((flags & 0x70) == 0x10) {
        for (const auto& option : mouseChoices())
            if (option.second == usage)
                return option.first;
    }
    return QString("HID 0x%1").arg(usage, 2, 16, QLatin1Char('0'));
}

}

MacroEditor::MacroEditor(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* edit = new QHBoxLayout;
    source_ = new QComboBox(this);
    source_->addItems({ui("Клавиатура"), ui("Мышь")});
    choice_ = new QComboBox(this);
    insertion_ = new QComboBox(this);
    insertion_->addItems({ui("В конец"), ui("До выбранного"), ui("После выбранного")});
    auto fillChoices = [this] {
        choice_->clear();
        if (source_->currentIndex() == 1) {
            for (const auto& option : mouseChoices())
                choice_->addItem(option.first, option.second);
        } else {
            for (const auto& row : keyRows())
                for (const auto& key : row)
                    if (key.slot >= 0 && key.slot != 85)
                        choice_->addItem(usageName(key.usage), key.usage);
        }
    };
    connect(source_, qOverload<int>(&QComboBox::currentIndexChanged), this, [fillChoices] { fillChoices(); });
    fillChoices();
    edit->addWidget(source_);
    edit->addWidget(choice_, 1);
    edit->addWidget(insertion_);
    auto* insert = new QPushButton(ui("Вставить нажатие"), this);
    connect(insert, &QPushButton::clicked, this, [this] { addClick(); });
    edit->addWidget(insert);
    layout->addLayout(edit);

    auto* timing = new QHBoxLayout;
    timing_ = new QComboBox(this);
    timing_->addItems({ui("Записывать интервалы"), ui("Без задержек"), ui("Фиксированная задержка")});
    delay_ = new QSpinBox(this);
    delay_->setRange(0, 65535);
    delay_->setValue(10);
    delay_->setSuffix(ui(" мс"));
    timing->addWidget(timing_, 1);
    timing->addWidget(delay_);
    record_ = new QPushButton(ui("Начать запись"), this);
    connect(record_, &QPushButton::clicked, this, [this] { setRecording(!recording_); });
    timing->addWidget(record_);
    layout->addLayout(timing);
    captureArea_ = new QLabel(ui("При записи используйте клавиатуру и щёлкайте в этой области."), this);
    captureArea_->setObjectName("status");
    captureArea_->setWordWrap(true);
    captureArea_->setFocusPolicy(Qt::StrongFocus);
    captureArea_->installEventFilter(this);
    layout->addWidget(captureArea_);

    steps_ = new QTableWidget(0, 3, this);
    steps_->setHorizontalHeaderLabels({ui("Клавиша / кнопка"), ui("Событие"), ui("Задержка, мс")});
    steps_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    steps_->verticalHeader()->setDefaultSectionSize(26);
    steps_->setSelectionBehavior(QAbstractItemView::SelectRows);
    steps_->setSelectionMode(QAbstractItemView::SingleSelection);
    steps_->setMinimumHeight(190);
    connect(steps_, &QTableWidget::cellChanged, this, [this] { if (changed) changed(); });
    layout->addWidget(steps_, 1);

    auto* tools = new QHBoxLayout;
    auto add = [this, tools](const QString& name, const std::function<void()>& action) {
        auto* item = new QPushButton(name, this);
        tools->addWidget(item);
        connect(item, &QPushButton::clicked, this, action);
    };
    add(ui("Выше"), [this] { moveRow(-1); });
    add(ui("Ниже"), [this] { moveRow(1); });
    add(ui("Удалить строку"), [this] {
        if (steps_->currentRow() < 0)
            return;
        steps_->removeRow(steps_->currentRow());
        if (changed) changed();
    });
    add(ui("Очистить список"), [this] {
        if (!steps_->rowCount())
            return;
        steps_->setRowCount(0);
        if (changed) changed();
    });
    add(ui("События HID…"), [this] {
        QStringList lines;
        for (int row = 0; row < steps_->rowCount(); ++row) {
            lines.append(QString("%1 %2 %3").arg(steps_->item(row, 2)->text())
                         .arg(steps_->item(row, 0)->data(Qt::UserRole).toInt())
                         .arg(steps_->item(row, 1)->data(Qt::UserRole).toInt()));
        }
        bool accepted;
        const auto text = QInputDialog::getMultiLineText(this, ui("События HID"), ui("Задержка, код HID, флаги"),
                                                        lines.join('\n'), &accepted);
        if (!accepted)
            return;
        QByteArray events;
        for (const auto& line : text.split('\n')) {
            const auto fields = line.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            if (fields.isEmpty()) continue;
            bool delayOk = false, usageOk = false, flagsOk = false;
            const int delay = fields.value(0).toInt(&delayOk);
            const int usage = fields.value(1).toInt(&usageOk, 0);
            const int flags = fields.value(2).toInt(&flagsOk, 0);
            if (fields.size() != 3 || !delayOk || !usageOk || !flagsOk || delay < 0 || delay > 65535
                || usage < 0 || usage > 255 || flags < 0 || flags > 255 || events.size() / 4 >= MaxEvents) {
                captureArea_->setText(ui("Проверьте строки HID. Список событий сохранён без изменений."));
                return;
            }
            events += keyEntry(delay & 255, delay >> 8, usage, flags);
        }
        load(QByteArray(4, '\0') + events);
        if (changed) changed();
    });
    tools->addStretch();
    layout->addLayout(tools);
}

void MacroEditor::load(const QByteArray& macro) {
    if (recording_)
        setRecording(false);
    const QSignalBlocker block(steps_);
    steps_->setRowCount(0);
    for (int offset = 4; offset + 3 < macro.size(); offset += 4)
        addEvent(steps_->rowCount(), byteAt(macro, offset + 2), byteAt(macro, offset + 3), wordAt(macro, offset));
}

QByteArray MacroEditor::macro() const {
    const int count = steps_->rowCount();
    if (!count)
        return {};
    if (recording_)
        throw std::runtime_error("Сначала завершите запись макроса.");
    QByteArray result = keyEntry((count * 2) & 255, count * 2 >> 8);
    for (int row = 0; row < count; ++row) {
        bool ok;
        const int time = steps_->item(row, 2)->text().toInt(&ok);
        if (!ok || time < 0 || time > 65535)
            throw std::runtime_error("Задержка в строке должна быть от 0 до 65535 мс.");
        result += keyEntry(time & 255, time >> 8, steps_->item(row, 0)->data(Qt::UserRole).toInt(),
                           steps_->item(row, 1)->data(Qt::UserRole).toInt());
    }
    return result;
}

void MacroEditor::addEvent(int row, int usage, int flags, int delay) {
    auto* key = new QTableWidgetItem(eventName(usage, flags));
    auto* action = new QTableWidgetItem((flags & 0x80) ? ui("Нажатие") : ui("Отпускание"));
    key->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    action->setFlags(key->flags());
    key->setData(Qt::UserRole, usage);
    action->setData(Qt::UserRole, flags);
    steps_->insertRow(row);
    steps_->setItem(row, 0, key);
    steps_->setItem(row, 1, action);
    steps_->setItem(row, 2, new QTableWidgetItem(QString::number(delay)));
}

void MacroEditor::addClick() {
    if (steps_->rowCount() + 2 > MaxEvents || recording_)
        return;
    const int selected = steps_->currentRow();
    const int where = insertion_->currentIndex();
    const int row = where && selected >= 0 ? selected + (where == 2) : steps_->rowCount();
    const int flags = source_->currentIndex() == 1 ? 0x10 : 0x30;
    const int delay = timing_->currentIndex() == 1 ? 0 : delay_->value();
    const int usage = choice_->currentData().toInt();
    addEvent(row, usage, flags | 0x80, delay);
    addEvent(row + 1, usage, flags, delay);
    steps_->setCurrentCell(row + 1, 0);
}

void MacroEditor::moveRow(int offset) {
    const int row = steps_->currentRow();
    const int target = row + offset;
    if (row < 0 || target < 0 || target >= steps_->rowCount())
        return;
    for (int column = 0; column < steps_->columnCount(); ++column) {
        auto* item = steps_->takeItem(row, column);
        steps_->setItem(row, column, steps_->takeItem(target, column));
        steps_->setItem(target, column, item);
    }
    steps_->setCurrentCell(target, 0);
}

void MacroEditor::setRecording(bool on) {
    recording_ = on;
    record_->setText(on ? ui("Остановить запись") : ui("Начать запись"));
    if (on) {
        held_.clear();
        clock_.start();
        lastEventMs_ = 0;
        captureArea_->setText(ui("Идёт запись. Щёлкайте здесь или нажимайте клавиши."));
        captureArea_->setFocus();
    } else {
        for (auto it = held_.cbegin(); it != held_.cend(); ++it)
            addEvent(steps_->rowCount(), it.key() & 255, it.value(), 0);
        held_.clear();
        captureArea_->setText(ui("Запись остановлена. Проверьте задержки и порядок событий."));
    }
}

int MacroEditor::delayForEvent() const {
    if (timing_->currentIndex() == 0)
        return lastEventMs_ == 0 ? 0 : int(std::min<qint64>(clock_.elapsed() - lastEventMs_, 65535));
    return timing_->currentIndex() == 1 ? 0 : delay_->value();
}

void MacroEditor::capture(int usage, int flags) {
    if (!usage)
        return;
    const int action = flags & 0x70;
    const int id = (action << 8) | usage;
    const bool press = flags & 0x80;
    if (press) {
        if (held_.contains(id) || steps_->rowCount() + held_.size() + 2 > MaxEvents)
            return;
        held_.insert(id, action);
    } else if (!held_.remove(id)) {
        return;
    }
    addEvent(steps_->rowCount(), usage, flags, delayForEvent());
    lastEventMs_ = std::max<qint64>(1, clock_.elapsed());
    steps_->scrollToBottom();
}

bool MacroEditor::eventFilter(QObject* object, QEvent* event) {
    if (object != captureArea_ || !recording_)
        return QWidget::eventFilter(object, event);
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (!key->isAutoRepeat())
            capture(keyboardUsage(key->key()), event->type() == QEvent::KeyPress ? 0xB0 : 0x30);
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease
        || event->type() == QEvent::MouseButtonDblClick) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        captureArea_->setFocus();
        capture(mouseUsage(mouse->button()), event->type() == QEvent::MouseButtonRelease ? 0x10 : 0x90);
        return true;
    }
    return QWidget::eventFilter(object, event);
}
