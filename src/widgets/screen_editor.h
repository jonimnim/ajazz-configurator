#pragma once

#include "models/mk87/display.h"

#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTimer;

class ScreenEditor final : public QWidget {
public:
    explicit ScreenEditor(QWidget* parent);
    void setFrameLimit(int count);
    void importMedia(bool video);
    const QVector<DisplayFrame>& frames() const;
    std::function<void(const QString&)> statusChanged;
    std::function<void(const std::function<void()>&)> run;

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    struct Clip { QString name; QVector<DisplayFrame> frames; };
    void addClip(Clip clip);
    void updateFrames(int selected = 0);
    void updatePreview();
    QRect frameViewport() const;
    void showImage(const QImage& image);
    void changeZoom(int delta);
    void changeImage(QImage image);
    void transferHistory(QVector<QImage>& from, QVector<QImage>& to);
    void filterFrame();
    void setPlaying(bool on);
    void playNext();
    DisplayFrame* currentFrame();

    QVector<Clip> clips_;
    QVector<QImage> undo_, redo_;
    QComboBox* library_;
    QListWidget* timeline_;
    QLabel* preview_;
    QTimer* player_;
    QPushButton* play_;
    QComboBox* filter_;
    QSpinBox* strength_;
    QSpinBox* delay_;
    QComboBox* paint_;
    int maxFrames_ = 140;
    int zoom_ = 1;
    QPoint viewCenter_{120, 67};
    QPoint panStart_;
    bool panning_ = false;
    QColor editColor_{Qt::white};
    QPoint dragStart_;
    QPoint dragEnd_;
    QImage stroke_;
};
