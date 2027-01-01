#pragma once
#include "annotation.h"

#include <QLabel>
#include <QPointer>

#include <functional>

class Document;
class QLineEdit;

// The page view: shows the current page and draws its Markup annotations on top (not baked in until export).
// Select tool: click an annotation to select/move it (Delete removes it); drag on the page for a rectangular
// selection (Tools > Crop crops to it). Drawing tools drag out a new annotation, which stays selected.
// A QLabel (pixmap = page image) named "canvas".
class PageCanvas : public QLabel {
    Q_OBJECT
public:
    enum Tool { Select, Sketch, Line, Arrow, Rectangle, Oval, Text, Highlight };
    explicit PageCanvas(Document &doc, QWidget *parent = nullptr);

    Tool tool() const { return m_tool; }
    void setTool(Tool tool);
    int selectedAnnotation() const { return m_selected; }
    void selectAnnotation(int index);
    void setMatches(const QList<QRectF> &rects) { m_matches = rects; update(); }   // found words, image pixels
    bool hasSelection() const { return selectionImageRect().isValid(); }
    QRect selectionImageRect() const;
    void clearSelection();
    void reset();             // page changed / reloaded: drop all interaction state
    void deleteSelected();
    void addSignature(const struct Signature &signature);   // in the middle of what shows, selected
    void showFrame(const QImage &image) { m_frame = image; update(); }   // of a playing picture, in the page's place; null = the page
    bool showsFrame() const { return !m_frame.isNull(); }
    void commit();            // text still being typed goes into the document (before saving)

    QColor strokeColor() const { return m_stroke; }
    QColor fillColor() const { return m_fill; }
    QColor highlightColor() const { return m_highlight; }
    void setStrokeColor(const QColor &c);
    void setFillColor(const QColor &c);
    void setHighlightColor(const QColor &c);
    void setLineWidth(qreal points);
    void setFontSize(qreal points);

Q_SIGNALS:
    void annotationsChanged();
    void selectionChanged();
    void annotationSelected(int index);
    void toolChanged(int tool);
    void fieldChanged();      // a form field: the page looks different now

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    double scale() const;                       // widget px per image px
    QPointF toImage(const QPointF &pos) const;
    QPoint clamp(const QPoint &pos) const;
    qreal markupUnit() const;                   // image px per markup point (thicker lines on big images)
    int handleAt(const QPointF &pos) const;     // of the selected annotation, -1 = none
    void showCursor(const QPointF &pos);
    int annotationAt(const QPointF &imagePos) const;
    void updateDrag(const QPoint &pos);
    void finishDrawing();
    void applyToSelected(const std::function<void(Annotation &)> &change);
    void beginTextEdit(int index);
    void commitTextEdit();

    Document &m_doc;
    QImage m_frame;
    Tool m_tool = Select;
    int m_selected = -1;
    enum Drag { None, RectSelect, Moving, Resizing, Drawing } m_drag = None;
    QPoint m_selectionOrigin;
    QRect m_selection;            // widget coordinates
    QPointF m_pressImage;
    int m_handle = -1;            // Resizing: 0 top left, 1 top right, 2 bottom left, 3 bottom right
    bool m_moved = false;
    Annotation m_original, m_draft;
    QColor m_stroke, m_fill, m_highlight;
    qreal m_lineWidth = 3, m_fontSize = 24;
    QPointer<QLineEdit> m_editor;
    QList<QRectF> m_matches;
    int m_editing = -1;

    // PDF forms
    int fieldAt(const QPointF &imagePos) const;
    void editField(int index);
    void commitField();
    bool eventFilter(QObject *o, QEvent *e) override;
    QPointer<QWidget> m_fieldEditor;
    int m_field = -1, m_fieldPage = -1;
};
