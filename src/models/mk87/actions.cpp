#include "models/mk87/actions.h"
#include "widgets/preferences.h"
#include "models/mk87/keyboard.h"

const QVector<KeyAction>& specialKeyActions() {
    static const QVector<KeyAction> actions{
        {ui("Левый клик"), keyEntry(1,1,1)}, {ui("Средний клик"), keyEntry(1,1,4)},
        {ui("Правый клик"), keyEntry(1,1,2)}, {ui("Прокрутка вверх"), keyEntry(1,3,1)},
        {ui("Прокрутка вниз"), keyEntry(1,3,255)}, {ui("Кнопка мыши вперёд"), keyEntry(1,1,16)},
        {ui("Кнопка мыши назад"), keyEntry(1,1,8)}, {ui("Мой компьютер"), keyEntry(3,0x94,1)},
        {ui("Калькулятор"), keyEntry(3,0x92,1)}, {ui("Электронная почта"), keyEntry(3,0x8A,1)},
        {ui("Мультимедиа"), keyEntry(3,0x83,1)}, {ui("Воспроизведение / пауза"), keyEntry(3,0xCD)},
        {ui("Остановить"), keyEntry(3,0xB7)}, {ui("Предыдущий трек"), keyEntry(3,0xB6)},
        {ui("Следующий трек"), keyEntry(3,0xB5)}, {ui("Громче"), keyEntry(3,0xE9)},
        {ui("Тише"), keyEntry(3,0xEA)}, {ui("Отключить звук"), keyEntry(3,0xE2)},
        {ui("Главная страница"), keyEntry(3,0x23,2)}, {ui("Обновить страницу"), keyEntry(3,0x27,2)},
        {ui("Вперёд"), keyEntry(3,0x25,2)}, {ui("Назад"), keyEntry(3,0x24,2)},
        {ui("Избранное"), keyEntry(3,0x2A,2)}, {ui("Поиск"), keyEntry(3,0x21,2)}
    };
    return actions;
}

const QVector<KeyAction>& firmwareKeyActions() {
    static const QVector<KeyAction> actions{
        {"Bluetooth 1", keyEntry(13,0,0,2)}, {"Bluetooth 2", keyEntry(13,0,0,3)},
        {"Bluetooth 3", keyEntry(13,0,0,4)}, {ui("Переподключение 2,4 ГГц"), keyEntry(13,0,0,5)},
        {ui("Показать заряд батареи"), keyEntry(13,0,0,7)}, {ui("Сменить эффект"), keyEntry(13,0,0,11)},
        {ui("Сменить цвет подсветки"), keyEntry(13,0,0,12)}, {ui("Увеличить яркость"), keyEntry(13,0,0,13)},
        {ui("Уменьшить яркость"), keyEntry(13,0,0,14)}, {ui("Ускорить эффект"), keyEntry(13,0,0,15)},
        {ui("Замедлить эффект"), keyEntry(13,0,0,16)}, {ui("Выключить подсветку"), keyEntry(13,0,0,17)},
        {ui("Заблокировать Win"), keyEntry(13,0,0,22)}, {ui("Сменить боковой эффект"), keyEntry(13,0,0,23)},
        {ui("Сменить боковой цвет"), keyEntry(13,0,0,24)}, {ui("Выключить экран"), keyEntry(13,0,0,39)},
        {ui("Режим энкодера"), keyEntry(13,0,0,46)}, {ui("Режим GIF"), keyEntry(13,0,0,63)},
        {ui("Пользовательская подсветка 1"), keyEntry(13,0,0,71)}, {ui("Пользовательская подсветка 2"), keyEntry(13,0,0,72)},
        {ui("Сменить направления стрелок"), keyEntry(13,0,0,78)}, {ui("Китайский на TFT"), keyEntry(13,0,0,84)},
        {ui("Английский на TFT"), keyEntry(13,0,0,85)}, {ui("Подсветка логотипа"), keyEntry(13,0,0,89)},
        {ui("Пользовательская подсветка 3"), keyEntry(13,0,0,98)}, {ui("Запись подсветки"), keyEntry(13,0,0,99)},
        {ui("Подсветка под экраном"), keyEntry(13,0,0,138)}, {ui("Заводской сброс"), keyEntry(13,0,0,1)}
    };
    return actions;
}
