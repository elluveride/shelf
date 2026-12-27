import QtQuick
import ShelfKit

// Product page screenshots: a horizontal strip of rounded thumbnails (loaded asynchronously from Flathub's CDN and
// cached on disk), paged with round arrow buttons; a placeholder tile shows while each image loads.
Item {
    id: carousel
    property var shots: []
    implicitHeight: shots.length > 0 ? Tokens.appStoreScreenshotHeight : 0
    visible: shots.length > 0

    ListView {
        id: list
        Scroller { of: list; bars: false }
        anchors.fill: parent
        orientation: ListView.Horizontal
        spacing: Tokens.appStoreScreenshotGap
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: carousel.shots
        cacheBuffer: Math.max(0, width)   // the next couple of screenshots start loading before they scroll in
        Behavior on contentX { enabled: !list.moving; MotionAnimation { duration: Tokens.appStoreCarouselMs } }
        delegate: Rectangle {
            id: tile
            required property var modelData
            readonly property real aspect: img.status === Image.Ready && img.implicitHeight > 0
                                           ? img.implicitWidth / img.implicitHeight : Tokens.appStoreScreenshotAspect
            height: list.height
            width: Math.round(height * aspect)
            radius: Tokens.appStoreScreenshotRadius
            color: Tokens.appStorePlaceholder
            clip: true
            Image {
                id: img
                anchors.fill: parent
                anchors.margins: Tokens.appStoreHairline
                source: tile.modelData.thumbnail
                asynchronous: true
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                opacity: status === Image.Ready ? 1 : 0
                Behavior on opacity { MotionAnimation { duration: Tokens.appStoreFadeMs; curve: "easeInOut" } }
            }
            Rectangle {   // hairline frame, like the App Store's screenshot cards
                anchors.fill: parent
                radius: parent.radius
                color: "transparent"
                border.width: Tokens.appStoreHairline
                border.color: Tokens.separator
            }
        }
    }

    component Arrow: Rectangle {
        id: arrow
        property int step: 1
        readonly property bool can: step < 0 ? !list.atXBeginning : !list.atXEnd
        visible: can
        width: Tokens.appStoreCarouselButton; height: width; radius: width / 2
        color: Tokens.appStoreCarouselButtonFill
        anchors.verticalCenter: parent.verticalCenter
        SFSymbol {
            anchors.centerIn: parent
            name: arrow.step < 0 ? "chevron.left" : "chevron.right"
            pointSize: Tokens.appStoreBackGlyph
            color: Tokens.labelPrimary
        }
        MouseArea {
            anchors.fill: parent
            onClicked: {
                const target = list.contentX + arrow.step * list.width * Tokens.appStoreCarouselPage
                list.contentX = Math.max(list.originX, Math.min(target, list.originX + list.contentWidth - list.width))
            }
        }
    }
    Arrow { step: -1; x: Tokens.appStoreCarouselInset }
    Arrow { step: 1; x: parent.width - width - Tokens.appStoreCarouselInset }
}
