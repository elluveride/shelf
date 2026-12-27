#include "keylayouts.h"

#include <QSet>
#include <QStringList>

#include <xkbcommon/xkbcommon.h>

#include <memory>

using namespace Qt::StringLiterals;

KeyLayout KeyLayout::fromId(const QString &id)
{
    const qsizetype open = id.indexOf(u'(');
    return open < 0 ? KeyLayout{id, {}} : KeyLayout{id.left(open), id.mid(open + 1).chopped(1)};
}

QList<KeyLayout> KeyLayouts::parse(const QString &layouts, const QString &variants)
{
    QList<KeyLayout> out;
    const QStringList l = layouts.split(u','), v = variants.split(u',');
    for (qsizetype i = 0; i < l.size(); ++i)
        if (const QString name = l.at(i).trimmed(); !name.isEmpty())
            out << KeyLayout{name, v.value(i).trimmed()};
    return out;
}

bool KeyLayouts::typesLatin(const KeyLayout &l)
{
    static QHash<QString, bool> known;
    if (const auto it = known.constFind(l.id()); it != known.constEnd())
        return *it;
    const std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> ctx(xkb_context_new(XKB_CONTEXT_NO_FLAGS), &xkb_context_unref);
    if (!ctx)
        return true;
    xkb_context_set_log_level(ctx.get(), XKB_LOG_LEVEL_CRITICAL);
    const QByteArray layout = l.layout.toUtf8(), variant = l.variant.toUtf8();
    const xkb_rule_names names{nullptr, nullptr, layout.constData(), variant.constData(), ""};
    const std::unique_ptr<xkb_keymap, decltype(&xkb_keymap_unref)> map(xkb_keymap_new_from_names(ctx.get(), &names, XKB_KEYMAP_COMPILE_NO_FLAGS), &xkb_keymap_unref);
    bool ok = false;
    if (map) {
        QSet<quint32> typed;
        for (xkb_keycode_t k = xkb_keymap_min_keycode(map.get()); k <= xkb_keymap_max_keycode(map.get()); ++k)
            for (xkb_level_index_t level = 0; level < std::min<xkb_level_index_t>(2, xkb_keymap_num_levels_for_key(map.get(), k, 0)); ++level) {
                const xkb_keysym_t *syms = nullptr;
                const int n = xkb_keymap_key_get_syms_by_level(map.get(), k, 0, level, &syms);
                for (int i = 0; i < n; ++i)
                    typed.insert(xkb_keysym_to_utf32(syms[i]));
            }
        ok = true;
        for (const char c : "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
            ok = ok && (!c || typed.contains(quint32(c)));
    }
    known.insert(l.id(), ok);
    return ok;
}

QString KeyLayouts::nameOf(const KeyLayout &l, const QHash<QString, QString> &xkbNames)
{
    return l == KeyLayout{u"us"_s, {}} ? u"U.S."_s : xkbNames.value(l.id());
}

QString KeyLayouts::badge(const KeyLayout &l) { return l.layout.left(2).toUpper(); }
