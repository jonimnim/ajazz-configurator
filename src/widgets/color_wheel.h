#pragma once

#include <QColor>
#include <QImage>
#include <QWidget>
#include <functional>

class ColorWheel final : public QWidget {
public:
    explicit ColorWheel(QWidget* parent = nullptr);
    void setColor(const QColor& color);
    std::function<void(const QColor&)> colorEdited;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QRectF wheelRect() const;
    void selectPoint(const QPointF& point);
    void selectColor(const QColor& color);

    QImage wheel_;
    QColor color_{Qt::white};
};
