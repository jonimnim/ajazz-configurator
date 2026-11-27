#include "widgets/preferences.h"

#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QRegularExpression>
#include <QSettings>
#include <QStyleHints>

namespace {
bool currentDark = true;
bool themeLoaded = false;
}

QString ui(const char* text) {
    static const bool english = QSettings().value("interface/language", "ru").toString() == "en";
    const auto source = QString::fromUtf8(text);
    if (!english)
        return source;
    static const auto translations = [] {
        QFile file(":/styles/en.json");
        if (!file.open(QIODevice::ReadOnly))
            return QJsonObject{};
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    return translations.value(source).toString(source);
}

bool darkTheme() { return currentDark; }

void applyTheme(int mode) {
    bool systemDark = QApplication::palette().color(QPalette::Window).lightness() < 128;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown)
        systemDark = scheme == Qt::ColorScheme::Dark;
#endif
    const bool requestedDark = mode == 0 || (mode == 2 && systemDark);
    if (themeLoaded && requestedDark == currentDark)
        return;
    currentDark = requestedDark;
    themeLoaded = true;
    QFile file(":/styles/workspace.qss");
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto source = QString::fromUtf8(file.readAll());
    if (currentDark) {
        qApp->setStyleSheet(source);
        return;
    }
    static const QHash<QString, QString> colors{
        {"#141d20","#eff5f4"}, {"#e7efef","#202f30"}, {"#10181b","#e1ece9"},
        {"#29363b","#b8cbc8"}, {"#eaf5f2","#142c29"}, {"#eff8f6","#122e29"},
        {"#a8babc","#4e6664"}, {"#80dbc2","#14775f"}, {"#19262a","#e0eeea"},
        {"#29393d","#adcbc3"}, {"#b7cacc","#334b47"}, {"#1a262a","#ffffff"},
        {"#2e3e42","#b7cfca"}, {"#182327","#dfeae8"}, {"#334246","#adc4c0"},
        {"#243236","#f3f8f6"}, {"#3a4b50","#aec7c1"}, {"#70938e","#549786"},
        {"#2a3e41","#deefea"}, {"#64e6c6","#258c71"}, {"#869799","#687c7a"},
        {"#324246","#c7d6d3"}, {"#6ae4c7","#72d9bd"}, {"#102a24","#102a24"},
        {"#96f2db","#9de8d2"}, {"#b4f7e7","#86d4bc"}, {"#293d39","#dce8e4"},
        {"#8ca9a0","#678278"}, {"#3a5750","#adcbc3"}, {"#c3d2d3","#344c48"},
        {"#202c31","#d3e6e1"}, {"#8bf0d5","#125e4d"}, {"#204039","#bee6db"},
        {"#2b534a","#8ac7b7"}, {"#285048","#d0ece4"}, {"#b1f8e4","#124e40"},
        {"#5ac0aa","#64b9a2"}, {"#29363c","#f2f7f6"}, {"#45565c","#a7beb9"},
        {"#35474e","#93ada8"}, {"#10191d","#d3e1df"}, {"#779b9c","#355e5a"},
        {"#34494e","#adc5c1"}, {"#79b4aa","#419f8b"}, {"#849497","#657c7a"},
        {"#374b4f","#c1d5d1"}, {"#55bba5","#39a98f"}, {"#9fe8d8","#8bc5b7"},
        {"#627e80","#708b88"}, {"#a1f2de","#65b9a4"}, {"#2e3a3b","#e1e9e7"},
        {"#425556","#bacfcb"}, {"#18262a","#fcfefd"}, {"#355d54","#bee6db"},
        {"#223b38","#e1f4ec"}, {"#547870","#93b6ab"}, {"#172326","#f5fbf8"},
        {"#405253","#b3cbc4"}, {"#415958","#96b7b0"}
    };
    static const QRegularExpression hex("#[0-9a-f]{6}");
    auto matches = hex.globalMatch(source);
    QString style;
    int position = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        style += source.mid(position, match.capturedStart() - position);
        style += colors.value(match.captured(), match.captured());
        position = match.capturedEnd();
    }
    style += source.mid(position);
    qApp->setStyleSheet(style);
}
