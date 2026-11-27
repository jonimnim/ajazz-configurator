#include "models/mk87/layout.h"
#include "widgets/preferences.h"
#include "models/mk87/keyboard.h"
#include "models/mk87/actions.h"
#include <QStringList>

const QVector<QVector<Key>>& keyRows() {
    static const QVector<QVector<Key>> rows{
        {{0,41,"Esc",5},{-1,0,"",3},{1,58,"F1"},{2,59,"F2"},{3,60,"F3"},{4,61,"F4"},
         {-1,0,"",2},{5,62,"F5"},{6,63,"F6"},{7,64,"F7"},{8,65,"F8"},
         {-1,0,"",2},{9,66,"F9"},{10,67,"F10"},{11,68,"F11"},{12,69,"F12"}},
        {{16,53,"`"},{17,30,"1"},{18,31,"2"},{19,32,"3"},{20,33,"4"},{21,34,"5"},{22,35,"6"},{23,36,"7"},
         {24,37,"8"},{25,38,"9"},{26,39,"0"},{27,45,"-"},{28,46,"="},{92,42,"Backspace",8},
         {103,73,"Ins"},{104,74,"Home"},{105,75,"PgUp"}},
        {{32,43,"Tab",6},{33,20,"Q"},{34,26,"W"},{35,8,"E"},{36,21,"R"},{37,23,"T"},{38,28,"Y"},
         {39,24,"U"},{40,12,"I"},{41,18,"O"},{42,19,"P"},{43,47,"["},{44,48,"]"},{60,49,"\\",6},
         {106,76,"Del"},{107,77,"End"},{108,78,"PgDn"}},
        {{48,57,"Caps",7},{49,4,"A"},{50,22,"S"},{51,7,"D"},{52,9,"F"},{53,10,"G"},{54,11,"H"},
         {55,13,"J"},{56,14,"K"},{57,15,"L"},{58,51,";"},{59,52,"'"},{76,40,"Enter",9}},
        {{64,225,"Shift",9},{65,29,"Z"},{66,27,"X"},{67,6,"C"},{68,25,"V"},{69,5,"B"},{70,17,"N"},{71,16,"M"},
         {72,54,","},{73,55,"."},{74,56,"/"},{75,229,"RShift",11},{-1,0,""},{90,82,"↑"}},
        {{80,224,"Ctrl",5},{81,227,"Super",5},{82,226,"Alt",5},{83,44,"Space",25},{84,230,"RAlt",5},
         {85,175,"Fn",5},{86,101,"Menu",5},{87,228,"RCtrl",5},{88,80,"←"},{89,81,"↓"},{91,79,"→"}}
    };
    return rows;
}

QString usageName(int usage) {
    for (const auto& row : keyRows())
        for (const auto& key : row)
            if (key.slot >= 0 && key.usage == usage)
                return QString::fromUtf8(key.name);
    if (usage >= 89 && usage <= 98)
        return QString("Num %1").arg((usage - 88) % 10);
    switch (usage) {
    case 50: return "# / ~ (ISO)";
    case 70: return "Print Screen";
    case 71: return "Scroll Lock";
    case 72: return "Pause";
    case 83: return "Num Lock";
    case 84: return "Num /";
    case 85: return "Num *";
    case 86: return "Num −";
    case 87: return "Num +";
    case 88: return "Num Enter";
    case 99: return "Num .";
    case 231: return "Right Super";
    default: return QString("HID 0x%1").arg(usage, 2, 16, QLatin1Char('0'));
    }
}

QString describeEntry(const QByteArray& entry) {
    switch (byteAt(entry, 0)) {
    case 0: return ui("По умолчанию");
    case 2:
        if (byteAt(entry, 1) == 0)
            return usageName(byteAt(entry, 2));
        break;
    case 1:
    case 3:
        for (const auto& action : specialKeyActions())
            if (action.entry == entry)
                return action.name;
        break;
    case 6: return QString(ui("Макрос %1")).arg(byteAt(entry, 1) + 1);
    case 7: {
        QStringList parts{usageName(byteAt(entry, 1))};
        if (byteAt(entry, 2))
            parts.append(usageName(byteAt(entry, 2)));
        parts.append(usageName(byteAt(entry, 3)));
        return parts.join(" + ");
    }
    case 13:
        for (const auto& action : firmwareKeyActions())
            if (action.entry == entry)
                return action.name;
        return QString(ui("Встроенная функция %1")).arg(byteAt(entry, 3));
    }
    return QString("HID %1").arg(QString::fromLatin1(entry.toHex(' ')));
}
