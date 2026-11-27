#pragma once

#include "core/transport.h"

#include <QImage>
#include <QString>
#include <QVector>
#include <functional>

struct DisplayFrame {
    QImage image;
    int delayMs = 100;
};

QImage fitDisplayImage(const QImage& image);
QVector<DisplayFrame> readDisplayImages(const QString& path, int maxFrames);
QVector<DisplayFrame> readDisplayVideo(const QString& path, int maxFrames);
QByteArray prepareDisplayAnimation(const QVector<DisplayFrame>& frames, int maxFrames, bool bigEndian);
QByteArray prepareDisplayAnimation(const QString& path, int maxFrames, bool bigEndian);
void writeDisplayAnimation(Transport& screen, const QByteArray& animation, const std::function<void(int)>& progress);
