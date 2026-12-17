#include "portaltypes.h"

#include <QDBusMetaType>
#include <QFile>

QDBusArgument &operator<<(QDBusArgument &arg, const PortalColor &c)
{
    arg.beginStructure();
    arg << c.r << c.g << c.b;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalColor &c)
{
    arg.beginStructure();
    arg >> c.r >> c.g >> c.b;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterRule &r)
{
    arg.beginStructure();
    arg << r.type << r.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterRule &r)
{
    arg.beginStructure();
    arg >> r.type >> r.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &f)
{
    arg.beginStructure();
    arg << f.name << f.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &f)
{
    arg.beginStructure();
    arg >> f.name >> f.rules;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalChoiceOption &o)
{
    arg.beginStructure();
    arg << o.id << o.label;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalChoiceOption &o)
{
    arg.beginStructure();
    arg >> o.id >> o.label;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalChoice &c)
{
    arg.beginStructure();
    arg << c.id << c.label << c.options << c.initial;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalChoice &c)
{
    arg.beginStructure();
    arg >> c.id >> c.label >> c.options >> c.initial;
    arg.endStructure();
    return arg;
}

namespace PortalTypes
{

void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<PortalColor>();
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<QList<PortalFilterRule>>();
    qDBusRegisterMetaType<PortalFilter>();
    qDBusRegisterMetaType<PortalFilterList>();
    qDBusRegisterMetaType<PortalChoiceOption>();
    qDBusRegisterMetaType<PortalChoiceOptionList>();
    qDBusRegisterMetaType<PortalChoice>();
    qDBusRegisterMetaType<PortalChoiceList>();
    qDBusRegisterMetaType<QList<QByteArray>>();
}

QString bytePath(const QVariant &v)
{
    QByteArray b = v.toByteArray();
    while (b.endsWith('\0'))
        b.chop(1);
    return b.isEmpty() ? QString() : QFile::decodeName(b);
}

QByteArray pathBytes(const QString &path)
{
    QByteArray b = QFile::encodeName(path);
    b.append('\0');
    return b;
}

} // namespace PortalTypes
