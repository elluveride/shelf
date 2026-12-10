import QtQuick
import QtQuick.Effects
import QtQuick.Window
import ShelfKit
import ShelfShell

// Photos widget (macOS's Photos "Featured Photo"): a photo from ~/Pictures, full bleed in the rounded card,
// changing every hour (PhotoLibrary). Dimmed desktop: the photo fades into the tinted glass, like Golden Gate's
// monochrome widgets. No photos: the card says where they come from.
Item {
    id: ph
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property int slot: 0
    property bool preview: false
    Component.onCompleted: Photos.acquire()
    Component.onDestruction: Photos.release()

    readonly property url source: { Photos.epoch; return Photos.photo(slot) }

    Image {
        id: img
        anchors.fill: parent
        visible: false
        source: ph.source
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // decode once at the card's size (sizes are fixed per widget size; no animated size here)
        sourceSize: Qt.size(ph.width * Screen.devicePixelRatio, ph.height * Screen.devicePixelRatio)
        retainWhileLoading: true
    }
    Item {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: Tokens.widgetRadius; color: "black" }
    }
    MultiEffect {
        anchors.fill: parent
        visible: img.status === Image.Ready
        source: img
        maskEnabled: true
        maskSource: mask
        saturation: ph.look.dimmed ? -1 : 0
        opacity: ph.look.dimmed ? Tokens.widgetsDimPhotoOpacity : 1
    }
    Column {
        visible: img.status !== Image.Ready && !ph.look.dimmed
        anchors.centerIn: parent
        width: parent.width - 2 * Tokens.widgetsPadding
        spacing: Tokens.widgetsWeatherHourGap
        SFSymbol { anchors.horizontalCenter: parent.horizontalCenter; name: "photo"; pointSize: Tokens.widgetsWeatherHourGlyph
                   color: Tokens.widgetInkSecondary }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Photos.count === 0 ? "Photos in your Pictures folder will appear here." : "Loading\u2026"
            font: Tokens.caption1StyleFont
            color: Tokens.widgetInkSecondary
        }
    }
}
