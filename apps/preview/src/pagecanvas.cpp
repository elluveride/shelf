#include "pagecanvas.h"
#include "document.h"
#include "signature.h"
#include "theme.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;
using namespace shelfui;

PageCanvas::PageCanvas(Document &doc, QWidget *parent)
    : QLabel(parent), m_doc(doc), m_stroke(Annotation::defaultStroke()), m_fill(Qt::transparent),
      m_highlight(Annotation::defaultHighlight())
{
    setObjectName(u"canvas"_s);
    setAccessibleName(tr("Page"));
    setAlignment(Qt::AlignCenter);
    setFocusPolicy(Qt::ClickFocus);
    setMouseTracking(true);       // the pointer's shape over a corner handle
}

double PageCanvas::scale() const
{
    const QSize page = m_doc.pageSize(m_doc.currentPage());
    return page.isEmpty() ? 1.0 : double(width()) / page.width();
}

QPointF PageCanvas::toImage(const QPointF &pos) const { return pos / scale(); }

QPoint PageCanvas::clamp(const QPoint &pos) const
{
    return QPoint(qBound(0, pos.x(), std::max(0, width() - 1)), qBound(0, pos.y(), std::max(0, height() - 1)));
}

qreal PageCanvas::markupUnit() const
{
    const QSize page = m_doc.pageSize(m_doc.currentPage());
    return std::max(1.0, std::max(page.width(), page.height()) / 1000.0);
}

void PageCanvas::setTool(Tool tool)
{
    commit();
    m_tool = tool;
    if (tool != Select) clearSelection();
    setCursor(tool == Select ? Qt::ArrowCursor : tool == Text ? Qt::IBeamCursor : Qt::CrossCursor);
    Q_EMIT toolChanged(tool);
}

void PageCanvas::selectAnnotation(int index)
{
    if (index >= m_doc.annotations(m_doc.currentPage()).size()) index = -1;
    if (index == m_selected) return;
    m_selected = index;
    update();
    Q_EMIT annotationSelected(index);
}

QRect PageCanvas::selectionImageRect() const
{
    const QSize image = m_doc.pageSize(m_doc.currentPage());
    if (image.isEmpty() || m_selection.width() < 2 || m_selection.height() < 2 || width() <= 0 || height() <= 0) return {};
    const double sx = double(image.width()) / width(), sy = double(image.height()) / height();
    // snap each selection edge to the nearest pixel edge of the page
    const QPoint topLeft(qRound(m_selection.left() * sx), qRound(m_selection.top() * sy));
    const QPoint bottomRight(qRound((m_selection.left() + m_selection.width()) * sx) - 1,
                             qRound((m_selection.top() + m_selection.height()) * sy) - 1);
    return QRect(topLeft, bottomRight).intersected(QRect(QPoint(0, 0), image));
}

void PageCanvas::clearSelection()
{
    const bool had = !m_selection.isNull();
    m_selection = {};
    if (m_drag == RectSelect) m_drag = None;
    update();
    if (had) Q_EMIT selectionChanged();
}

void PageCanvas::reset()
{
    if (m_editor) { m_editor->deleteLater(); m_editor = nullptr; }
    if (m_fieldEditor) { m_fieldEditor->removeEventFilter(this); m_fieldEditor->deleteLater(); m_fieldEditor = nullptr; }
    m_field = -1;
    m_editing = -1;
    m_drag = None;
    m_selection = {};
    m_selected = -1;
    update();
    Q_EMIT selectionChanged();
    Q_EMIT annotationSelected(-1);
}

void PageCanvas::deleteSelected()
{
    if (m_selected < 0) return;
    if (m_editing == m_selected) { if (m_editor) m_editor->deleteLater(); m_editor = nullptr; m_editing = -1; }
    m_doc.removeAnnotation(m_selected);
    m_selected = -1;
    update();
    Q_EMIT annotationSelected(-1);
    Q_EMIT annotationsChanged();
}

void PageCanvas::applyToSelected(const std::function<void(Annotation &)> &change)
{
    if (m_selected < 0) return;
    Annotation a = m_doc.annotations(m_doc.currentPage()).at(m_selected);
    change(a);
    m_doc.replaceAnnotation(m_selected, a);
    update();
    Q_EMIT annotationsChanged();
}

void PageCanvas::setStrokeColor(const QColor &c)
{
    m_stroke = c;
    applyToSelected([c](Annotation &a) { if (a.kind != Annotation::Highlight) a.stroke = c; });
}
void PageCanvas::setFillColor(const QColor &c)
{
    m_fill = c;
    applyToSelected([c](Annotation &a) { if (a.kind == Annotation::Rectangle || a.kind == Annotation::Oval) a.fill = c; });
}
void PageCanvas::setHighlightColor(const QColor &c)
{
    m_highlight = c;
    applyToSelected([c](Annotation &a) { if (a.kind == Annotation::Highlight) a.fill = c; });
}
void PageCanvas::setLineWidth(qreal points)
{
    m_lineWidth = points;
    const qreal px = points * markupUnit();
    applyToSelected([px](Annotation &a) { a.lineWidth = px; });
}
void PageCanvas::setFontSize(qreal points)
{
    m_fontSize = points;
    const qreal px = points * markupUnit();
    applyToSelected([px](Annotation &a) { if (a.kind == Annotation::Text) a.fontSize = px; });
}

int PageCanvas::handleAt(const QPointF &pos) const
{
    const auto &list = m_doc.annotations(m_doc.currentPage());
    if (m_tool != Select || m_selected < 0 || m_selected >= list.size() || m_selected == m_editing) return -1;
    const QRectF b = list.at(m_selected).bounds();
    const QPointF corners[] = {b.topLeft(), b.topRight(), b.bottomLeft(), b.bottomRight()};
    int best = -1;
    double nearest = t::preview_handleSize + 1;            // easier to hit than it is to see
    for (int i = 0; i < 4; ++i)
        if (const double d = QLineF(corners[i] * scale(), pos).length(); d < nearest) { nearest = d; best = i; }
    return best;
}

void PageCanvas::showCursor(const QPointF &pos)
{
    if (m_tool != Select || m_drag == RectSelect || cursor().shape() == Qt::CrossCursor) return;
    const int h = m_drag == Resizing ? m_handle : handleAt(pos);
    setCursor(h < 0 ? Qt::ArrowCursor : h == 0 || h == 3 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
}

void PageCanvas::addSignature(const Signature &signature)
{
    const QSize page = m_doc.pageSize(m_doc.currentPage());
    if (page.isEmpty() || signature.strokes.isEmpty()) return;
    setTool(Select);
    clearSelection();
    const double aspect = signature.aspect();
    const double width = std::min(double(page.width() * t::preview_signaturePage), page.height() * 0.3 * aspect), height = width / aspect;
    const QPointF centre = toImage(visibleRegion().isEmpty() ? QRectF(rect()).center() : QRectF(visibleRegion().boundingRect()).center());
    Annotation a;
    a.kind = Annotation::Signature;
    a.stroke = Qt::black;
    a.lineWidth = height * t::preview_signatureInk;
    a.start = QPointF(std::clamp(centre.x() - width / 2, 0.0, std::max(0.0, page.width() - width)), std::clamp(centre.y() - height / 2, 0.0, std::max(0.0, page.height() - height)));
    a.end = a.start + QPointF(width, height);
    for (const QPolygonF &s : signature.strokes) {
        QPolygonF q;
        for (const QPointF &p : s) q.append(a.start + p * height);
        a.strokes.append(q);
    }
    const int index = m_doc.addAnnotation(a);
    setFocus();
    selectAnnotation(index);
    Q_EMIT annotationsChanged();
}

int PageCanvas::annotationAt(const QPointF &imagePos) const
{
    const auto &list = m_doc.annotations(m_doc.currentPage());
    const qreal tolerance = 4 / scale();
    for (int i = list.size() - 1; i >= 0; --i)
        if (list.at(i).hitTest(imagePos, tolerance)) return i;
    return -1;
}

void PageCanvas::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || m_doc.pageCount() == 0) return;
    commit();
    const QPoint pos = clamp(e->position().toPoint());
    const QPointF img = toImage(pos);
    m_pressImage = img;
    m_moved = false;
    if (m_tool == Select) {
        if (const int handle = handleAt(e->position()); handle >= 0) {
            m_original = m_doc.annotations(m_doc.currentPage()).at(m_selected);
            m_handle = handle;
            m_drag = Resizing;
            return;
        }
        const int hit = annotationAt(img);
        if (hit >= 0) {
            clearSelection();
            selectAnnotation(hit);
            m_original = m_doc.annotations(m_doc.currentPage()).at(hit);
            m_drag = Moving;
            return;
        }
        selectAnnotation(-1);
        if (const int field = fieldAt(img); field >= 0) {
            clearSelection();
            editField(field);
            return;
        }
        m_drag = RectSelect;
        m_selectionOrigin = pos;
        m_selection = QRect(pos, QSize(1, 1));
        update();
        Q_EMIT selectionChanged();
        return;
    }
    if (m_tool == Text) {
        Annotation a;
        a.kind = Annotation::Text;
        a.start = img;
        a.text = tr("Text");
        a.stroke = m_stroke;
        a.fontSize = m_fontSize * markupUnit();
        const int index = m_doc.addAnnotation(a);
        setTool(Select);
        selectAnnotation(index);
        Q_EMIT annotationsChanged();
        beginTextEdit(index);
        return;
    }
    m_draft = Annotation();
    m_draft.start = m_draft.end = img;
    m_draft.stroke = m_stroke;
    m_draft.lineWidth = m_lineWidth * markupUnit();
    switch (m_tool) {
    case Sketch: m_draft.kind = Annotation::Sketch; m_draft.points = QPolygonF{img}; break;
    case Line: m_draft.kind = Annotation::Line; break;
    case Arrow: m_draft.kind = Annotation::Arrow; break;
    case Rectangle: m_draft.kind = Annotation::Rectangle; m_draft.fill = m_fill; break;
    case Oval: m_draft.kind = Annotation::Oval; m_draft.fill = m_fill; break;
    case Highlight: m_draft.kind = Annotation::Highlight; m_draft.fill = m_highlight; break;
    default: break;
    }
    m_drag = Drawing;
}

void PageCanvas::updateDrag(const QPoint &rawPos)
{
    const QPoint pos = clamp(rawPos);
    const QPointF img = toImage(pos);
    switch (m_drag) {
    case RectSelect:
        m_selection = QRect(m_selectionOrigin, pos).normalized();
        Q_EMIT selectionChanged();
        break;
    case Moving:
    case Resizing: {
        if (img == m_pressImage && !m_moved) return;
        if (!std::exchange(m_moved, true)) m_doc.rememberForUndo();
        Annotation a = m_original;
        if (m_drag == Moving) a.translate(img - m_pressImage);
        else {
            // the opposite corner stays; a signature and text keep their shape, lines never turn inside out
            const QRectF from = a.kind == Annotation::Text ? a.bounds() : a.rect();
            const bool left = m_handle == 0 || m_handle == 2, top = m_handle < 2;
            const QPointF by = img - m_pressImage;
            const double least = 6 / scale();
            double w = std::max(least, from.width() + (left ? -by.x() : by.x())), h = std::max(least, from.height() + (top ? -by.y() : by.y()));
            if ((a.kind == Annotation::Text || a.kind == Annotation::Signature) && !from.isEmpty()) {
                const double f = std::max({w / from.width(), h / from.height(), least / std::min(from.width(), from.height())});
                w = from.width() * f;
                h = from.height() * f;
            }
            a.resizeTo(QRectF(left ? from.right() - w : from.left(), top ? from.bottom() - h : from.top(), w, h));
        }
        m_doc.replaceAnnotation(m_selected, a);
        break;
    }
    case Drawing:
        m_draft.end = img;
        if (m_draft.kind == Annotation::Sketch) m_draft.points.append(img);
        break;
    case None:
        return;
    }
    update();
}

void PageCanvas::mouseMoveEvent(QMouseEvent *e)
{
    showCursor(e->position());
    updateDrag(e->position().toPoint());
}

void PageCanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || m_drag == None) return;
    updateDrag(e->position().toPoint());
    const Drag finished = m_drag;
    m_drag = None;
    if (finished == Drawing) finishDrawing();
    else if ((finished == Moving || finished == Resizing) && m_moved) Q_EMIT annotationsChanged();
    else if (finished == RectSelect && !hasSelection()) clearSelection();
    update();
}

void PageCanvas::finishDrawing()
{
    const QRectF r = m_draft.rect();
    const qreal minimum = 2 / scale();
    const bool tiny = m_draft.kind == Annotation::Sketch ? m_draft.points.size() < 2
                                                         : (r.width() < minimum && r.height() < minimum);
    if (tiny) return;
    const int index = m_doc.addAnnotation(m_draft);
    // like Preview, a drawn shape ends up selected with the pointer back, ready to move or restyle
    if (m_tool != Sketch && m_tool != Highlight) setTool(Select);
    selectAnnotation(index);
    Q_EMIT annotationsChanged();
}

void PageCanvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int hit = annotationAt(toImage(e->position()));
    if (hit >= 0 && m_doc.annotations(m_doc.currentPage()).at(hit).kind == Annotation::Text) {
        selectAnnotation(hit);
        beginTextEdit(hit);
    }
}

void PageCanvas::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && m_selected >= 0) {
        deleteSelected();
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        selectAnnotation(-1);
        clearSelection();
        return;
    }
    QLabel::keyPressEvent(e);
}

void PageCanvas::beginTextEdit(int index)
{
    const Annotation a = m_doc.annotations(m_doc.currentPage()).at(index);
    if (m_editor) m_editor->deleteLater();
    m_editing = index;
    auto *editor = new QLineEdit(a.text, this);
    m_editor = editor;
    QFont f = a.font();
    f.setPixelSize(std::max(6, qRound(a.fontSize * scale())));
    editor->setFont(f);
    editor->setFrame(false);
    QPalette pal = editor->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, a.stroke);
    editor->setPalette(pal);
    const QRectF box = a.bounds();
    editor->setGeometry(QRectF(box.topLeft() * scale(), QSizeF(std::max(box.width() * scale() * 3, 120.0), box.height() * scale() + 4)).toRect());
    editor->selectAll();
    editor->show();
    editor->setFocus();
    connect(editor, &QLineEdit::editingFinished, this, &PageCanvas::commitTextEdit);
    update();
}

void PageCanvas::commitTextEdit()
{
    if (m_editing < 0 || !m_editor) return;
    const int index = m_editing;
    const QString text = m_editor->text();
    m_editing = -1;
    m_editor->deleteLater();
    m_editor = nullptr;
    if (index >= m_doc.annotations(m_doc.currentPage()).size()) return;
    if (text.trimmed().isEmpty()) {
        m_selected = index;
        deleteSelected();
        return;
    }
    Annotation a = m_doc.annotations(m_doc.currentPage()).at(index);
    a.text = text;
    m_doc.replaceAnnotation(index, a);
    update();
    Q_EMIT annotationsChanged();
}

void PageCanvas::paintEvent(QPaintEvent *event)
{
    if (m_doc.pageCount() == 0 || pixmap().isNull()) return;
    QPainter p(this);
    p.setClipRect(event->rect());
    // zoomed in, the picture is smaller than the widget: only what shows is scaled up, here
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (m_frame.isNull()) p.drawPixmap(rect(), pixmap());
    else p.drawImage(rect(), m_frame);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = scale();
    if (m_doc.isPdf() && m_tool == Select) {   // where one can write
        QColor tint = theme().accent;
        tint.setAlphaF(0.10f);
        for (const Document::Field &f : m_doc.fields(m_doc.currentPage()))
            if (!f.readOnly) p.fillRect(QRectF(f.rect.topLeft() * s, f.rect.size() * s), tint);
    }
    if (!m_matches.isEmpty()) {   // like a marker: the ink under it stays readable
        p.setCompositionMode(QPainter::CompositionMode_Multiply);
        for (const QRectF &r : std::as_const(m_matches)) p.fillRect(QRectF(r.topLeft() * s, r.size() * s), qc(t::preview_match_light));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    p.save();
    p.scale(s, s);
    const auto &list = m_doc.annotations(m_doc.currentPage());
    for (int i = 0; i < list.size(); ++i)
        if (i != m_editing) list.at(i).paint(p);
    if (m_drag == Drawing) m_draft.paint(p);
    p.restore();

    const Theme &th = theme();
    if (m_selected >= 0 && m_selected < list.size() && m_selected != m_editing) {
        const QRectF b = list.at(m_selected).bounds();
        const QRectF box(b.topLeft() * s, b.bottomRight() * s);
        p.setPen(QPen(th.accent, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box);
        const qreal h = t::preview_handleSize;
        p.setBrush(th.handle);
        for (const QPointF &c : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()})
            p.drawEllipse(c, h / 2, h / 2);
    }
    if (!m_selection.isNull()) {
        // marching-ants style rectangular selection
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(th.handle, 1));
        p.drawRect(QRectF(m_selection).adjusted(0.5, 0.5, -0.5, -0.5));
        QPen dash(th.accent, 1, Qt::DashLine);
        p.setPen(dash);
        p.drawRect(QRectF(m_selection).adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

// ---------------------------------------------------------------- PDF forms
void PageCanvas::commit()
{
    if (m_editing >= 0) commitTextEdit();
    commitField();
}

int PageCanvas::fieldAt(const QPointF &pos) const
{
    const auto list = m_doc.fields(m_doc.currentPage());
    for (int i = list.size() - 1; i >= 0; --i)
        if (!list.at(i).readOnly && list.at(i).rect.contains(pos)) return i;
    return -1;
}

void PageCanvas::editField(int index)
{
    commit();
    const int page = m_doc.currentPage();
    const auto list = m_doc.fields(page);
    if (index < 0 || index >= list.size()) return;
    const Document::Field f = list.at(index);
    const auto set = [this, page, index](const QString &v) {
        if (m_doc.setField(page, index, v)) Q_EMIT fieldChanged();
    };
    const QRect box = QRectF(f.rect.topLeft() * scale(), f.rect.size() * scale()).toAlignedRect();
    switch (f.kind) {
    case Document::Field::Check: set(f.value.isEmpty() ? u"1"_s : QString()); return;
    case Document::Field::Radio: set(u"1"_s); return;
    case Document::Field::Choice: {
        QMenu *menu = newMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (const QString &c : f.choices) {
            QAction *a = menu->addAction(QString(c).replace(u'&', u"&&"_s), this, [set, c] { set(c); });
            a->setCheckable(true);
            a->setChecked(c == f.value);
        }
        menu->popup(mapToGlobal(box.bottomLeft()));
        return;
    }
    case Document::Field::Text: break;
    }
    // black on white in Dark Mode too: it is the paper that is written on
    QFont font = uiFont(12, QFont::Normal);
    const double px = f.fontSize > 0 ? f.fontSize * scale() : std::min(box.height() * 0.7, 12.0 * 2 * scale());
    font.setPixelSize(std::max(6, qRound(px)));
    const QString css = u"background: white; color: black; border: none; padding: 0; selection-background-color: %1;"_s.arg(theme().accent.name());
    if (f.multiline) {
        auto *e = new QPlainTextEdit(f.value, this);
        e->setFrameShape(QFrame::NoFrame);
        e->setTabChangesFocus(true);
        e->moveCursor(QTextCursor::End);
        m_fieldEditor = e;
    } else {
        auto *e = new QLineEdit(f.value, this);
        e->setFrame(false);
        if (f.maxLength > 0) e->setMaxLength(f.maxLength);
        if (f.password) e->setEchoMode(QLineEdit::Password);
        e->selectAll();
        connect(e, &QLineEdit::returnPressed, this, [this] { commitField(); setFocus(); });
        m_fieldEditor = e;
    }
    m_field = index;
    m_fieldPage = page;
    m_fieldEditor->setObjectName(u"fieldEditor"_s);
    m_fieldEditor->setFont(font);
    m_fieldEditor->setStyleSheet(css);
    m_fieldEditor->setGeometry(box.adjusted(1, 1, -1, -1));
    m_fieldEditor->installEventFilter(this);
    m_fieldEditor->show();
    m_fieldEditor->setFocus();
}

void PageCanvas::commitField()
{
    if (!m_fieldEditor || m_field < 0) return;
    const auto *line = qobject_cast<QLineEdit *>(m_fieldEditor.data());
    const QString text = line ? line->text() : static_cast<QPlainTextEdit *>(m_fieldEditor.data())->toPlainText();
    const int field = std::exchange(m_field, -1);
    m_fieldEditor->removeEventFilter(this);
    m_fieldEditor->deleteLater();
    m_fieldEditor = nullptr;
    if (m_doc.setField(m_fieldPage, field, text)) Q_EMIT fieldChanged();
}

bool PageCanvas::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_fieldEditor && m_field >= 0) {
        if (e->type() == QEvent::FocusOut && static_cast<QFocusEvent *>(e)->reason() != Qt::PopupFocusReason) {
            QMetaObject::invokeMethod(this, &PageCanvas::commitField, Qt::QueuedConnection);
        } else if (e->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(e)->key();
            if (key == Qt::Key_Escape) {           // as it was
                m_field = -1;
                m_fieldEditor->removeEventFilter(this);
                m_fieldEditor->deleteLater();
                m_fieldEditor = nullptr;
                setFocus();
                return true;
            }
            if (key == Qt::Key_Tab || key == Qt::Key_Backtab) {
                const auto list = m_doc.fields(m_doc.currentPage());
                const int from = m_field, step = key == Qt::Key_Tab ? 1 : list.size() - 1;
                commitField();
                for (int i = (from + step) % list.size(); i != from; i = (i + step) % list.size())
                    if (list.at(i).kind == Document::Field::Text && !list.at(i).readOnly) { editField(i); break; }
                return true;
            }
        }
    }
    return QLabel::eventFilter(o, e);
}
