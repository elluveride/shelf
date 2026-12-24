#pragma once
#include <QDialog>
#include <QList>
#include <QMouseEvent>
#include <QPolygonF>
#include <QString>
#include <QWidget>

class QPainter;

// Signatures (Tools > Annotate > Signature and the Markup toolbar): drawn with the pointer, kept as lines, put on a page
// as an Annotation. They stay on this computer, in one file only its owner can read.
struct Signature {
    QString id;
    QList<QPolygonF> strokes;    // in a box 1 high and aspect() wide
    qreal aspect() const;
    // brings what was drawn into that box; false = nothing worth keeping
    static bool fromDrawing(const QList<QPolygonF> &drawn, Signature *out);
};

// The line through the points, smooth
void paintInk(QPainter &p, const QList<QPolygonF> &strokes, const QColor &color, qreal width);

class SignatureStore {
public:
    static QString path();                      // ~/.local/share/shelf/preview/signatures.json, 0600 in a 0700 folder
    static QList<Signature> load(bool *readable = nullptr);   // false: there is a file, but not one this can read
    static bool add(Signature signature, QString *error = nullptr);
    static bool remove(const QString &id, QString *error = nullptr);
private:
    static bool write(const QList<Signature> &all, QString *error);
};

// Where one signs: press and drag; every stroke adds to the drawing
class SignaturePad : public QWidget {
    Q_OBJECT
public:
    explicit SignaturePad(QWidget *parent = nullptr);
    const QList<QPolygonF> &strokes() const { return m_strokes; }
    void clear();
    QSize sizeHint() const override;
Q_SIGNALS:
    void changed();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QList<QPolygonF> m_strokes;
    bool m_down = false;
};

class SignatureDialog : public QDialog {
    Q_OBJECT
public:
    explicit SignatureDialog(QWidget *parent = nullptr);
    Signature signature() const { return m_result; }
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
private:
    SignaturePad *m_pad;
    Signature m_result;
};

// A saved signature in the toolbar's menu: click puts it on the page, the x that shows under the pointer deletes it
class SignatureRow : public QWidget {
    Q_OBJECT
public:
    explicit SignatureRow(const Signature &signature, QWidget *parent = nullptr);
    QSize sizeHint() const override;
Q_SIGNALS:
    void chosen();
    void deleteRequested();
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    void mouseMoveEvent(QMouseEvent *) override { update(); }
    void mousePressEvent(QMouseEvent *e) override { e->accept(); }
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QRectF cross() const;
    Signature m_signature;
};
