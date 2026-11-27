#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

struct Key {
    int slot;
    int usage;
    const char* name;
    int width = 4;
};

const QVector<QVector<Key>>& keyRows();
QString usageName(int usage);
QString describeEntry(const QByteArray& entry);
