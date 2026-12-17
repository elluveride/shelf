#pragma once
// D-Bus types of the xdg-desktop-portal impl interfaces Shelf implements (FileChooser, AppChooser, Access, ...).
// Spec: https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.impl.portal.FileChooser.html
#include <QDBusArgument>
#include <QList>
#include <QMetaType>
#include <QString>

// One rule of a filter: (u type, s pattern), type 0 = glob ("*.png"), 1 = MIME type ("image/png").
struct PortalFilterRule {
    uint type = 0;
    QString pattern;
    bool operator==(const PortalFilterRule &o) const { return type == o.type && pattern == o.pattern; }
};
// A named filter: (s name, a(us) rules), e.g. ("Images", [(0, "*.ico"), (1, "image/png")]).
struct PortalFilter {
    QString name;
    QList<PortalFilterRule> rules;
    bool operator==(const PortalFilter &o) const { return name == o.name && rules == o.rules; }
};
using PortalFilterList = QList<PortalFilter>;

// (s id, s label): one option of a choice, and also a chosen (id, value) pair in the results.
struct PortalChoiceOption {
    QString id;
    QString label;
    bool operator==(const PortalChoiceOption &o) const { return id == o.id && label == o.label; }
};
using PortalChoiceOptionList = QList<PortalChoiceOption>;
// (s id, s label, a(ss) options, s initial): a combo box, or a check box when options is empty
// (initial/values "true"/"false").
struct PortalChoice {
    QString id;
    QString label;
    PortalChoiceOptionList options;
    QString initial;
    bool operator==(const PortalChoice &o) const
    {
        return id == o.id && label == o.label && options == o.options && initial == o.initial;
    }
};
using PortalChoiceList = QList<PortalChoice>;

// (ddd): an sRGB colour, 0..1 per channel (Screenshot.PickColor)
struct PortalColor {
    double r = 0, g = 0, b = 0;
};

Q_DECLARE_METATYPE(PortalColor)
Q_DECLARE_METATYPE(PortalFilterRule)
Q_DECLARE_METATYPE(PortalFilter)
Q_DECLARE_METATYPE(PortalFilterList)
Q_DECLARE_METATYPE(PortalChoiceOption)
Q_DECLARE_METATYPE(PortalChoiceOptionList)
Q_DECLARE_METATYPE(PortalChoice)
Q_DECLARE_METATYPE(PortalChoiceList)

QDBusArgument &operator<<(QDBusArgument &arg, const PortalColor &c);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalColor &c);
QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterRule &r);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterRule &r);
QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &f);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &f);
QDBusArgument &operator<<(QDBusArgument &arg, const PortalChoiceOption &o);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalChoiceOption &o);
QDBusArgument &operator<<(QDBusArgument &arg, const PortalChoice &c);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalChoice &c);

namespace PortalTypes
{
// qDBusRegisterMetaType for all of the above (idempotent).
void registerTypes();
// The value of an option that arrives either demarshalled (in-process tests) or as a QDBusArgument (real calls).
template<typename T>
T value(const QVariant &v)
{
    if (v.canConvert<QDBusArgument>()) {
        T out;
        v.value<QDBusArgument>() >> out;
        return out;
    }
    return v.value<T>();
}
// "ay" options (current_folder, current_file, files entries): NUL-terminated bytes -> path.
QString bytePath(const QVariant &v);
QByteArray pathBytes(const QString &path);   // the reverse (NUL-terminated)
} // namespace PortalTypes
