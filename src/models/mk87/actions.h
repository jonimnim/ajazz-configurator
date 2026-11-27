#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

struct KeyAction {
    QString name;
    QByteArray entry;
};

const QVector<KeyAction>& specialKeyActions();
const QVector<KeyAction>& firmwareKeyActions();
