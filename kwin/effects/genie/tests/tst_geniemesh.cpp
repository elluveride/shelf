// SPDX-License-Identifier: GPL-2.0-or-later
// geniemesh.h against the reference port's output (tests/README.md).
#include "geniemesh.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

namespace G = shelf::genie;

static G::Rect rect(const QJsonObject &o)
{
    return {o[u"x"].toDouble(), o[u"y"].toDouble(), o[u"width"].toDouble(), o[u"height"].toDouble()};
}

static G::Edge edge(const QString &e)
{
    return e == u"top" ? G::Edge::Top : e == u"left" ? G::Edge::Left : e == u"right" ? G::Edge::Right : G::Edge::Bottom;
}

class TestGenieMesh : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void fixtures();
    void endpoints();
};

void TestGenieMesh::fixtures()
{
    QFile f(QStringLiteral(GENIE_FIXTURES));
    QVERIFY2(f.open(QIODevice::ReadOnly), "fixture path missing");
    const QJsonArray cases = QJsonDocument::fromJson(f.readAll()).array();
    QVERIFY(cases.size() > 40);
    for (const auto &v : cases) {
        const QJsonObject c = v.toObject();
        const G::Rect w = rect(c[u"window"].toObject()), i = rect(c[u"icon"].toObject());
        const QString es = c[u"edge"].toString();
        const G::Edge e = edge(es);
        const double p = c[u"progress"].toDouble();
        const auto rows = G::mesh(p, w, i, e);
        const QJsonArray pts = c[u"points"].toArray();
        const bool vertical = e == G::Edge::Bottom || e == G::Edge::Top;
        const int n = vertical ? c[u"rows"].toInt() : c[u"columns"].toInt();
        const QByteArray tag = QStringLiteral("%1 p=%2").arg(es).arg(p).toUtf8();
        QVERIFY2(int(rows.size()) == n, QByteArray(tag + " row count " + QByteArray::number(rows.size()) + " vs " + QByteArray::number(n)).constData());
        for (int k = 0; k < n; ++k) {
            double local, position, near, far;
            if (vertical) {   // [0, local, near, pos, breadth, local, far, pos] per row
                local = pts[k * 8 + 1].toDouble();
                near = pts[k * 8 + 2].toDouble();
                position = pts[k * 8 + 3].toDouble();
                far = pts[k * 8 + 6].toDouble();
            } else {          // [local, 0, pos, near] x n, then [local, breadth, pos, far] x n
                local = pts[k * 4].toDouble();
                position = pts[k * 4 + 2].toDouble();
                near = pts[k * 4 + 3].toDouble();
                far = pts[(n + k) * 4 + 3].toDouble();
            }
            const auto &r = rows[size_t(k)];
            const double err = std::max({std::abs(r.local - local), std::abs(r.position - position),
                                         std::abs(r.near - near), std::abs(r.far - far)});
            QVERIFY2(err < 0.01, QByteArray(tag + " row " + QByteArray::number(k) + " off by " + QByteArray::number(err)).constData());
        }
        const auto ph = G::phases(p, w, i, e);
        QVERIFY2(std::abs(ph.bent - c[u"bent"].toDouble()) < 1e-5, tag.constData());
        QVERIFY2(std::abs(ph.poured - c[u"poured"].toDouble()) < 1e-5, tag.constData());
    }
}

void TestGenieMesh::endpoints()
{
    // progress 0 = the window itself, 1 = everything inside the tile.
    const G::Rect w{300, 150, 900, 600}, icon{1000, 1020, 56, 56};
    const auto open = G::mesh(0, w, icon, G::Edge::Bottom);
    QCOMPARE(open.front().position, 150.0);
    QCOMPARE(open.back().position, 750.0);
    QCOMPARE(open.front().near, 300.0);
    QCOMPARE(open.front().far, 1200.0);
    const auto shut = G::mesh(1, w, icon, G::Edge::Bottom);
    for (const auto &r : shut) {
        QVERIFY(r.position >= icon.y - 0.5);
        QVERIFY(r.near >= icon.x - 0.5 && r.far <= icon.x + icon.width + 0.5);
    }
    // a window already overlapping the Dock band still produces a mesh
    QVERIFY(G::mesh(0.5, G::Rect{300, 600, 900, 460}, icon, G::Edge::Bottom).size() >= 2);
}

QTEST_GUILESS_MAIN(TestGenieMesh)
#include "tst_geniemesh.moc"
