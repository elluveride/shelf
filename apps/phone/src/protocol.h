#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

// The words of docs/phone.md: frames, what a message may hold (apps/phone/protocol.json), and the arithmetic of pairing.
// Nothing here opens a socket. The same vectors test it, tools/dev/fakephone.py and the Android app (tests/vectors.json).
namespace phone
{

struct Limits {
    int version, port, frameNew, frame, depth, perSecond, burst, acksPerSecond, acksBurst, strangers, seconds, pairSeconds, pairTries;
    int fileChunk, fileWindow, fileOffers, fileAskSeconds, fileKeepSeconds;
    int videoChunk, videoPicture, videoBehind, videoPerSecond;
};
const Limits &limits();

enum FrameKind : quint8 { JsonFrame = 1, VideoFrame = 2, FileFrame = 3 };
QByteArray frame(const QByteArray &payload, quint8 kind = JsonFrame);
struct Taken {
    enum { Nothing, Frame, Broken } what = Nothing;   // Broken: hang up, what follows can't be trusted
    quint8 kind = 0;
    QByteArray payload;
};
Taken takeFrame(QByteArray &buffer, int limit);   // the first whole frame, removed from the buffer

// What stands in front of the data in a frame of a file or a picture
struct FileHead {
    quint32 offer = 0;
    quint16 file = 0;
    quint64 at = 0;
};
struct VideoHead {
    enum Flag : quint8 { Key = 1, Config = 2, Last = 4 };
    quint32 video = 0, picture = 0;
    quint8 flags = 0;
    quint32 ms = 0;
};
std::optional<FileHead> takeFileHead(const QByteArray &payload, QByteArrayView &data);
std::optional<VideoHead> takeVideoHead(const QByteArray &payload, QByteArrayView &data);
QByteArray fileFrame(const FileHead &head, QByteArrayView data);

enum class Side { Phone, Pc };   // who says it
struct Checked {
    enum { Ok, Unknown, Bad } result = Bad;
    QString name;
    QJsonObject fields;   // only those the message may have
};
Checked check(Side side, const QByteArray &payload);
bool isAck(const QString &name);          // comes as fast as files and pictures go, so it has a limit of its own
bool forStrangers(const QString &name);   // allowed before the phone is known

QByteArray hash(const QByteArray &certificateDer);
QByteArray proof(const QByteArray &secret, const char *who, const QByteArray &pc, const QByteArray &phone);   // who: "phone" or "pc"
QByteArray commitment(const QByteArray &nonce, const QByteArray &pc, const QByteArray &phone);
QString code(const QByteArray &pc, const QByteArray &phone, const QByteArray &noncePc, const QByteArray &noncePhone);
QByteArray random(int bytes);
QString text64(const QByteArray &data);
std::optional<QByteArray> data64(const QString &text, int size);
bool same(const QByteArray &a, const QByteArray &b);   // takes as long for a near miss as for a far one

bool isPrivate(const QString &address);
struct Link {
    int port = 0;
    QByteArray pc, secret;
    QStringList addresses;
};
QString linkText(const Link &link);
std::optional<Link> readLink(const QString &text);

int smsParts(const QString &text);   // as how many texts it is sent (and charged)
bool goodPage(const QString &url);   // a web address that may be offered to open: http or https, no login in it, plain ASCII
QString safeName(const QString &name);   // what a file of the phone's may be called here: one name, not hidden, not too long
QString oneLine(const QString &text);   // a name or title of the phone's: no line breaks, control or direction characters

} // namespace phone
