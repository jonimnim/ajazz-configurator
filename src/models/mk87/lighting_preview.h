#pragma once

#include <QByteArray>
#include <QColor>
#include <QtGlobal>

QColor previewKeyColor(int slot, const QByteArray& effect, const QByteArray& palette, qint64 elapsedMs);
