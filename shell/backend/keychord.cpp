#include "keychord.h"

#include <QHash>
#include <QStringList>

#include <linux/input-event-codes.h>

QList<int> KeyChord::parse(const QString &chord)
{
    static const QHash<QString, int> names = {
        {QStringLiteral("ctrl"), KEY_LEFTCTRL}, {QStringLiteral("shift"), KEY_LEFTSHIFT},
        {QStringLiteral("alt"), KEY_LEFTALT}, {QStringLiteral("meta"), KEY_LEFTMETA},
        {QStringLiteral("comma"), KEY_COMMA}, {QStringLiteral("period"), KEY_DOT},
        {QStringLiteral("left"), KEY_LEFT}, {QStringLiteral("right"), KEY_RIGHT},
        {QStringLiteral("up"), KEY_UP}, {QStringLiteral("down"), KEY_DOWN},
        {QStringLiteral("return"), KEY_ENTER}, {QStringLiteral("escape"), KEY_ESC},
        {QStringLiteral("tab"), KEY_TAB}, {QStringLiteral("space"), KEY_SPACE},
        {QStringLiteral("backspace"), KEY_BACKSPACE}, {QStringLiteral("delete"), KEY_DELETE},
        {QStringLiteral("f11"), KEY_F11}, {QStringLiteral("equal"), KEY_EQUAL}, {QStringLiteral("minus"), KEY_MINUS},
    };
    // evdev letter codes follow the QWERTY rows, not the alphabet
    static const int letters[26] = {KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
                                    KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z};
    static const int digits[10] = {KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9};
    QList<int> out;
    const QStringList parts = chord.toLower().split(u'+', Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        int code = names.value(p.trimmed(), -1);
        if (code < 0 && p.size() == 1 && p[0] >= u'a' && p[0] <= u'z')
            code = letters[p[0].unicode() - 'a'];
        if (code < 0 && p.size() == 1 && p[0] >= u'0' && p[0] <= u'9')
            code = digits[p[0].unicode() - '0'];
        if (code < 0)
            return {};
        out << code;
    }
    return out;
}
