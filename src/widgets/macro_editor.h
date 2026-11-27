#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

class MacroEditor final : public QWidget {
public:
    explicit MacroEditor(QWidget* parent);
    void load(const QByteArray& macro);
    QByteArray macro() const;
    std::function<void()> changed;

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    void addEvent(int row, int usage, int flags, int delay);
    void addClick();
    void moveRow(int offset);
    void setRecording(bool on);
    void capture(int usage, int flags);
    int delayForEvent() const;

    QTableWidget* steps_;
    QComboBox* insertion_;
    QComboBox* source_;
    QComboBox* choice_;
    QComboBox* timing_;
    QSpinBox* delay_;
    QLabel* captureArea_;
    QPushButton* record_;
    QElapsedTimer clock_;
    QHash<int, int> held_;
    qint64 lastEventMs_ = 0;
    bool recording_ = false;
};
