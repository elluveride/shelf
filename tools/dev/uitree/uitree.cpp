// Test-only Qt plugin (never packaged): lists what can be clicked in any Qt Quick app, so a script can click every control
// with the real pointer and see what it did. Loaded with QT_QPA_GENERIC_PLUGINS=uitree; answers on the session bus as
// org.shelf.UiTree.<binary>, /UiTree: Shortcuts() -> JSON of every action and shortcut with its keys; Dump() -> JSON of the windows, their controls and texts; Reveal(id) scrolls to a control;
// Fonts() -> JSON of the font families on screen;
// TextTrouble() -> JSON of texts that are cut off without an ellipsis or lie over each other, in widgets too.
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QDBusConnection>
#include <QFileInfo>
#include <QGenericPlugin>
#include <QGuiApplication>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QShortcut>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

using namespace Qt::StringLiterals;

class UiTree : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.UiTree")
public:
    using QObject::QObject;

public Q_SLOTS:
    Q_SCRIPTABLE QString Dump()
    {
        m_items.clear();
        QJsonArray wins;
        const auto all = QGuiApplication::topLevelWindows();
        for (QWindow *w : all) {
            auto *q = qobject_cast<QQuickWindow *>(w);
            if (!q || !q->isVisible())
                continue;
            QJsonArray controls;
            QStringList texts;
            walk(q->contentItem(), q, controls, texts);
            wins.append(QJsonObject{{u"title"_s, q->title()}, {u"x"_s, q->x()}, {u"y"_s, q->y()}, {u"width"_s, q->width()}, {u"height"_s, q->height()},
                                    {u"active"_s, q->isActive()}, {u"controls"_s, controls}, {u"texts"_s, QJsonArray::fromStringList(texts)}});
        }
        return QString::fromUtf8(QJsonDocument(wins).toJson(QJsonDocument::Compact));
    }
    // Scrolls every view around the control until its middle is inside; false if it is gone.
    Q_SCRIPTABLE bool Reveal(int id)
    {
        QQuickItem *it = m_items.value(id);
        if (!it)
            return false;
        for (QQuickItem *p = it->parentItem(); p; p = p->parentItem()) {
            if (!p->inherits("QQuickFlickable"))
                continue;
            const QPointF at = it->mapToItem(p, QPointF(it->width() / 2, it->height() / 2));
            // clear of the toolbar and search band that lie over the top of the list
            for (const auto &[axis, pos, size, total] : {std::tuple{"contentY", at.y(), p->height(), p->property("contentHeight").toDouble()},
                                                         std::tuple{"contentX", at.x(), p->width(), p->property("contentWidth").toDouble()}}) {
                if (total <= size + 1 || (pos > size * 0.25 && pos < size * 0.85))
                    continue;
                const double low = axis == QLatin1StringView("contentY") ? p->property("originY").toDouble() - p->property("topMargin").toDouble() : 0;
                p->setProperty(axis, std::clamp(p->property(axis).toDouble() + pos - size / 2, low, std::max(low, total - size + p->property("bottomMargin").toDouble())));
            }
            QMetaObject::invokeMethod(p, "returnToBounds");
        }
        return true;
    }

    // What a reader would trip over: [{window, kind: "cut" | "overlap", text, other}]. Cut = letters lost at the side of the window, of a
    // clipping parent or of the field's own box; a view that scrolls sideways is no excuse. An ellipsis is fine.
    Q_SCRIPTABLE QString TextTrouble()
    {
        QJsonArray out;
        for (QWindow *w : QGuiApplication::topLevelWindows()) {
            auto *q = qobject_cast<QQuickWindow *>(w);
            if (!q || !q->isVisible())
                continue;
            QList<Seen> all;
            collect(q->contentItem(), QRectF(0, 0, q->width(), q->height()), all);
            for (const Seen &t : std::as_const(all)) {
                const QRectF in = t.ink & t.room;
                if (in.height() < t.ink.height() / 2 || in.width() <= 0)
                    continue;   // scrolled out of sight
                if (t.lost)
                    out.append(QJsonObject{{u"window"_s, q->title()}, {u"kind"_s, u"cut"_s}, {u"text"_s, t.text}, {u"by"_s, u"lines"_s}});
                else if (t.room.left() - t.ink.left() > 1.5 || t.ink.right() - t.room.right() > 1.5)
                    out.append(QJsonObject{{u"window"_s, q->title()}, {u"kind"_s, u"cut"_s}, {u"text"_s, t.text}, {u"by"_s, std::max(t.room.left() - t.ink.left(), t.ink.right() - t.room.right())}});
            }
            for (int i = 0; i < all.size(); ++i)
                for (int k = i + 1; k < all.size(); ++k) {
                    const QRectF both = all[i].ink & all[i].room & all[k].ink & all[k].room;
                    if (both.width() > 2 && both.height() > 4 && all[i].text != all[k].text && near(all[i].item, all[k].item))   // the lock screen's clock is one text in layers
                        out.append(QJsonObject{{u"window"_s, q->title()}, {u"kind"_s, u"overlap"_s}, {u"text"_s, all[i].text}, {u"other"_s, all[k].text}, {u"by"_s, both.width()}});
                }
        }
        if (qobject_cast<QApplication *>(qApp))
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->isVisible())
                    widgetTrouble(w, out);
        return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
    }

    // {family: how many texts on screen ask for it} and "app": the program's own font, for a change of Settings > Appearance > Font
    Q_SCRIPTABLE QString Fonts()
    {
        QMap<QString, int> n;
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *q = qobject_cast<QQuickWindow *>(w); q && q->isVisible())
                countFonts(q->contentItem(), n);
        if (qobject_cast<QApplication *>(qApp))
            for (QWidget *w : QApplication::allWidgets())
                if (w->isVisible() && w->testAttribute(Qt::WA_SetFont))
                    ++n[w->font().families().value(0)];
        QJsonObject out{{u"app"_s, QGuiApplication::font().families().value(0)}};
        QJsonObject texts;
        for (auto it = n.cbegin(); it != n.cend(); ++it)
            texts.insert(it.key(), *it);
        out.insert(u"texts"_s, texts);
        return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
    }

    // [{name, keys: ["Meta+C", ...], enabled}] of the active window (Quick's Shortcut has no name: its place in the file is unknown)
    Q_SCRIPTABLE QString Shortcuts()
    {
        QJsonArray out;
        const auto add = [&out](const QString &name, const QStringList &keys, bool on, const QString &window) {
            if (!keys.isEmpty())
                out.append(QJsonObject{{u"name"_s, name}, {u"keys"_s, QJsonArray::fromStringList(keys)}, {u"enabled"_s, on}, {u"window"_s, window}});
        };
        const auto portable = [](const QList<QKeySequence> &l) {
            QStringList k;
            for (const QKeySequence &s : l) k << s.toString(QKeySequence::PortableText);
            k.removeAll(QString());
            return k;
        };
        if (qobject_cast<QApplication *>(qApp)) {
            QSet<QAction *> seen;
            for (QWidget *w : QApplication::allWidgets()) {
                if (!w->window()->isVisible())
                    continue;
                for (QAction *a : w->actions())
                    if (!seen.contains(a)) {
                        seen.insert(a);
                        add(a->text(), portable(a->shortcuts()), a->isEnabled(), w->window()->windowTitle());
                    }
                for (QShortcut *s : w->findChildren<QShortcut *>(Qt::FindDirectChildrenOnly))
                    add(u"QShortcut"_s, portable(s->keys()), s->isEnabled(), w->window()->windowTitle());
            }
        }
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (w->isVisible())
                for (QObject *o : w->findChildren<QObject *>())
                    if (o->inherits("QQuickShortcut")) {
                        QStringList keys;
                        for (const QVariant &v : o->property("sequences").toList() + QVariantList{o->property("sequence")}) {
                            const QList<QKeySequence> l = v.typeId() == QMetaType::Int ? QKeySequence::keyBindings(QKeySequence::StandardKey(v.toInt()))
                                                                                       : QList<QKeySequence>{QKeySequence::fromString(v.toString())};
                            keys << portable(l);
                        }
                        add(u"Shortcut"_s, keys, o->property("enabled").toBool(), w->title());
                    }
        return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
    }

private:
    static void countFonts(QQuickItem *it, QMap<QString, int> &n)
    {
        if (!it->isVisible() || it->opacity() < 0.02)
            return;
        if (it->inherits("QQuickText") && !it->property("text").toString().isEmpty())
            ++n[it->property("font").value<QFont>().family()];
        for (QQuickItem *c : it->childItems())
            countFonts(c, n);
    }

    // Labels, buttons, tabs, table headers. What a widget paints itself (a document's title, tiles) is for the eye
    static void widgetTrouble(QWidget *top, QJsonArray &out)
    {
        const auto cut = [&](const QString &text, double by) { out.append(QJsonObject{{u"window"_s, top->windowTitle()}, {u"kind"_s, u"cut"_s}, {u"text"_s, text.left(80)}, {u"by"_s, by}}); };
        struct Ink { const QWidget *w; QString text; QRect at; };
        QList<Ink> all;
        for (QWidget *w : top->findChildren<QWidget *>()) {
            if (!w->isVisible() || w->window() != top || w->visibleRegion().isEmpty())
                continue;
            const QFontMetrics m = w->fontMetrics();
            QString text;
            QRect in;
            if (auto *l = qobject_cast<QLabel *>(w); l && !l->text().trimmed().isEmpty() && l->pixmap().isNull()) {
                QTextDocument plain;
                plain.setHtml(l->text());
                text = Qt::mightBeRichText(l->text()) ? plain.toPlainText() : l->text();
                const QRect box = l->contentsRect();
                const QRect needs = m.boundingRect(box, int(l->alignment()) | (l->wordWrap() ? int(Qt::TextWordWrap) : 0), text);
                if (needs.width() - box.width() > 1 || needs.height() - box.height() > m.descent() + 1)
                    cut(text, std::max(needs.width() - box.width(), needs.height() - box.height()));
                in = needs & box;
            } else if (auto *b = qobject_cast<QAbstractButton *>(w); b && !b->text().isEmpty()) {
                const auto *tool = qobject_cast<QToolButton *>(b);
                if (tool && tool->toolButtonStyle() == Qt::ToolButtonIconOnly && !tool->icon().isNull())
                    continue;
                text = b->text().remove(u'&');
                const int needs = m.horizontalAdvance(text);
                if (b->sizeHint().width() < needs)
                    continue;   // it paints a symbol; the text is its name
                if (needs > b->width())
                    cut(text, needs - b->width());
                in = QRect(0, 0, std::min(needs, b->width()), m.height());
                in.moveCenter(b->rect().center());
            } else if (auto *h = qobject_cast<QHeaderView *>(w); h && h->model() && h->orientation() == Qt::Horizontal) {
                for (int i = 0; i < h->count(); ++i)
                    if (const QString t = h->model()->headerData(i, Qt::Horizontal).toString(); !h->isSectionHidden(i) && m.horizontalAdvance(t) > h->sectionSize(i))
                        cut(t, m.horizontalAdvance(t) - h->sectionSize(i));
            }
            if (!in.isEmpty())
                all.append({w, text, QRect(w->mapTo(top, in.topLeft()), in.size()) & QRect(w->visibleRegion().boundingRect().translated(w->mapTo(top, QPoint(0, 0))))});
        }
        for (int i = 0; i < all.size(); ++i)
            for (int k = i + 1; k < all.size(); ++k)
                if (const QRect both = all[i].at & all[k].at; both.width() > 2 && both.height() > 5 && !all[i].w->isAncestorOf(all[k].w) && !all[k].w->isAncestorOf(all[i].w))
                    out.append(QJsonObject{{u"window"_s, top->windowTitle()}, {u"kind"_s, u"overlap"_s}, {u"text"_s, all[i].text.left(80)}, {u"other"_s, all[k].text.left(80)}, {u"by"_s, both.width()}});
    }

    struct Seen { QQuickItem *item; QString text; QRectF ink, room; bool lost; };
    static void collect(QQuickItem *it, QRectF room, QList<Seen> &out)
    {
        if (!it->isVisible() || it->opacity() < 0.1)
            return;
        if (it->clip() || it->inherits("QQuickFlickable"))
            room &= it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
        if (it->inherits("QQuickText") && !it->property("text").toString().trimmed().isEmpty() && it->property("color").value<QColor>().alphaF() > 0.05f) {
            const double w = it->property("contentWidth").toDouble(), h = it->property("contentHeight").toDouble();
            const int across = it->property("effectiveHorizontalAlignment").toInt(), down = it->property("verticalAlignment").toInt();
            const double x = across & Qt::AlignRight ? it->width() - w : across & Qt::AlignHCenter ? (it->width() - w) / 2 : 0;
            const double y = down & Qt::AlignBottom ? it->height() - h : down & Qt::AlignVCenter ? (it->height() - h) / 2 : 0;
            // the letters stand in the middle of their line; Qt draws an ellipsis on several lines only for ElideRight
            const int elide = it->property("elide").toInt();
            const bool lost = it->property("truncated").toBool() && (elide == Qt::ElideNone || elide == 3 || (it->property("lineCount").toInt() > 1 && elide != Qt::ElideRight));
            out.append({it, it->property("text").toString().left(80), it->mapRectToScene(QRectF(x, y + h * 0.2, w, h * 0.6)), room, lost});
        }
        for (QQuickItem *c : it->childItems())
            collect(c, room, out);
    }
    // of one row or card: a sheet or a menu lies over other texts on purpose
    static bool near(QQuickItem *a, QQuickItem *b)
    {
        QList<QQuickItem *> up;
        for (QQuickItem *p = a->parentItem(); p && up.size() < 5; p = p->parentItem())
            up << p;
        int n = 0;
        for (QQuickItem *p = b->parentItem(); p && n < 5; p = p->parentItem(), ++n)
            if (up.contains(p))
                return true;
        return false;
    }

    static QString firstText(QQuickItem *it, int depth = 0)
    {
        if (!it || !it->isVisible() || depth > 5)
            return {};
        for (const char *k : {"text", "label", "caption", "title", "name"})
            if (const QVariant v = it->property(k); v.typeId() == QMetaType::QString && !v.toString().isEmpty() && !it->inherits("QQuickTextInput"))
                return v.toString();
        for (QQuickItem *c : it->childItems())
            if (const QString t = firstText(c, depth + 1); !t.isEmpty())
                return t;
        return {};
    }
    // "Row label > own text"
    static QString nameOf(QQuickItem *it)
    {
        QStringList parts{firstText(it)};
        for (QQuickItem *p = it->parentItem(); p && parts.size() < 3; p = p->parentItem())
            for (const char *k : {"label", "title"})
                if (const QString t = p->property(k).toString(); !t.isEmpty() && t != parts.first()) {
                    parts.prepend(t);
                    break;
                }
        parts.removeAll(QString());
        return parts.join(u" > "_s).left(140);
    }
    static QString typeOf(const QObject *o)
    {
        QString n = QString::fromLatin1(o->metaObject()->className());
        n.truncate(n.indexOf(u"_QML"_s) < 0 ? n.size() : n.indexOf(u"_QML"_s));
        return n.startsWith(u"QQuick"_s) ? n.mid(6) : n;
    }
    static QString shownState(QQuickItem *it)
    {
        QStringList out;
        for (const char *k : {"checked", "selected", "chosen", "primary", "value", "currentIndex", "on", "open", "active", "text"})
            if (it->metaObject()->indexOfProperty(k) >= 0) {
                const QVariant v = it->property(k);
                if (v.canConvert<QString>())
                    out << QLatin1StringView(k) + u"="_s + v.toString().left(60);
            }
        if (it->inherits("QQuickTextInput") || it->inherits("QQuickTextEdit"))
            out << (it->hasActiveFocus() ? u"has the cursor"_s : u"no cursor"_s);
        return out.join(u' ');
    }

    void walk(QQuickItem *it, QQuickWindow *win, QJsonArray &controls, QStringList &texts)
    {
        if (!it->isVisible() || it->opacity() < 0.02)
            return;
        QStringList kinds;
        bool on = it->isEnabled(), any = false;
        const auto look = [&](QObject *h) {
            const bool tap = h->inherits("QQuickTapHandler"), drag = h->inherits("QQuickDragHandler");
            if (!tap && !drag)
                return;
            any = true;
            if (h->property("enabled").toBool())
                kinds << (tap ? u"tap"_s : u"drag"_s);
        };
        for (QObject *c : it->children())
            look(c);
        if (it->inherits("QQuickMouseArea")) {
            any = true;
            if (it->property("enabled").toBool() && it->property("acceptedButtons").toInt() != 0)
                kinds << u"mouse"_s;
        }
        const bool field = it->inherits("QQuickTextInput") || it->inherits("QQuickTextEdit");
        if (field && !it->property("readOnly").toBool()) {
            any = true;
            kinds << u"field"_s;
        }
        if (typeOf(it).startsWith(u"WindowDragArea"_s))
            any = false;   // the empty title bar
        if (any && it->width() > 1 && it->height() > 1) {
            QQuickItem *named = it->inherits("QQuickMouseArea") && it->parentItem() ? it->parentItem() : it;
            const QRectF r = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
            const int id = int(m_items.size());
            m_items.append(it);
            QStringList chain;
            for (QQuickItem *p = named; p && chain.size() < 4; p = p->parentItem())
                if (const QString t = typeOf(p); !t.startsWith(u"Item"_s) && !t.startsWith(u"Rectangle"_s) && !t.startsWith(u"Row"_s) && !t.startsWith(u"Column"_s) && !t.startsWith(u"Loader"_s))
                    chain << t;
            QRectF seen = r;
            for (QQuickItem *p = it->parentItem(); p; p = p->parentItem())
                if (p->clip() || p->inherits("QQuickFlickable"))
                    seen &= p->mapRectToScene(QRectF(0, 0, p->width(), p->height()));
            controls.append(QJsonObject{{u"id"_s, id}, {u"name"_s, nameOf(named)}, {u"object"_s, named->objectName()}, {u"type"_s, chain.join(u'<')},
                                        {u"kinds"_s, kinds.join(u'+')}, {u"enabled"_s, on && !kinds.isEmpty()}, {u"state"_s, shownState(named)},
                                        {u"x"_s, r.x()}, {u"y"_s, r.y()}, {u"width"_s, r.width()}, {u"height"_s, r.height()},
                                        {u"visible"_s, seen.width() > 1 && seen.height() > 1 && QRectF(0, 0, win->width(), win->height()).intersects(seen)}});
        }
        if (it->inherits("QQuickText") && !it->property("text").toString().isEmpty())
            texts << it->property("text").toString();
        else if (field)
            texts << u"["_s + (it->property("echoMode").toInt() ? u"secret"_s : it->property("text").toString()) + u"]"_s;
        for (QQuickItem *c : it->childItems())
            walk(c, win, controls, texts);
    }
    QList<QPointer<QQuickItem>> m_items;
};

class UiTreePlugin : public QGenericPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "uitree.json")
public:
    QObject *create(const QString &, const QString &) override
    {
        auto *tree = new UiTree;   // no parent: Qt deletes a generic plugin's object itself, a second time crashed every app on its way out
        QTimer::singleShot(0, tree, [tree] {
            auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"uitree"_s);
            QString n = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
            bus.registerObject(u"/UiTree"_s, tree, QDBusConnection::ExportScriptableSlots);
            bus.registerService(u"org.shelf.UiTree."_s + n.replace(u'-', u'_'));
        });
        return tree;
    }
};

#include "uitree.moc"
