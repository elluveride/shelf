#include "speller.h"

#include <hunspell/hunspell.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QLockFile>
#include <QPointer>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBoundaryFinder>

#include <memory>

using namespace Qt::StringLiterals;

static QSet<QString> readWords()
{
    QFile f(Speller::wordsFile());
    QSet<QString> out;
    if (f.size() < (4 << 20) && f.open(QIODevice::ReadOnly))
        for (const QString &w : QString::fromUtf8(f.readAll()).split(u'\n'))
            if (const QString t = w.trimmed(); !t.isEmpty())
                out.insert(t);
    return out;
}

// what isn't prose: addresses, paths, names of things in code
static bool technical(QStringView chunk)
{
    return chunk.contains(u"://") || chunk.contains(u'@') || chunk.contains(u'_') || chunk.contains(u'\\') || chunk.startsWith(u'/') || chunk.startsWith(u'~')
        || chunk.startsWith(u"www.") || chunk.count(u'/') > 1;
}

class Speller::Worker : public QObject
{
public:
    bool load()
    {
        if (m_tried)
            return m_speller != nullptr;
        m_tried = true;
        const QString aff = Speller::dictionary();
        if (aff.isEmpty())
            return false;
        const QString dic = aff.chopped(3) + u"dic"_s;
        m_speller = std::make_unique<Hunspell>(QFile::encodeName(aff).constData(), QFile::encodeName(dic).constData());
        const std::string &name = m_speller->get_dict_encoding();
        m_encode = QStringEncoder(name.c_str());
        m_decode = QStringDecoder(name.c_str());
        if (!m_encode.isValid() || !m_decode.isValid())
            m_speller.reset();
        m_script = QLocale(QFileInfo(aff).baseName().section(u'-', 0, 0)).script();
        m_words = readWords();
        return m_speller != nullptr;
    }
    void unload()
    {
        m_speller.reset();
        m_tried = false;
    }
    void setWords(const QSet<QString> &w) { m_words = w; }

    bool right(const QString &typed)
    {
        QString word = typed;
        word.replace(u'\u2019', u'\'');
        if (m_words.contains(word) || m_words.contains(word.toLower()))
            return true;
        const QByteArray b = m_encode(word);
        if (m_encode.hasError()) {   // a letter the dictionary doesn't have
            m_encode.resetState();
            return false;
        }
        return m_speller->spell(b.toStdString());
    }

    QList<Misspelling> check(const QString &text)
    {
        QList<Misspelling> out;
        const qsizetype n = text.size();
        for (qsizetype from = 0; from < n;) {
            while (from < n && (text[from].isSpace() || text[from] == QChar::ObjectReplacementCharacter))
                ++from;
            qsizetype to = from;
            while (to < n && !text[to].isSpace() && text[to] != QChar::ObjectReplacementCharacter)
                ++to;
            const QStringView chunk = QStringView(text).sliced(from, to - from);
            if (!chunk.isEmpty() && !technical(chunk))
                words(text, from, to, out);
            from = to;
        }
        return out;
    }

    QStringList suggest(const QString &typed)
    {
        if (!load())
            return {};
        const bool curly = typed.contains(u'\u2019');
        QString word = typed;
        word.replace(u'\u2019', u'\'');
        QStringList out;
        for (const std::string &s : m_speller->suggest(QByteArray(m_encode(word)).toStdString())) {
            QString t = m_decode(QByteArrayView(s.data(), qsizetype(s.size())));
            if (curly)
                t.replace(u'\'', u'\u2019');
            if (!out.contains(t) && out.size() < 6)
                out << t;
        }
        return out;
    }

private:
    void words(const QString &text, qsizetype from, qsizetype to, QList<Misspelling> &out)
    {
        const QString chunk = text.sliced(from, to - from);
        QTextBoundaryFinder f(QTextBoundaryFinder::Word, chunk);
        for (qsizetype at = 0; at >= 0 && at < chunk.size();) {
            const bool word = f.boundaryReasons() & QTextBoundaryFinder::StartOfItem;
            const qsizetype next = f.toNextBoundary();
            if (next < 0)
                break;
            if (word && next - at > 1) {
                const QString w = chunk.sliced(at, next - at);
                if (checked(w) && !right(w))
                    out.append({int(from + at), int(w.size())});
            }
            at = next;
        }
    }

    bool checked(const QString &w) const
    {
        bool lower = false, inner = false;
        for (qsizetype i = 0; i < w.size(); ++i) {
            const QChar c = w[i];
            if (c.isDigit() || c == u'.' || c == u':')
                return false;
            if (c.isSurrogate())
                return false;
            inner = inner || (c.isUpper() && lower);
            lower = lower || c.isLower();
        }
        if (!lower || inner)   // NATO, iPhone
            return false;
        const auto s = w.front().script();
        switch (m_script) {   // Japanese in an English text is no misspelt English
        case QLocale::CyrillicScript: return s == QChar::Script_Cyrillic;
        case QLocale::GreekScript: return s == QChar::Script_Greek;
        case QLocale::HebrewScript: return s == QChar::Script_Hebrew;
        case QLocale::ArabicScript: return s == QChar::Script_Arabic;
        case QLocale::LatinScript: return s == QChar::Script_Latin;
        default: return true;
        }
    }

    std::unique_ptr<Hunspell> m_speller;
    QStringEncoder m_encode;
    QStringDecoder m_decode;
    QSet<QString> m_words;
    QLocale::Script m_script = QLocale::LatinScript;
    bool m_tried = false;
};

QString Speller::dictionary()
{
    QStringList dirs = qEnvironmentVariable("DICPATH").split(u':', Qt::SkipEmptyParts);
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        dirs << d + u"/hunspell"_s << d + u"/myspell/dicts"_s;
    const auto find = [&](const QString &name) -> QString {
        for (const QString &d : std::as_const(dirs))
            if (QFileInfo(d + u'/' + name + u".aff"_s).isFile() && QFileInfo(d + u'/' + name + u".dic"_s).isFile())
                return d + u'/' + name + u".aff"_s;
        return {};
    };
    const QLocale own = QLocale::system();
    if (own.language() != QLocale::C) {
        if (const QString f = find(own.name()); !f.isEmpty())
            return f;
        const QString language = own.name().section(u'_', 0, 0);
        if (const QString f = find(language); !f.isEmpty())
            return f;
        for (const QString &d : std::as_const(dirs))   // de_AT with only de_DE installed
            for (const QString &e : QDir(d).entryList({language + u"_*.aff"_s}, QDir::Files))
                if (const QString f = find(e.chopped(4)); !f.isEmpty())
                    return f;
        // no English lines under every word of another language
        if (own.language() != QLocale::English)
            return {};
    }
    return find(u"en_US"_s);
}

QString Speller::languageName()
{
    const QString f = dictionary();
    if (f.isEmpty())
        return {};
    const QLocale l(QFileInfo(f).baseName().section(u'-', 0, 0));
    return QLocale::languageToString(l.language()) + u" ("_s + QLocale::territoryToString(l.territory()) + u')';
}

QString Speller::wordsFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/spelling/words.txt"_s; }

Speller *Speller::instance()
{
    static QPointer<Speller> one;
    if (!one) {
        one = new Speller;
        one->setParent(qApp);
    }
    return one;
}

Speller::Speller() : m_worker(new Worker)
{
    m_thread.setObjectName(u"spelling"_s);
    m_worker->moveToThread(&m_thread);
    m_thread.start(QThread::LowPriority);
    m_idle.setSingleShot(true);
    m_idle.setInterval(60 * 1000);
    connect(&m_idle, &QTimer::timeout, this, [this] { QMetaObject::invokeMethod(m_worker, [w = m_worker] { w->unload(); }); });
    const auto reread = [this] {
        if (QFileInfo::exists(wordsFile()) && !m_watch.files().contains(wordsFile()))
            m_watch.addPath(wordsFile());
        QMetaObject::invokeMethod(m_worker, [w = m_worker, words = readWords()] { w->setWords(words); });
        Q_EMIT wordsChanged();
    };
    connect(&m_watch, &QFileSystemWatcher::fileChanged, this, reread);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, reread);
    const QString dir = QFileInfo(wordsFile()).absolutePath();
    for (const QString &p : {wordsFile(), dir})
        if (QFileInfo::exists(p))
            m_watch.addPath(p);
}

Speller::~Speller()
{
    m_thread.quit();
    m_thread.wait();
    delete m_worker;
}

void Speller::use()
{
    ++m_users;
    m_idle.stop();
}

void Speller::release()
{
    if (--m_users <= 0)
        m_idle.start();
}

void Speller::check(const Texts &texts, QObject *asker, std::function<void(const Results &)> done)
{
    QMetaObject::invokeMethod(m_worker, [w = m_worker, texts, home = QPointer<Speller>(this), asker = QPointer<QObject>(asker), done = std::move(done)] {
        Results out;
        const bool can = w->load();
        for (const auto &[id, text] : texts)
            out.append({id, can ? w->check(text) : QList<Misspelling>()});
        if (home)   // the thread ends before the Speller does
            QMetaObject::invokeMethod(home.data(), [asker, done, out] { if (asker) done(out); }, Qt::QueuedConnection);
    });
}

QStringList Speller::suggestions(const QString &word)
{
    QStringList out;
    QMetaObject::invokeMethod(m_worker, [this, word] { return m_worker->suggest(word); }, Qt::BlockingQueuedConnection, &out);
    return out;
}

bool Speller::learned(const QString &word) { return readWords().contains(word); }

void Speller::learn(const QString &typed)
{
    QString word = typed.trimmed();
    word.replace(u'\u2019', u'\'');
    if (word.isEmpty() || word.contains(u'\n'))
        return;
    const QString file = wordsFile(), dir = QFileInfo(file).absolutePath();
    QDir().mkpath(dir);
    QLockFile lock(file + u".lock"_s);   // two apps may learn at once
    lock.tryLock(1000);
    QSet<QString> words = readWords();
    words.insert(word);
    QStringList sorted(words.cbegin(), words.cend());
    sorted.sort(Qt::CaseInsensitive);
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(sorted.join(u'\n').toUtf8() + '\n') < 0 || !f.commit())
        qWarning("can't keep the learned word: %s", qPrintable(f.errorString()));
    lock.unlock();
    for (const QString &p : {file, dir})
        if (!m_watch.files().contains(p) && !m_watch.directories().contains(p))
            m_watch.addPath(p);
    QMetaObject::invokeMethod(m_worker, [w = m_worker, words] { w->setWords(words); });
    Q_EMIT wordsChanged();
}
