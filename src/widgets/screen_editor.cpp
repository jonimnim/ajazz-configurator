#include "widgets/screen_editor.h"
#include "widgets/preferences.h"

#include <QComboBox>
#include <QColorDialog>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QTransform>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace {
constexpr int FrameWidth = 240;
constexpr int FrameHeight = 135;
constexpr int ClipLimit = 8;
constexpr int HistoryLimit = 30;

QImage filterImage(const QImage& input, int effect, int strength, const QColor& tint) {
    if (effect == 4) {
        const int unit = std::max(2, strength / 5);
        return input.scaled(std::max(1, FrameWidth / unit), std::max(1, FrameHeight / unit),
                            Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .scaled(input.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    if (effect == 5) {
        const int unit = std::max(2, strength / 8);
        return input.scaled(FrameWidth / unit, FrameHeight / unit, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .scaled(input.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    QImage output = input.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < output.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(output.scanLine(y));
        for (int x = 0; x < output.width(); ++x) {
            const auto pixel = input.pixel(x, y);
            const int r = qRed(pixel), g = qGreen(pixel), b = qBlue(pixel);
            const int grey = qGray(pixel);
            const int amount = strength * 2 - 100;
            const auto color = [](int red, int green, int blue) {
                return qRgb(std::clamp(red, 0, 255), std::clamp(green, 0, 255), std::clamp(blue, 0, 255));
            };
            switch (effect) {
            case 0: row[x] = color(grey, grey, grey); break;
            case 1: row[x] = color(255-r, 255-g, 255-b); break;
            case 2: row[x] = color((393*r+769*g+189*b)/1000, (349*r+686*g+168*b)/1000, (272*r+534*g+131*b)/1000); break;
            case 3: row[x] = color(r+amount, g+amount, b+amount); break;
            case 6: {
                const auto reference = input.pixel(std::max(0, x-1), std::max(0, y-1));
                const int relief = 128 + (grey - qGray(reference)) * (1 + strength / 20);
                row[x] = color(relief, relief, relief);
                break;
            }
            case 7: {
                const int noise = ((x * 67 + y * 137 + x * y * 11) % 101 - 50) * strength / 100;
                row[x] = color(r+noise, g+noise, b+noise);
                break;
            }
            case 8:
                if (std::min({r, g, b}) >= 255 - strength)
                    row[x] = qRgb(0, 0, 0);
                break;
            case 9: {
                const auto other = input.pixel(std::min(x+1, input.width()-1), y);
                row[x] = color(r + (r-qRed(other))*strength/50, g + (g-qGreen(other))*strength/50,
                               b + (b-qBlue(other))*strength/50);
                break;
            }
            case 10:
                row[x] = color((r*(100-strength)+grey*tint.red()*strength/255)/100,
                               (g*(100-strength)+grey*tint.green()*strength/255)/100,
                               (b*(100-strength)+grey*tint.blue()*strength/255)/100);
                break;
            case 11:
                row[x] = color(r*(100-strength+strength*tint.red()/255)/100,
                               g*(100-strength+strength*tint.green()/255)/100,
                               b*(100-strength+strength*tint.blue()/255)/100);
                break;
            case 12:
                row[x] = color((r*(100-strength)+tint.red()*strength)/100,
                               (g*(100-strength)+tint.green()*strength)/100,
                               (b*(100-strength)+tint.blue()*strength)/100);
                break;
            case 13:
                if (std::abs(r-tint.red()) + std::abs(g-tint.green()) + std::abs(b-tint.blue()) > strength*7)
                    row[x] = color(grey, grey, grey);
                break;
            }
        }
    }
    return output;
}
}

ScreenEditor::ScreenEditor(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto addButton = [this](QHBoxLayout* row, const QString& name, const std::function<void()>& clicked) {
        auto* widget = new QPushButton(name, this);
        row->addWidget(widget);
        connect(widget, &QPushButton::clicked, this, clicked);
        return widget;
    };
    auto* libraryRow = new QHBoxLayout;
    library_ = new QComboBox(this);
    library_->setAccessibleName(ui("Видеотека"));
    libraryRow->addWidget(library_, 1);
    addButton(libraryRow, ui("Изображение / GIF"), [this] { run([this] { importMedia(false); }); });
    addButton(libraryRow, ui("Импорт видео"), [this] { run([this] { importMedia(true); }); });
    addButton(libraryRow, ui("Копировать"), [this] {
        if (library_->currentIndex() >= 0)
            run([this] { auto copy = clips_.at(library_->currentIndex()); copy.name += ui(" — копия"); addClip(copy); });
    });
    addButton(libraryRow, ui("Удалить"), [this] {
        const int index = library_->currentIndex();
        if (index >= 0) {
            clips_.removeAt(index);
            library_->removeItem(index);
            updateFrames();
        }
    });
    layout->addLayout(libraryRow);

    preview_ = new QLabel(this);
    preview_->setObjectName("tftPreview");
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setFixedSize(480, 270);
    layout->addWidget(preview_, 0, Qt::AlignHCenter);

    auto* playback = new QHBoxLayout;
    play_ = addButton(playback, ui("Воспроизвести"), [this] { setPlaying(!player_->isActive()); });
    playback->addWidget(new QLabel(ui("Задержка кадра"), this));
    delay_ = new QSpinBox(this);
    delay_->setRange(10, 510);
    delay_->setSingleStep(10);
    delay_->setSuffix(ui(" мс"));
    connect(delay_, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { if (auto* frame = currentFrame()) frame->delayMs = value; });
    playback->addWidget(delay_);
    addButton(playback, ui("Копировать кадр"), [this] {
        const int clip = library_->currentIndex(), row = timeline_->currentRow();
        if (clip < 0 || row < 0) return;
        auto& current = clips_[clip].frames;
        if (current.size() >= maxFrames_ - 1) {
            if (statusChanged) statusChanged(ui("Достигнут предел кадров для клавиатуры."));
            return;
        }
        const auto copy = current.at(row);
        current.insert(row + 1, copy);
        updateFrames(row + 1);
    });
    addButton(playback, ui("Удалить кадр"), [this] {
        const int clip = library_->currentIndex(), row = timeline_->currentRow();
        if (clip < 0 || row < 0 || clips_[clip].frames.size() <= 1) return;
        clips_[clip].frames.removeAt(row);
        updateFrames(row);
    });
    addButton(playback, ui("Сохранить PNG"), [this] {
        const auto* frame = currentFrame();
        if (!frame) return;
        const auto path = QFileDialog::getSaveFileName(this, ui("Сохранить кадр"), "frame.png", "PNG (*.png)");
        if (!path.isEmpty() && !frame->image.save(path, "PNG") && statusChanged)
            statusChanged(ui("Не удалось сохранить кадр."));
    });
    playback->addStretch();
    layout->addLayout(playback);

    timeline_ = new QListWidget(this);
    timeline_->setAccessibleName(ui("Кадры анимации"));
    timeline_->setViewMode(QListView::IconMode);
    timeline_->setFlow(QListView::LeftToRight);
    timeline_->setWrapping(false);
    timeline_->setMovement(QListView::Static);
    timeline_->setIconSize(QSize(78, 44));
    timeline_->setFixedHeight(95);
    layout->addWidget(timeline_);

    auto* tools = new QHBoxLayout;
    addButton(tools, "−", [this] { changeZoom(-1); })->setToolTip(ui("Уменьшить масштаб"));
    addButton(tools, "+", [this] { changeZoom(1); })->setToolTip(ui("Увеличить масштаб"));
    addButton(tools, ui("Повернуть"), [this] {
        if (auto* frame = currentFrame())
            changeImage(fitDisplayImage(frame->image.transformed(QTransform().rotate(90))));
    });
    addButton(tools, ui("Отразить"), [this] { if (auto* frame = currentFrame()) changeImage(frame->image.mirrored(true, false)); });
    addButton(tools, ui("Текст"), [this] {
        const auto* frame = currentFrame();
        if (!frame) return;
        bool accepted;
        const auto text = QInputDialog::getText(this, ui("Текст на кадре"), ui("Подпись"), QLineEdit::Normal, {}, &accepted);
        if (!accepted || text.isEmpty()) return;
        QImage next = frame->image;
        QPainter painter(&next);
        painter.setPen(editColor_);
        auto font = painter.font();
        font.setPixelSize(18);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(next.rect().adjusted(5, 5, -5, -5), Qt::AlignCenter | Qt::TextWordWrap, text);
        painter.end();
        changeImage(next);
    });
    paint_ = new QComboBox(this);
    paint_->addItems({ui("Указатель"), ui("Кадрировать"), ui("Перо"), ui("Прямоугольник"), ui("Эллипс"), ui("Звезда")});
    tools->addWidget(paint_, 1);
    addButton(tools, ui("Отменить"), [this] { transferHistory(undo_, redo_); });
    addButton(tools, ui("Повторить"), [this] { transferHistory(redo_, undo_); });
    layout->addLayout(tools);
    auto* filters = new QHBoxLayout;
    filter_ = new QComboBox(this);
    filter_->addItems({ui("Оттенки серого"), ui("Инверсия"), ui("Сепия"), ui("Яркость"), ui("Пикселизация"), ui("Размытие"),
                       ui("Тиснение"), ui("Шум"), ui("Убрать белый"), ui("Резкость"), ui("Цветовой оттенок"),
                       ui("Умножение"), ui("Смешивание"), ui("Цветовой фильтр")});
    filters->addWidget(filter_, 1);
    strength_ = new QSpinBox(this);
    strength_->setRange(1, 100);
    strength_->setValue(50);
    strength_->setSuffix("%");
    filters->addWidget(strength_);
    addButton(filters, ui("Цвет"), [this] {
        const auto candidate = QColorDialog::getColor(editColor_, this);
        if (candidate.isValid())
            editColor_ = candidate;
    });
    addButton(filters, ui("Применить фильтр"), [this] { filterFrame(); });
    layout->addLayout(filters);

    player_ = new QTimer(this);
    player_->setSingleShot(true);
    connect(player_, &QTimer::timeout, this, [this] { playNext(); });
    connect(library_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { updateFrames(); });
    connect(timeline_, &QListWidget::currentRowChanged, this, [this] {
        undo_.clear();
        redo_.clear();
        updatePreview();
    });
    preview_->installEventFilter(this);
    updatePreview();
}

void ScreenEditor::setFrameLimit(int count) { maxFrames_ = std::clamp(count, 2, 140); }

const QVector<DisplayFrame>& ScreenEditor::frames() const {
    static const QVector<DisplayFrame> empty;
    const int clip = library_->currentIndex();
    return clip < 0 ? empty : clips_.at(clip).frames;
}

void ScreenEditor::importMedia(bool video) {
    const auto path = QFileDialog::getOpenFileName(this, video ? ui("Импорт видео") : ui("Импорт изображения"),
        {}, video ? ui("Видео (*.mp4 *.mkv *.webm *.avi *.mov)") : ui("Изображения (*.gif *.png *.jpg *.jpeg *.bmp)"));
    if (path.isEmpty()) return;
    if (clips_.size() >= ClipLimit)
        throw std::runtime_error("В видеотеке уже восемь файлов. Удалите один, чтобы импортировать другой.");
    auto frames = video ? readDisplayVideo(path, maxFrames_) : readDisplayImages(path, maxFrames_);
    const int count = frames.size();
    addClip({QFileInfo(path).fileName(), std::move(frames)});
    if (statusChanged)
        statusChanged(video ? QString(ui("Импортировано кадров: %1 · 10 кадров/с")).arg(count)
                            : QString(ui("Импортировано кадров: %1")).arg(count));
}

void ScreenEditor::addClip(Clip clip) {
    if (clips_.size() >= ClipLimit)
        throw std::runtime_error("В видеотеке уже восемь файлов.");
    clips_.append(std::move(clip));
    library_->addItem(clips_.last().name);
    library_->setCurrentIndex(clips_.size() - 1);
}

DisplayFrame* ScreenEditor::currentFrame() {
    const int clip = library_->currentIndex(), row = timeline_->currentRow();
    if (clip < 0 || row < 0 || row >= clips_[clip].frames.size())
        return nullptr;
    return &clips_[clip].frames[row];
}

void ScreenEditor::updateFrames(int selected) {
    setPlaying(false);
    {
        const QSignalBlocker lock(timeline_);
        timeline_->clear();
        int number = 0;
        for (const auto& frame : frames()) {
            auto* item = new QListWidgetItem(QIcon(QPixmap::fromImage(frame.image)), QString::number(++number));
            timeline_->addItem(item);
        }
    }
    undo_.clear();
    redo_.clear();
    zoom_ = 1;
    viewCenter_ = QPoint(120, 67);
    timeline_->setCurrentRow(std::min(selected, timeline_->count() - 1));
    updatePreview();
}

void ScreenEditor::updatePreview() {
    const auto* frame = currentFrame();
    if (!frame) {
        preview_->setText(ui("Импортируйте изображение, GIF или видео"));
        return;
    }
    const QSignalBlocker lock(delay_);
    delay_->setValue(frame->delayMs);
    showImage(frame->image);
}

QRect ScreenEditor::frameViewport() const {
    const int width = FrameWidth / zoom_;
    const int height = FrameHeight / zoom_;
    return QRect(std::clamp(viewCenter_.x()-width/2, 0, FrameWidth-width),
                 std::clamp(viewCenter_.y()-height/2, 0, FrameHeight-height), width, height);
}

void ScreenEditor::showImage(const QImage& image) {
    preview_->setPixmap(QPixmap::fromImage(image.copy(frameViewport())).scaled(preview_->size(), Qt::IgnoreAspectRatio,
                                                                               Qt::FastTransformation));
}

void ScreenEditor::changeZoom(int delta) {
    zoom_ = std::clamp(zoom_ + delta, 1, 4);
    viewCenter_ = frameViewport().center();
    updatePreview();
}

void ScreenEditor::changeImage(QImage image) {
    auto* frame = currentFrame();
    if (!frame) return;
    setPlaying(false);
    if (undo_.size() >= HistoryLimit)
        undo_.removeFirst();
    undo_.append(frame->image);
    redo_.clear();
    frame->image = std::move(image);
    timeline_->currentItem()->setIcon(QIcon(QPixmap::fromImage(frame->image)));
    updatePreview();
}

void ScreenEditor::transferHistory(QVector<QImage>& from, QVector<QImage>& to) {
    auto* frame = currentFrame();
    if (!frame || from.isEmpty()) return;
    setPlaying(false);
    to.append(frame->image);
    frame->image = from.takeLast();
    timeline_->currentItem()->setIcon(QIcon(QPixmap::fromImage(frame->image)));
    updatePreview();
}

void ScreenEditor::filterFrame() {
    if (const auto* frame = currentFrame())
        changeImage(filterImage(frame->image, filter_->currentIndex(), strength_->value(), editColor_));
}

void ScreenEditor::setPlaying(bool on) {
    player_->stop();
    play_->setText(on && currentFrame() ? ui("Пауза") : ui("Воспроизвести"));
    if (on && currentFrame())
        player_->start(std::clamp(currentFrame()->delayMs, 10, 510));
}

void ScreenEditor::playNext() {
    if (timeline_->count() == 0) return;
    timeline_->setCurrentRow((timeline_->currentRow() + 1) % timeline_->count());
    player_->start(std::clamp(currentFrame()->delayMs, 10, 510));
}

bool ScreenEditor::eventFilter(QObject* object, QEvent* event) {
    if (object != preview_ || !currentFrame())
        return QWidget::eventFilter(object, event);
    if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseMove
        && event->type() != QEvent::MouseButtonRelease)
        return QWidget::eventFilter(object, event);

    const auto* mouse = static_cast<QMouseEvent*>(event);
    const auto cursor = mouse->pos();
    const auto viewport = frameViewport();
    const auto point = viewport.topLeft() + QPoint(std::clamp(cursor.x()*viewport.width()/preview_->width(), 0, viewport.width()-1),
                                                   std::clamp(cursor.y()*viewport.height()/preview_->height(), 0, viewport.height()-1));
    const int tool = paint_->currentIndex();
    if (tool == 0) {
        if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
            panStart_ = cursor;
            panning_ = zoom_ > 1;
        } else if (panning_ && event->type() == QEvent::MouseMove && mouse->buttons().testFlag(Qt::LeftButton)) {
            const auto displacement = cursor - panStart_;
            const QPoint pan(displacement.x()*viewport.width()/preview_->width(),
                             displacement.y()*viewport.height()/preview_->height());
            if (!pan.isNull()) {
                viewCenter_ = viewport.center() - pan;
                panStart_ = cursor;
                updatePreview();
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            panning_ = false;
        }
        return QWidget::eventFilter(object, event);
    }
    if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
        setPlaying(false);
        dragStart_ = dragEnd_ = point;
        stroke_ = currentFrame()->image;
        return true;
    }
    if (stroke_.isNull())
        return QWidget::eventFilter(object, event);
    if (event->type() == QEvent::MouseMove && tool == 2 && mouse->buttons().testFlag(Qt::LeftButton)) {
        QPainter painter(&stroke_);
        painter.setPen(QPen(editColor_, 2, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(dragEnd_, point);
        painter.end();
        dragEnd_ = point;
        showImage(stroke_);
        return true;
    }
    if (event->type() != QEvent::MouseButtonRelease || mouse->button() != Qt::LeftButton)
        return true;
    QImage result = std::exchange(stroke_, QImage{});
    const auto area = QRect(dragStart_, point).normalized();
    if (tool == 1) {
        if (area.width() > 5 && area.height() > 5)
            changeImage(fitDisplayImage(result.copy(area)));
        return true;
    }
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(editColor_, 2));
    if (tool == 2) painter.drawLine(dragEnd_, point);
    if (tool == 3) painter.drawRect(area);
    if (tool == 4) painter.drawEllipse(area);
    if (tool == 5) {
        QPolygonF star;
        constexpr double Pi = 3.14159265358979323846;
        for (int index = 0; index < 10; ++index) {
            const double angle = index * Pi / 5 - Pi / 2;
            const double scale = index % 2 ? .4 : 1;
            star << QPointF(area.center()) + QPointF(area.width() * .5 * scale * std::cos(angle),
                                                   area.height() * .5 * scale * std::sin(angle));
        }
        painter.drawPolygon(star);
    }
    painter.end();
    changeImage(result);
    return true;
}
