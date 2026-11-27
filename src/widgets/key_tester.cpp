#include "widgets/key_tester.h"
#include "widgets/preferences.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
class KeyTester final : public QWidget {
public:
    explicit KeyTester(QWidget* parent) : QWidget(parent) {
        setFocusPolicy(Qt::StrongFocus);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* hint = new QLabel(ui("Нажимайте клавиши и сверяйте число нажатий. Автоповтор при удержании показан отдельно."), this);
        hint->setWordWrap(true);
        layout->addWidget(hint);
        table_ = new QTableWidget(0, 5, this);
        table_->setHorizontalHeaderLabels({ui("Клавиша"), ui("Нажатия"), ui("Отпускания"),
                                           ui("Автоповтор"), ui("Быстрые повторы")});
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(table_);
        auto* reset = new QPushButton(ui("Очистить тест"), this);
        reset->setFocusPolicy(Qt::NoFocus);
        connect(reset, &QPushButton::clicked, this, [this] {
            keys_.clear();
            table_->setRowCount(0);
            setFocus();
        });
        layout->addWidget(reset, 0, Qt::AlignLeft);
        clock_.start();
    }

    bool event(QEvent* event) override {
        if (event->type() == QEvent::FocusOut)
            for (auto& key : keys_) {
                key.held = false;
                key.lastRelease = -1;
            }
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
            return QWidget::event(event);

        const auto* key = static_cast<QKeyEvent*>(event);
        if (!key->nativeScanCode() && key->key() == Qt::Key_unknown)
            return true;
        const auto id = key->nativeScanCode() ? (quint64(1) << 32) | key->nativeScanCode()
                                             : quint64(key->key());
        auto& count = keys_[id];
        if (count.row < 0) {
            count.row = table_->rowCount();
            table_->insertRow(count.row);
            const auto name = QKeySequence(key->key()).toString(QKeySequence::NativeText);
            table_->setItem(count.row, 0, new QTableWidgetItem(name.isEmpty() ? QString::number(key->nativeScanCode()) : name));
            for (int column = 1; column < 5; ++column)
                table_->setItem(count.row, column, new QTableWidgetItem("0"));
        }

        if (key->isAutoRepeat()) {
            if (event->type() == QEvent::KeyPress)
                table_->item(count.row, 3)->setText(QString::number(++count.autoRepeats));
        } else if (event->type() == QEvent::KeyPress) {
            if (count.held || (count.lastRelease >= 0 && clock_.elapsed() - count.lastRelease < 30))
                table_->item(count.row, 4)->setText(QString::number(++count.quickRepeats));
            count.held = true;
            table_->item(count.row, 1)->setText(QString::number(++count.presses));
        } else if (count.held) {
            count.held = false;
            count.lastRelease = clock_.elapsed();
            table_->item(count.row, 2)->setText(QString::number(++count.releases));
        }
        table_->scrollToItem(table_->item(count.row, 0));
        return true;
    }

private:
    struct KeyCount {
        int row = -1;
        int presses = 0;
        int releases = 0;
        int autoRepeats = 0;
        int quickRepeats = 0;
        qint64 lastRelease = -1;
        bool held = false;
    };
    QHash<quint64, KeyCount> keys_;
    QElapsedTimer clock_;
    QTableWidget* table_;
};
}

void showKeyTester(QWidget* parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle(ui("Тест клавиш"));
    dialog.resize(640, 440);
    auto* layout = new QVBoxLayout(&dialog);
    auto* tester = new KeyTester(&dialog);
    layout->addWidget(tester);
    tester->setFocus();
    dialog.exec();
}
