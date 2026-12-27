import QtQuick
import ShelfKit

// Word, Excel and PowerPoint files as text and tables (officereader.h): a page to scroll, a grid with a tab per sheet, or
// a column of slides.
Item {
    id: root
    property var window
    readonly property string what: quickLook.officeState
    readonly property bool broken: what === "error"

    GenericPreview { anchors.fill: parent; visible: root.broken; note: quickLook.officeError }
    Rectangle {
        anchors.fill: parent
        visible: !root.broken
        radius: Tokens.quicklookContentRadius
        color: Tokens.quicklookContent
        clip: true
        Loader {
            anchors.fill: parent
            sourceComponent: root.what === "document" ? documentView : root.what === "sheets" ? sheetsView : root.what === "slides" ? slidesView : null
        }
    }

    component Reading: TextEdit {
        readOnly: true
        selectByMouse: true
        activeFocusOnPress: false
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        color: Tokens.quicklookCodeText
        selectionColor: Tokens.textHighlight; selectedTextColor: color
        font.family: Tokens.fontFamilyText
        font.pixelSize: Tokens.quicklookBodyFontSize
    }
    component More: Text {
        text: qsTr("There is more. Open the file to see all of it.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.quicklookSecondaryText
    }

    Component {
        id: documentView
        Flickable {
            id: scrolled
            Scroller { of: scrolled }
            contentWidth: width
            contentHeight: page.height + 2 * Tokens.quicklookOfficeMargin
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: page
                x: Tokens.quicklookOfficeMargin; y: Tokens.quicklookOfficeMargin
                width: parent.width - 2 * Tokens.quicklookOfficeMargin
                spacing: Tokens.quicklookTextPadding
                Reading { objectName: "officeText"; width: parent.width; text: quickLook.officeHtml }
                More { visible: quickLook.officeCut }
            }
        }
    }

    Component {
        id: slidesView
        ListView {
            id: scrolled2
            Scroller { of: scrolled2 }
            objectName: "officeSlides"
            model: quickLook.slides
            boundsBehavior: Flickable.StopAtBounds
            spacing: Tokens.quicklookTextPadding
            topMargin: Tokens.quicklookTextPadding; bottomMargin: Tokens.quicklookTextPadding
            footer: Item { width: 1; height: quickLook.officeCut ? Tokens.quicklookOfficeMargin : 0; More { x: Tokens.quicklookOfficeMargin; y: Tokens.quicklookTextPadding; visible: quickLook.officeCut } }
            delegate: Item {
                id: slide
                required property var modelData
                required property int index
                width: ListView.view.width
                height: card.height
                Text {
                    anchors { right: card.left; rightMargin: Tokens.quicklookTextPadding / 2; top: card.top; topMargin: Tokens.quicklookTextPadding / 2 }
                    text: slide.index + 1
                    font: Tokens.subheadlineStyleFont
                    color: Tokens.quicklookSecondaryText
                }
                Rectangle {
                    id: card
                    x: Tokens.quicklookOfficeMargin
                    width: parent.width - x - Tokens.quicklookTextPadding
                    height: Math.max(width * Tokens.quicklookSlideAspect, lines.implicitHeight + 2 * Tokens.quicklookTextPadding)
                    radius: Tokens.controlRadius
                    color: Tokens.quicklookOfficeCard
                    border.width: 1
                    border.color: Tokens.quicklookOfficeLine
                    Column {
                        id: lines
                        x: Tokens.quicklookTextPadding; y: Tokens.quicklookTextPadding
                        width: parent.width - 2 * x
                        spacing: Tokens.quicklookTextPadding / 2
                        Text {
                            visible: text !== ""
                            width: parent.width
                            text: slide.modelData.title
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font: Tokens.title2StyleEmphasizedFont
                            color: Tokens.quicklookCodeText
                        }
                        Reading { visible: slide.modelData.html !== ""; width: parent.width; text: slide.modelData.html }
                    }
                }
            }
        }
    }

    Component {
        id: sheetsView
        Item {
            id: book
            property int current: 0
            readonly property var sheet: quickLook.sheet(current)
            readonly property real rowHeight: Tokens.quicklookSheetRowHeight
            FontMetrics { id: fm; font: Tokens.subheadlineStyleFont }
            ListView {   // sheet tabs
                id: tabs
                Scroller { of: tabs; bars: false }
                objectName: "officeTabs"
                visible: count > 1
                width: parent.width; height: visible ? Tokens.quicklookSheetTabs : 0
                orientation: ListView.Horizontal
                boundsBehavior: Flickable.StopAtBounds
                leftMargin: Tokens.quicklookTextPadding / 2
                model: quickLook.sheetNames
                delegate: Item {
                    id: tab
                    required property string modelData
                    required property int index
                    width: name.implicitWidth + 2 * Tokens.quicklookButtonPadding
                    height: tabs.height
                    Rectangle {
                        anchors { fill: parent; margins: 3 }
                        radius: height / 2
                        color: tab.index === book.current ? Tokens.quicklookOfficeSelected : "transparent"
                    }
                    Text {
                        id: name
                        anchors.centerIn: parent
                        text: tab.modelData
                        textFormat: Text.PlainText
                        font: Tokens.subheadlineStyleFont
                        color: tab.index === book.current ? Tokens.quicklookCodeText : Tokens.quicklookSecondaryText
                    }
                    TapHandler { onTapped: { book.current = tab.index; grid.contentX = 0; grid.contentY = 0 } }
                }
            }
            Item {   // A B C
                id: letters
                x: Tokens.quicklookSheetRowNumbers; y: tabs.height
                width: parent.width - x; height: book.rowHeight
                clip: true
                Repeater {
                    model: grid.columns > 0 ? grid.rightColumn - grid.leftColumn + 1 : 0
                    Text {
                        required property int index
                        readonly property int column: grid.leftColumn + index
                        readonly property var cell: { grid.contentX; grid.contentWidth; return grid.itemAtCell(Qt.point(column, Math.max(0, grid.topRow))) }
                        x: cell ? cell.x - grid.contentX : 0
                        width: cell ? cell.width : 0
                        height: book.rowHeight
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                        text: book.sheet && column >= 0 ? book.sheet.columnName(column) : ""
                        font: Tokens.captionFont
                        color: Tokens.quicklookSecondaryText
                    }
                }
            }
            Item {   // 1 2 3
                y: letters.y + letters.height
                width: letters.x; height: parent.height - y
                clip: true
                Repeater {
                    model: grid.rows > 0 ? grid.bottomRow - grid.topRow + 1 : 0
                    Text {
                        required property int index
                        readonly property int row: grid.topRow + index
                        y: row * (book.rowHeight + grid.rowSpacing) - grid.contentY
                        width: letters.x; height: book.rowHeight
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                        text: row + 1
                        font: Tokens.captionFont
                        color: Tokens.quicklookSecondaryText
                    }
                }
            }
            Rectangle {   // the lines between the cells are this showing through
                anchors { fill: grid; leftMargin: -1; topMargin: -1 }
                color: Tokens.quicklookOfficeLine
            }
            TableView {
                id: grid
                Scroller { of: grid }
                objectName: "officeGrid"
                x: letters.x; y: letters.y + letters.height
                width: parent.width - x; height: parent.height - y
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: book.sheet
                columnSpacing: 1; rowSpacing: 1
                reuseItems: true
                rowHeightProvider: () => book.rowHeight
                columnWidthProvider: (c) => Math.round(Math.max(Tokens.quicklookSheetMinColumn, Math.min(Tokens.quicklookSheetMaxColumn,
                                            (book.sheet ? book.sheet.characters(c) : 0) * fm.averageCharacterWidth * 1.15 + Tokens.quicklookTextPadding)))
                onModelChanged: forceLayout()
                delegate: Rectangle {
                    required property string display
                    required property bool number
                    implicitWidth: 1; implicitHeight: 1
                    color: Tokens.quicklookContent
                    Text {
                        anchors { fill: parent; leftMargin: 5; rightMargin: 5 }
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: parent.number ? Text.AlignRight : Text.AlignLeft
                        text: parent.display
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.quicklookCodeText
                    }
                }
            }
        }
    }
}
