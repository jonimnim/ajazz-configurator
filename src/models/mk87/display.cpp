#include "models/mk87/display.h"
#include "models/mk87/keyboard.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <stdexcept>

namespace {
constexpr int Width = 240;
constexpr int Height = 135;
constexpr int FrameBytes = Width * Height * 2;
constexpr int TableBytes = 256;
constexpr int ChunkBytes = 4096;

QByteArray encodeFrame(QImage frame, bool bigEndian) {
    frame = fitDisplayImage(frame);
    QByteArray result(FrameBytes, '\0');
    for (int y = 0; y < Height; ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
        for (int x = 0; x < Width; ++x) {
            const auto pixel = line[x];
            const int rgb = ((qRed(pixel) >> 3) << 11) | ((qGreen(pixel) >> 2) << 5) | (qBlue(pixel) >> 3);
            const int offset = (y * Width + x) * 2;
            result[offset + int(bigEndian)] = char(rgb & 255);
            result[offset + int(!bigEndian)] = char(rgb >> 8);
        }
    }
    return result;
}
}

QImage fitDisplayImage(const QImage& image) {
    if (image.size() == QSize(Width, Height))
        return image.convertToFormat(QImage::Format_RGB32);
    const auto frame = image.scaled(Width, Height, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return frame.copy((frame.width() - Width) / 2, (frame.height() - Height) / 2, Width, Height)
        .convertToFormat(QImage::Format_RGB32);
}

QVector<DisplayFrame> readDisplayImages(const QString& path, int maxFrames) {
    if (maxFrames < 2 || maxFrames > 140 || QFileInfo(path).size() > 25 * 1024 * 1024)
        throw std::runtime_error("Неподдерживаемый экран или файл больше 25 МБ.");

    QImageReader reader(path);
    const auto size = reader.size();
    if (!size.isValid() || size.width() > 4096 || size.height() > 4096)
        throw std::runtime_error("Допустимы изображения размером до 4096 × 4096.");
    QVector<DisplayFrame> frames;
    while (frames.size() < maxFrames - 1 && reader.canRead()) {
        auto frame = reader.read();
        if (frame.isNull())
            throw std::runtime_error("Не удалось прочитать кадр изображения.");
        const int delayMs = reader.nextImageDelay();
        frames.append(DisplayFrame{fitDisplayImage(frame), delayMs > 0 ? delayMs : 100});
    }
    if (frames.isEmpty())
        throw std::runtime_error("Не удалось прочитать изображение.");
    if (reader.canRead())
        throw std::runtime_error("В анимации слишком много кадров для этой клавиатуры.");
    return frames;
}

QVector<DisplayFrame> readDisplayVideo(const QString& path, int maxFrames) {
    if (maxFrames < 2 || maxFrames > 140 || !QFileInfo(path).isFile())
        throw std::runtime_error("Неподдерживаемый экран или видеофайл.");
    const auto executable = QStandardPaths::findExecutable("ffmpeg");
    if (executable.isEmpty())
        throw std::runtime_error("Для импорта видео нужен FFmpeg. Изображения и GIF доступны без него.");

    QProcess decoder;
    decoder.start(executable, {"-nostdin", "-v", "error", "-protocol_whitelist", "file",
        "-i", QFileInfo(path).absoluteFilePath(), "-map", "0:v:0", "-an", "-sn",
        "-vf", "fps=10,scale=240:135:force_original_aspect_ratio=increase,crop=240:135,setsar=1",
        "-frames:v", QString::number(maxFrames - 1), "-threads", "1",
        "-pix_fmt", "rgb24", "-f", "rawvideo", "pipe:1"});
    if (!decoder.waitForStarted(2000) || !decoder.waitForFinished(15000)) {
        decoder.kill();
        decoder.waitForFinished(1000);
        throw std::runtime_error("Не удалось завершить импорт видео за 15 секунд.");
    }
    const auto pixels = decoder.readAllStandardOutput();
    constexpr int VideoFrameBytes = Width * Height * 3;
    if (decoder.exitStatus() != QProcess::NormalExit || decoder.exitCode() != 0
        || pixels.isEmpty() || pixels.size() % VideoFrameBytes)
        throw std::runtime_error("FFmpeg не смог прочитать видеофайл.");
    QVector<DisplayFrame> frames;
    for (int offset = 0; offset < pixels.size(); offset += VideoFrameBytes) {
        const auto* start = reinterpret_cast<const uchar*>(pixels.constData() + offset);
        frames.append(DisplayFrame{QImage(start, Width, Height, Width * 3, QImage::Format_RGB888)
                                   .convertToFormat(QImage::Format_RGB32), 100});
    }
    return frames;
}

QByteArray prepareDisplayAnimation(const QVector<DisplayFrame>& frames, int maxFrames, bool bigEndian) {
    if (frames.isEmpty() || frames.size() >= maxFrames || maxFrames > 140)
        throw std::runtime_error("Число кадров выходит за пределы памяти клавиатуры.");
    QByteArray result(TableBytes, char(255));
    QByteArray last;
    int index = 0;
    for (const auto& frame : frames) {
        if (frame.image.isNull())
            throw std::runtime_error("Не удалось подготовить пустой кадр.");
        last = encodeFrame(frame.image, bigEndian);
        result += last;
        result[++index] = char(std::clamp((frame.delayMs + 5) / 10, 1, 51) * 5);
    }
    result += last;
    result[0] = char(++index);
    result[index] = 0;
    return result;
}

QByteArray prepareDisplayAnimation(const QString& path, int maxFrames, bool bigEndian) {
    return prepareDisplayAnimation(readDisplayImages(path, maxFrames), maxFrames, bigEndian);
}

void writeDisplayAnimation(Transport& screen, const QByteArray& animation, const std::function<void(int)>& progress) {
    if (animation.size() < TableBytes + 2 * FrameBytes
        || animation.size() != TableBytes + byteAt(animation, 0) * FrameBytes)
        throw std::runtime_error("Некорректный формат анимации.");
    const int count = (animation.size() + ChunkBytes - 1) / ChunkBytes;
    for (int index = 0; index < count; ++index) {
        const int offset = index * ChunkBytes;
        QByteArray report(4105, '\0');
        const char header[]{char(0xAA), 0x50, char(index & 255), char(index >> 8),
                            char(count & 255), char(count >> 8), 0x50, 0x06};
        std::copy(std::begin(header), std::end(header), report.data() + 1);
        std::copy_n(animation.constData() + offset, std::min(ChunkBytes, int(animation.size()) - offset), report.data() + 9);
        screen.send(report);

        QElapsedTimer timer;
        timer.start();
        bool acknowledged = false;
        while (timer.elapsed() < 2000) {
            auto reply = screen.receive(static_cast<int>(2000 - timer.elapsed()));
            if (reply.size() == 65 && reply[0] == '\0')
                reply.remove(0, 1);
            if (reply.size() >= 2 && byteAt(reply, 0) == 0x55
                && (byteAt(reply, 1) == 0x41 || byteAt(reply, 1) == 0x50)) {
                acknowledged = true;
                break;
            }
        }
        if (!acknowledged)
            throw std::runtime_error("Экран не подтвердил загрузку кадра. Переподключите USB перед повтором.");
        progress((index + 1) * 100 / count);
    }
}
