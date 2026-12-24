#pragma once
// The print sheet of Shelf's Qt Widgets apps (27-Golden-Gate-Print.png): the pages on the left, printer, copies, range,
// paper and orientation on the right, and the PDF menu.
#include "printers.h"

#include <QDialog>
#include <QMarginsF>

#include <functional>

class QCheckBox;
class QLineEdit;
class QPainter;
class QScrollArea;
class QVBoxLayout;

namespace shelfui {

struct PrintLayout {
    QSizeF page;               // points, as it is held (landscape: wider than tall)
    bool headerFooter = false;
};

struct PrintSource {
    QString title;             // the document's name
    QString folder;            // where Save as PDF starts
    QString app;               // offers "Print header and footer" under this name; empty = not offered
    std::function<int(const PrintLayout &)> layOut;          // the number of pages; called when paper or options change
    std::function<void(QPainter &, int page)> draw;          // one page of that layout, in points
    // A PDF that exists already is printed as it is, not drawn again: writes it to `path`. Pages are then its pages and
    // the printer fits them to the paper.
    std::function<bool(const QString &path, QString *error)> original;
};

class CapsuleButton;
class PopupButton;
class Radio;
class PagesView;

class PrintSheet : public QDialog
{
    Q_OBJECT
public:
    PrintSheet(PrintSource source, QWidget *parent);
    static PrintSheet *open(const PrintSource &source, QWidget *parent);
    // Writes pages from..to (1-based, 0 = all) as a PDF; also Export as PDF of the apps
    static bool writePdf(const PrintSource &source, const PrintLayout &layout, const QString &path, int from, int to, QString *error);
    // the same into a file the user chose just now: whole or not at all, and never over what another program wrote meanwhile
    static bool savePdfTo(const PrintSource &source, const PrintLayout &layout, const QString &path, int from, int to, QString *error);
    static PrintLayout defaultLayout();
    int pages() const { return m_pages; }
    bool ready() const { return m_loaded; }

Q_SIGNALS:
    void printed();

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    PrintLayout layoutNow() const;
    void relayout();
    void takePrinter(const QString &name);
    void takeOptions(const PrinterOptions &o);
    void updateRange();
    bool range(int *from, int *to) const;
    void print();
    void savePdf();
    void openInPreview();
    void setBusy(bool busy);
    void fail(const QString &title, const QString &reason);

    PrintSource m_source;
    Printers *m_printers;
    PrinterOptions m_options;
    QString m_printer, m_paper;
    int m_pages = 0;
    bool m_landscape = false, m_loaded = false, m_busy = false;
    PagesView *m_view;
    PopupButton *m_printerButton, *m_paperButton, *m_duplexButton;
    Radio *m_all, *m_some, *m_upright, *m_wide;
    QLineEdit *m_copies, *m_from, *m_to;
    QCheckBox *m_header = nullptr;
    CapsuleButton *m_print, *m_pdf;
    int m_duplex = 0;     // 0 off, 1 long edge, 2 short edge
};

} // namespace shelfui
