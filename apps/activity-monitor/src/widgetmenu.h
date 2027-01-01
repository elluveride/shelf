// The shared pop-up menu of Shelf's widget apps (apps/common/widgets/theme.h). Its header has the name of ours, so the one function
// is declared here.
#pragma once

#include <QString>

class QMenu;

class QWidget;

namespace shelfui { QMenu *newMenu(QWidget *parent, const QString &title); }

namespace am {
inline QMenu *newMenu(QWidget *parent, const QString &title = {}) { return shelfui::newMenu(parent, title); }
}
