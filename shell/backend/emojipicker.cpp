#include "filesaver.h"
#include "emojipicker.h"
#include "emojiwindows.h"
#include "quicktyping.h"
#include "shelf_tokens.h"

#include <KSystemClipboard>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QRawFont>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QWindow>

#include <atomic>
#include <chrono>

#include <fontconfig/fontconfig.h>

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

namespace {
constexpr int kColumns = int(t::emoji_columns);
constexpr int kRecent = int(t::emoji_columns * t::emoji_recentRows);

QString settingsFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/emoji.conf"_s; }

// The emoji on the clipboard for a paste. Clipboard histories leave it out (the hint password managers use), and it knows
// when somebody has read it and that it is gone (`there`), both from KSystemClipboard's thread.
class PastedText : public QMimeData
{
public:
    PastedText(const QString &text, std::shared_ptr<std::atomic_bool> there, std::function<void()> read)
        : m_text(text.toUtf8()), m_there(std::move(there)), m_read(std::move(read)) { *m_there = true; }
    ~PastedText() override { *m_there = false; }
    QStringList formats() const override { return {u"text/plain;charset=utf-8"_s, u"text/plain"_s, u"UTF8_STRING"_s, u"x-kde-passwordManagerHint"_s}; }
    bool hasFormat(const QString &f) const override { return formats().contains(f); }

protected:
    QVariant retrieveData(const QString &f, QMetaType) const override
    {
        if (f == u"x-kde-passwordManagerHint")
            return QByteArray("secret");
        if (!formats().contains(f))
            return {};
        m_read();
        return m_text;
    }

private:
    QByteArray m_text;
    std::shared_ptr<std::atomic_bool> m_there;
    std::function<void()> m_read;
};

// Everything that is on the clipboard. Of a picture only one form: apps offer it in a dozen, made on demand.
std::unique_ptr<QMimeData> copyOf(const QMimeData *from)
{
    auto out = std::make_unique<QMimeData>();
    if (!from)
        return out;
    const QStringList formats = from->formats();
    QString picture = formats.contains(u"image/png"_s) ? u"image/png"_s : QString();
    for (const QString &f : formats) {
        if (f.startsWith(u"image/") && f != picture) {
            if (!picture.isEmpty())
                continue;
            picture = f;
        }
        if (f == u"application/x-qt-image")
            continue;
        if (const QByteArray d = from->data(f); !d.isEmpty())
            out->setData(f, d);
    }
    return out;
}

// how each of them pastes (keyd/apps.conf names the same ones)
QString pasteChord(const QString &app)
{
    if (app == u"org.shelf.terminal")
        return u"meta+v"_s;
    static const QStringList terminals{u"konsole"_s, u"org.kde.konsole"_s, u"kitty"_s, u"alacritty"_s, u"foot"_s, u"footclient"_s,
                                       u"org.wezfurlong.wezterm"_s, u"com.mitchellh.ghostty"_s, u"xterm"_s};
    return terminals.contains(app, Qt::CaseInsensitive) ? u"ctrl+shift+v"_s : u"ctrl+v"_s;
}
}

// ---------------------------------------------------------------- rows
QVariant EmojiRows::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size())
        return {};
    const Row &r = m_rows.at(i.row());
    if (role == TitleRole)
        return r.title;
    if (role == FirstRole)
        return r.first;
    if (role != CellsRole)
        return {};
    QVariantList out;
    for (int n = 0; n < r.count; ++n)
        out << m_cell(r.first + n);
    return out;
}

void EmojiRows::set(const QList<Row> &rows, std::function<QVariantMap(int)> cell)
{
    beginResetModel();
    m_rows = rows;
    m_cell = std::move(cell);
    endResetModel();
}

int EmojiRows::rowOf(int cell) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (cell >= m_rows.at(i).first && cell < m_rows.at(i).first + m_rows.at(i).count)
            return i;
    return -1;
}

int EmojiRows::step(int cell, int dx, int dy) const
{
    if (!count())
        return 0;
    if (dx)
        return std::clamp(cell + dx, 0, count() - 1);
    int row = rowOf(cell);
    if (row < 0)
        return 0;
    const int column = cell - m_rows.at(row).first;
    do
        row += dy;
    while (row >= 0 && row < m_rows.size() && !m_rows.at(row).count);   // titles
    if (row < 0 || row >= m_rows.size())
        return cell;
    return m_rows.at(row).first + std::min(column, m_rows.at(row).count - 1);
}

// ---------------------------------------------------------------- what is shown
EmojiPicker::EmojiPicker(QObject *parent) : QObject(parent)
{
    QDBusConnection::sessionBus().registerObject(u"/Emoji"_s, this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
    m_noAnswer.setSingleShot(true);
    m_noAnswer.setInterval(int(t::emoji_answerMs));
    connect(&m_noAnswer, &QTimer::timeout, this, [this] { m_id = 0; paste(m_text); });   // an app from before it could answer
    m_active.setInterval(20);
    connect(&m_active, &QTimer::timeout, this, &EmojiPicker::typeWhenActive);
    m_restore.setSingleShot(true);
    connect(&m_restore, &QTimer::timeout, this, &EmojiPicker::restore);
}

QString EmojiPicker::emojiFont()
{
    static const QString family = [] {
        QString out = u"Noto Color Emoji"_s;
        FcPattern *p = FcNameParse(reinterpret_cast<const FcChar8 *>("emoji"));
        FcConfigSubstitute(nullptr, p, FcMatchPattern);
        FcDefaultSubstitute(p);
        FcResult r;
        FcChar8 *name = nullptr;
        if (FcPattern *m = FcFontMatch(nullptr, p, &r)) {
            if (FcPatternGetString(m, FC_FAMILY, 0, &name) == FcResultMatch)
                out = QString::fromUtf8(reinterpret_cast<const char *>(name));
            FcPatternDestroy(m);
        }
        FcPatternDestroy(p);
        return out;
    }();
    return family;
}

void EmojiPicker::prepare()
{
    if (!m_store.isEmpty())
        return;
    const QString file = m_file.isEmpty() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/emoji/emoji.tsv"_s) : m_file;
    // an older font shows boxes for the newest ones
    static const double newest = [&file] {
        double v = 0;
        const QRawFont font = QRawFont::fromFont(QFont(emojiFont()));
        for (const auto &[version, c] : EmojiStore::probes(file))
            if (font.isValid() && font.supportsCharacter(c))
                v = version;
        return v;
    }();
    if (!m_store.load(file, newest))
        qWarning("Emoji & Symbols: no data (shelf/emoji/emoji.tsv)");
    const QSettings s(settingsFile(), QSettings::IniFormat);
    m_recent = s.value(u"Emoji/recent"_s).toStringList();
    for (const QString &tone : s.value(u"Emoji/tones"_s).toStringList())
        if (const int i = m_store.find(tone); i >= 0)
            m_tones.insert(m_store.entries().at(i).text, tone);
}

QVariantMap EmojiPicker::cell(int i) const
{
    if (i < 0 || i >= m_cells.size())
        return {};
    const auto &[entry, own] = m_cells.at(i);
    const EmojiStore::Entry &e = m_store.entries().at(entry);
    return {{u"text"_s, own.isEmpty() ? m_tones.value(e.text, e.text) : own}, {u"name"_s, e.name}, {u"base"_s, e.text}, {u"plain"_s, e.plain}, {u"tones"_s, e.tones}};
}

void EmojiPicker::rebuild()
{
    static const QStringList symbols{u"face.smiling"_s, u"pawprint"_s, u"fork.knife"_s, u"soccerball"_s, u"car"_s, u"lightbulb"_s, u"heart"_s, u"flag"_s, u"command"_s};
    m_cells.clear();
    m_categories.clear();
    QList<EmojiRows::Row> rows;
    const auto add = [&](const QString &title, const QList<QPair<int, QString>> &cells) {
        if (!title.isEmpty())
            rows.append({title, int(m_cells.size()), 0});
        for (qsizetype i = 0; i < cells.size(); i += kColumns)
            rows.append({{}, int(m_cells.size() + i), int(std::min<qsizetype>(kColumns, cells.size() - i))});
        m_cells += cells;
    };
    if (const QString q = m_query.trimmed(); !q.isEmpty()) {
        QList<QPair<int, QString>> found;
        for (const int i : m_store.search(q))
            found.append({i, QString()});
        add({}, found);
    } else {
        QList<QPair<int, QString>> recent;
        for (const QString &r : std::as_const(m_recent))
            if (const int i = m_store.find(r); i >= 0)
                recent.append({i, r});
        if (!recent.isEmpty()) {
            m_categories << QVariantMap{{u"title"_s, tr("Frequently Used")}, {u"symbol"_s, u"clock"_s}, {u"row"_s, 0}};
            add(tr("Frequently Used"), recent);
        }
        int n = 0;
        for (const EmojiStore::Section &s : m_store.sections()) {
            if (n < symbols.size())   // the last one stands for all the characters
                m_categories << QVariantMap{{u"title"_s, n == symbols.size() - 1 ? tr("Characters") : s.title}, {u"symbol"_s, symbols.at(n)}, {u"row"_s, int(rows.size())}};
            ++n;
            QList<QPair<int, QString>> all;
            for (int i = 0; i < s.count; ++i)
                all.append({s.first + i, QString()});
            add(s.title, all);
        }
    }
    m_rows.set(rows, [this](int i) { return cell(i); });
    m_current = 0;
    Q_EMIT currentChanged();
}

void EmojiPicker::setQuery(const QString &q)
{
    if (q == m_query)
        return;
    m_query = q;
    rebuild();
    Q_EMIT queryChanged();
}

void EmojiPicker::setCurrent(int i)
{
    i = std::clamp(i, 0, std::max(0, m_rows.count() - 1));
    if (i == m_current)
        return;
    m_current = i;
    Q_EMIT currentChanged();
}

// ---------------------------------------------------------------- opening
void EmojiPicker::Show()   // from a menu: the app gets the keyboard back first
{
    if (m_open)
        return;
    EmojiWindows::refocus();
    QTimer::singleShot(int(t::menuKeys_delayMs), this, [this] { if (!m_open) ask(); });
}

void EmojiPicker::toggle()
{
    if (m_open)
        close();
    else
        ask();
}

void EmojiPicker::ask()
{
    if (m_asking)
        return;
    m_anchor = {};
    m_screen.clear();
    m_hint.clear();
    m_window.clear();
    m_app.clear();
    m_pid = 0;
    m_field = ShelfKit::textField();
    if (m_field) {
        m_kind = ShelfKit::isSecretField(m_field) ? Secret : Own;
        if (const QWindow *w = QGuiApplication::focusWindow(); w && w->screen()) {   // the shell's surfaces with fields cover their screen
            m_screen = w->screen()->name();
            m_anchor = ShelfKit::caretInWindow(m_field);
        }
        present();
        return;
    }
    const QVariantMap front = EmojiWindows::front();
    m_window = front.value(u"uuid"_s).toString();
    m_app = front.value(u"appId"_s).toString();
    m_pid = front.value(u"pid"_s).toUInt();
    m_kind = m_window.isEmpty() ? Nobody : m_app.startsWith(u"org.shelf.") && m_app != u"org.shelf.terminal" && m_pid ? ShelfApp : Other;
    // KWin knows where the text cursor is, and whether what is typed there is hidden (kwin/effects/glass/textfield.h)
    m_asking = true;
    const auto m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfTextField"_s, u"org.shelf.TextField"_s, u"Focused"_s);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, int(t::emoji_answerMs)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_asking = false;
        const QDBusPendingReply<QVariantMap> r = *w;
        const QVariantMap v = r.isError() ? QVariantMap() : r.value();
        const auto rect = [&](const QString &k) {
            const QList<double> n = qdbus_cast<QList<double>>(v.value(k));
            return n.size() == 4 ? QRectF(n[0], n[1], n[2], n[3]) : QRectF();
        };
        QRectF at = m_kind == Nobody ? QRectF() : rect(u"caret"_s);
        if (at.isNull())
            at = rect(u"pointer"_s);
        if (v.value(u"secret"_s).toBool() && m_kind != Nobody)
            m_kind = Secret;
        if (const QScreen *s = at.isNull() ? nullptr : QGuiApplication::screenAt(at.center().toPoint())) {
            m_screen = s->name();
            m_anchor = at.translated(-s->geometry().topLeft());
        }
        present();
    });
}

void EmojiPicker::present()
{
    if (m_kind == Secret)
        m_hint = tr("This is a password field. What you choose is copied.");
    else if (m_kind == Nobody)
        m_hint = tr("No text to insert into. What you choose is copied.");
    prepare();
    m_query.clear();
    rebuild();
    Q_EMIT queryChanged();
    m_open = true;
    Q_EMIT openChanged();
}

void EmojiPicker::close()
{
    if (!m_open)
        return;
    m_open = false;
    Q_EMIT openChanged();
    if (m_kind != Own)
        EmojiWindows::refocus();
}

void EmojiPicker::closed()
{
    if (m_open)
        return;
    m_cells.clear();
    m_rows.set({}, {});
    m_store = {};
    m_tones.clear();
}

// ---------------------------------------------------------------- inserting
void EmojiPicker::pick(int i, const QString &tone)
{
    if (!m_open || i < 0 || i >= m_cells.size())
        return;
    const QString text = remember(i, tone);
    close();
    insert(text);
}

QString EmojiPicker::remember(int i, const QString &tone)
{
    const QVariantMap c = cell(i);
    const QString base = c.value(u"base"_s).toString(), text = tone.isEmpty() ? c.value(u"text"_s).toString() : tone;
    if (!tone.isEmpty())
        tone == base ? (void)m_tones.remove(base) : (void)m_tones.insert(base, tone);
    m_recent.removeAll(text);
    m_recent.prepend(text);
    while (m_recent.size() > kRecent)
        m_recent.removeLast();
    FileSaver::run([recent = m_recent, tones = QStringList(m_tones.cbegin(), m_tones.cend())] {
        QSettings s(settingsFile(), QSettings::IniFormat);
        s.setValue(u"Emoji/recent"_s, recent);
        s.setValue(u"Emoji/tones"_s, tones);
    });
    return text;
}

void EmojiPicker::insert(const QString &text)
{
    m_text = text;
    switch (m_kind) {
    case Own:
        if (ShelfKit::insertText(m_field, text) != ShelfKit::TextInserted)
            copy(text, tr("The text field is gone."));
        break;
    case ShelfApp:
        m_id = std::max(1u, m_id + 1);
        m_noAnswer.start();
        Q_EMIT Insert(m_pid, m_id, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(), text);
        break;
    case Other: paste(text); break;
    case Secret: copy(text, tr("Nothing is inserted into a password field.")); break;
    case Nobody: copy(text, tr("There was no text to insert it into.")); break;
    }
}

void EmojiPicker::Inserted(uint id, int result)
{
    if (!m_noAnswer.isActive() || id != m_id)
        return;
    m_noAnswer.stop();
    if (result == ShelfKit::TextSecret)
        copy(m_text, tr("Nothing is inserted into a password field."));
    else if (result != ShelfKit::TextInserted)
        copy(m_text, tr("There was no text to insert it into."));
}

// Like Edit > Paste of the menu bar: the keys go to the window that has the keyboard, so it has to be the one from before
void EmojiPicker::paste(const QString &text)
{
    auto *clip = KSystemClipboard::instance();
    m_restore.stop();
    if (!m_before)   // two in a row: what was there before the first
        m_before = copyOf(clip->mimeData(QClipboard::Clipboard));
    m_tries = 0;
    // mimeData() above keeps KSystemClipboard locked until the event loop has run
    QTimer::singleShot(1, this, [this, text] {
        m_there = std::make_shared<std::atomic_bool>();
        KSystemClipboard::instance()->setMimeData(new PastedText(text, m_there, [me = QPointer(this)] {
            // read by the app after the keys: soon it can go. A look at it before that doesn't count.
            QMetaObject::invokeMethod(me.data(), [me] { if (me->m_restore.isActive()) me->m_restore.start(int(t::emoji_restoreMs)); }, Qt::QueuedConnection);
        }), QClipboard::Clipboard);
        m_active.start();
    });
}

void EmojiPicker::typeWhenActive()
{
    const bool active = EmojiWindows::isActive(m_window);
    if (!active && ++m_tries < int(t::emoji_activeMs) / m_active.interval())
        return;
    m_active.stop();
    if (!active) {   // it was closed, or something else came forward
        m_before.reset();
        copy(m_text, tr("The window it was meant for isn\u2019t in front any more."));
        return;
    }
    Q_EMIT keysWanted(pasteChord(m_app));
    m_restore.start(int(t::emoji_unreadMs));   // nobody read it: a window without a text field
}

void EmojiPicker::restore()
{
    m_active.stop();
    if (!m_before)
        return;
    auto *clip = KSystemClipboard::instance();
    if (m_there && *m_there) {   // else something was copied meanwhile
        if (m_before->formats().isEmpty())
            clip->clear(QClipboard::Clipboard);
        else
            clip->setMimeData(m_before.release(), QClipboard::Clipboard);
    }
    m_before.reset();
}

void EmojiPicker::copy(const QString &text, const QString &why)
{
    auto *m = new QMimeData;
    m->setText(text);
    KSystemClipboard::instance()->setMimeData(m, QClipboard::Clipboard);
    say(tr("%1 was copied. %2 Press \u2318V to paste it.").arg(text, why));
}

void EmojiPicker::say(const QString &text)
{
    auto m = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s, u"org.freedesktop.Notifications"_s, u"Notify"_s);
    m << tr("Emoji & Symbols") << 0u << u"org.shelf.settings"_s << tr("Emoji & Symbols") << text << QStringList()
      << QVariantMap{{u"transient"_s, true}, {u"suppress-sound"_s, true}} << -1;
    QDBusConnection::sessionBus().asyncCall(m);
}
