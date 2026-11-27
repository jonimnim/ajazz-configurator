#include "models/mk87/lighting_preview.h"
#include "models/mk87/keyboard.h"
#include "models/mk87/layout.h"

#include <QHash>
#include <QPointF>
#include <algorithm>
#include <cmath>

namespace {

double fraction(double value) { return value - std::floor(value); }
double wave(double value) { return 0.5 + 0.5 * std::cos(6.283185307 * value); }

double pulse(double distance, double width) {
    return std::max(0.0, 1.0 - std::abs(distance) / width);
}

QColor rgbAt(const QByteArray& data, int index) {
    return QColor(byteAt(data, index), byteAt(data, index + 1), byteAt(data, index + 2));
}

const QHash<int, QPointF>& keyPositions() {
    static const auto positions = [] {
        QHash<int, QPointF> result;
        const auto& rows = keyRows();
        int maxWidth = 0;
        for (const auto& row : rows) {
            int width = 0;
            for (const auto& key : row)
                width += key.width;
            maxWidth = std::max(maxWidth, width);
        }
        for (int y = 0; y < rows.size(); ++y) {
            int x = 0;
            for (const auto& key : rows.at(y)) {
                if (key.slot >= 0)
                    result.insert(key.slot, QPointF((x + key.width / 2.0) / maxWidth, (y + 0.5) / rows.size()));
                x += key.width;
            }
        }
        return result;
    }();
    return positions;
}
}

QColor previewKeyColor(int slot, const QByteArray& effect, const QByteArray& palette, qint64 elapsedMs) {
    const int mode = byteAt(effect, 0);
    const int brightness = byteAt(effect, 9);
    if (mode == 0 || brightness <= 1)
        return Qt::black;

    const auto position = keyPositions().value(slot);
    const double x = position.x(), y = position.y();
    const double time = double(elapsedMs) * (1 + byteAt(effect, 10)) / 5000.0;
    const double seed = fraction(slot * 0.618033989);
    const int direction = byteAt(effect, 11);
    const double axis = direction == 1 ? 1 - x : direction == 2 ? 1 - y : direction == 3 ? y : x;
    double hue = x + 0.12 * y;
    double intensity = 1.0;

    // These patterns approximate the firmware effects using the physical layout.
    switch (mode) {
    case 2: intensity = pulse(x - fraction(time), .14) * pulse(y - wave(time / 2), .35); break;
    case 3: intensity = 1 - pulse(x - fraction(time), .16) * pulse(y - wave(time / 2), .45); break;
    case 4: intensity = std::pow(wave(time * .65 + seed), 7); hue += seed; break;
    case 5: intensity = pulse(fraction(time + seed) - y, .20); hue = .56 + .12 * seed; break;
    case 6: hue = seed + .3 * time; intensity = .45 + .55 * wave(time + seed); break;
    case 7: intensity = wave(time * .5); hue += time * .3; break;
    case 8: hue = time * .65; break;
    case 9: hue = 1.6 * std::hypot(x - .5, y - .85) - time; break;
    case 10: hue = 2 * axis - time; intensity = .35 + .65 * wave(hue); break;
    case 11: hue = axis - time; break;
    case 12: hue = axis + .22 * wave(y + time) - time * .75; break;
    case 13:
    case 14:
    case 15: {
        const double age = fraction(time * .8);
        const double step = std::floor(time * .8);
        const double distance = std::hypot(x - (.15 + .7 * fraction(step * .382)),
                                           y - (.25 + .5 * fraction(step * .618)));
        intensity = mode == 15 ? pulse(distance - age * .9, .18)
                               : pulse(distance, mode == 13 ? .085 : .22) * (1 - age);
        hue += time;
        break;
    }
    case 16: hue = axis * 2 - time; intensity = .4 + .6 * wave(hue); break;
    case 17: hue = x + wave(y + time * .5) * .35; intensity = .4 + .6 * wave(x * 2 - time); break;
    case 18: hue = axis + .4 * y; intensity = pulse(fraction(axis + .3 * y - time) - .5, .25); break;
    case 19: intensity = pulse(x - wave(time * .6), .25); hue += time; break;
    }

    QColor color;
    if (mode == 128 || mode == 20 || mode == 21)
        color = rgbAt(palette, slot * 4 + 1);
    else if (byteAt(effect, 8) == 0 && mode != 6 && mode != 8)
        color = rgbAt(effect, 1);
    else
        color = QColor::fromHsvF(fraction(hue), .9, 1);

    const double scale = intensity * (brightness - 1) / 5.0;
    return QColor(int(color.red() * scale), int(color.green() * scale), int(color.blue() * scale));
}
