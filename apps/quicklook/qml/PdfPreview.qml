import QtQuick
import QtQuick.Pdf
import ShelfKit

// PDF via QtPdf (qt6-webengine on Arch): every page, scrollable, fitted to the panel width.
RoundedClip {
    id: root
    property var window
    readonly property bool broken: doc.status === PdfDocument.Error
    PdfMultiPageView {
        id: view
        anchors.fill: parent
        visible: !root.broken
        document: PdfDocument {
            id: doc
            source: quickLook.url
        }
        Component.onCompleted: view.scaleToWidth(root.width, root.height)
        onWidthChanged: view.scaleToWidth(root.width, root.height)
    }
    GenericPreview { anchors.fill: parent; visible: root.broken }
}
