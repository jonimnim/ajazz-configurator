#include "widgets/color_wheel.h"
#include "widgets/preferences.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace {

constexpr double Pi = 3.14159265358979323846;

double hueAt(double x, double y) {
    double hue = std::atan2(-y, x) / (2 * Pi);
    return hue < 0 ? hue + 1 : hue;
}

}

ColorWheel::ColorWheel(QWidget* parent) : QWidget(parent), wheel_(256, 256, QImage::Format_ARGB32_Premultiplied) {
    setObjectName("colorWheel");
    setMinimumSize(120, 120);
    setMaximumHeight(154);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(ui("Цветовой круг"));
    setCursor(Qt::CrossCursor);
    for (int y = 0; y < wheel_.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(wheel_.scanLine(y));
        for (int x = 0; x < wheel_.width(); ++x) {
            const double dx = (x + .5 - 128) / 128;
            const double dy = (y + .5 - 128) / 128;
            const double saturation = std::hypot(dx, dy);
            auto color = QColor::fromHsvF(hueAt(dx, dy), std::min(saturation, 1.0), 1.0);
            color.setAlphaF(std::clamp((1.0 - saturation) * 128 + .5, 0.0, 1.0));
            row[x] = qPremultiply(color.rgba());
        }
    }
}

void ColorWheel::setColor(const QColor& color) {
    color_ = color;
    update();
}

QRectF ColorWheel::wheelRect() const {
    const auto size = std::min(width(), height()) - 14.0;
    return QRectF((width() - size) / 2, (height() - size) / 2, size, size);
}

void ColorWheel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const auto wheel = wheelRect();
    painter.drawImage(wheel, wheel_);
    const double angle = std::max(0.0, double(color_.hsvHueF())) * 2 * Pi;
    const double radius = color_.hsvSaturationF() * wheel.width() / 2;
    const auto point = wheel.center() + QPointF(radius * std::cos(angle), -radius * std::sin(angle));
    painter.setBrush(color_);
    painter.setPen(QPen(QColor("#172022"), 3));
    painter.drawEllipse(point, 6, 6);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawEllipse(point, 6, 6);
    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor("#5fe0c3"), 1, Qt::DotLine));
        painter.drawEllipse(wheel.adjusted(-4, -4, 4, 4));
    }
}

void ColorWheel::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton)
        return;
    selectPoint(QPointF(event->pos()));
}

void ColorWheel::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons().testFlag(Qt::LeftButton))
        selectPoint(QPointF(event->pos()));
}

void ColorWheel::keyPressEvent(QKeyEvent* event) {
    double hue = std::max(0.0, double(color_.hsvHueF()));
    double saturation = color_.hsvSaturationF();
    switch (event->key()) {
    case Qt::Key_Left: hue -= .02; break;
    case Qt::Key_Right: hue += .02; break;
    case Qt::Key_Up: saturation += .05; break;
    case Qt::Key_Down: saturation -= .05; break;
    default: QWidget::keyPressEvent(event); return;
    }
    selectColor(QColor::fromHsvF(hue - std::floor(hue), std::clamp(saturation, 0.0, 1.0), 1));
}

void ColorWheel::selectPoint(const QPointF& point) {
    const auto wheel = wheelRect();
    const auto offset = (point - wheel.center()) / (wheel.width() / 2);
    selectColor(QColor::fromHsvF(hueAt(offset.x(), offset.y()), std::min(std::hypot(offset.x(), offset.y()), 1.0), 1));
}

void ColorWheel::selectColor(const QColor& color) {
    setColor(color);
    if (colorEdited)
        colorEdited(color);
}
