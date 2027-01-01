import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfQuickLook

// Quick Look panel (macOS 27 Golden Gate): a floating glass panel. Title bar: close + full-screen discs, the file
// name, Markup / Rotate / Share tools and an "Open with <App>" capsule; below it the preview, inset on three sides.
// Arrow keys move through the list, Space/Esc close, Cmd+Return opens the file in its default app.
Window {
    id: win
    readonly property real panelRadius: Tokens.quicklookRadius
    readonly property real inset: Tokens.quicklookContentInset
    readonly property real barH: Tokens.quicklookTitleBarHeight
    readonly property string kind: quickLook.kind
    // the viewer can't read the file: the panel shrinks to its icon and details, like macOS
    readonly property bool broken: !!preview.item && preview.item.broken === true
    property int rotationSteps: 0   // Rotate tool: quarter turns to the left (images)
    readonly property bool sideways: rotationSteps % 2 !== 0

    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: quickLook.fileName ? quickLook.fileName : qsTr("Quick Look")
    visible: quickLook.visible
    onClosing: (close) => { close.accepted = false; quickLook.hide() }

    Binding { target: Tokens; property: "dark"; value: forcedMode ? forcedMode === "dark" : ShellSettings.darkNow }
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }

    // ---- panel size for the current item (fit to the screen like macOS; images keep their aspect ratio)
    readonly property real maxW: Screen.desktopAvailableWidth * Tokens.quicklookMaxScreenFraction
    readonly property real maxH: Screen.desktopAvailableHeight * Tokens.quicklookMaxScreenFraction
    property size natural: Qt.size(0, 0)   // set by image / video previews once known
    function fit(w, h) {
        const aw = maxW - 2 * inset, ah = maxH - barH - inset
        const s = Math.min(1, aw / w, ah / h)
        return Qt.size(Math.max(Tokens.quicklookMinWidth, Math.round(w * s) + 2 * inset),
                       Math.max(Tokens.quicklookMinHeight, Math.round(h * s) + barH + inset))
    }
    readonly property size wanted: {
        const known = quickLook.imageSize.width > 0 ? quickLook.imageSize : natural
        const n = sideways ? Qt.size(known.height, known.width) : known
        if ((kind === "image" || kind === "video") && n.width > 0 && n.height > 0)
            return fit(n.width, n.height)
        if (broken)
            return Qt.size(Tokens.quicklookGenericWidth, Tokens.quicklookGenericHeight)
        if (kind === "pdf")
            return fit(maxH * 0.773, maxH)   // US Letter aspect, full height
        if (kind === "office" && quickLook.officeState === "sheets" || kind === "office" && quickLook.officeState === "slides")
            return Qt.size(Math.min(maxW, Tokens.quicklookSheetWidth), Math.min(maxH, Tokens.quicklookSheetHeight))
        if (kind === "text" || kind === "markdown" || kind === "office")
            return Qt.size(Math.min(maxW, Tokens.quicklookTextWidth), Math.min(maxH, Tokens.quicklookTextHeight))
        if (kind === "video")
            return Qt.size(Tokens.quicklookMediaWidth, Tokens.quicklookMediaHeight)
        return Qt.size(Tokens.quicklookGenericWidth, Tokens.quicklookGenericHeight)
    }
    // In full screen the compositor says how large: the menu bar may stay above (Settings > Menu Bar)
    Binding { win.width: win.wanted.width; when: win.visibility !== Window.FullScreen; restoreMode: Binding.RestoreNone }
    Binding { win.height: win.wanted.height; when: win.visibility !== Window.FullScreen; restoreMode: Binding.RestoreNone }
    // On a busy machine a size that changes while the window is still being mapped (a video found broken) can lose
    // against the compositor's first configure: ask again
    onWantedChanged: resize.restart()
    Timer {
        id: resize
        interval: 250
        onTriggered: {
            if (win.visibility !== Window.Windowed || (win.width === win.wanted.width && win.height === win.wanted.height))
                return
            win.width = win.wanted.width
            win.height = win.wanted.height
        }
    }

    Connections {
        target: quickLook
        function onCurrentChanged() { win.natural = Qt.size(0, 0); win.rotationSteps = 0 }
        function onVisibleChanged() { if (quickLook.visible) { win.raise(); win.requestActivate() } }
    }

    Shortcut { sequences: ["Left", "Up"]; onActivated: quickLook.previous() }
    Shortcut { sequences: ["Right", "Down"]; onActivated: quickLook.next() }
    Shortcut { sequences: ["Space", "Escape", "Meta+W", "Ctrl+W", "Meta+Y"]; onActivated: quickLook.hide() }
    Shortcut { sequences: ["Meta+Return", "Ctrl+Return", "Meta+Enter", "Ctrl+Enter"]; onActivated: quickLook.openDefault() }
    Shortcut { sequences: ["Meta+Ctrl+F"]; onActivated: win.toggleFullScreen() }
    function toggleFullScreen() { visibility = visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }

    Rectangle {
        id: panel
        anchors.fill: parent
        radius: win.visibility === Window.FullScreen ? 0 : win.panelRadius
        color: Tokens.quicklookPanel
        border.width: 1
        border.color: Tokens.quicklookPanelStroke

        TitleBar {
            id: bar
            width: parent.width
            height: win.barH
            window: win
        }

        Item {
            id: content
            x: win.inset
            y: win.barH
            width: parent.width - 2 * win.inset
            height: parent.height - win.barH - win.inset
            Loader {
                id: preview
                anchors.fill: parent
                // re-created for every item, so a preview never shows the previous file's state
                source: {
                    const k = win.kind
                    const u = quickLook.url   // dependency: reload per item
                    if (!quickLook.visible || !u.toString()) return ""
                    if (k === "image") return "ImagePreview.qml"
                    if (k === "text") return "TextPreview.qml"
                    if (k === "markdown") return "MarkdownPreview.qml"
                    if (k === "office") return "OfficePreview.qml"
                    if (k === "pdf") return quickLook.hasPdf ? "PdfPreview.qml" : quickLook.hasThumbnailer ? "ThumbPreview.qml" : "GenericPreview.qml"
                    if ((k === "video" || k === "audio") && quickLook.hasMultimedia) return "MediaPreview.qml"
                    return "GenericPreview.qml"
                }
                onLoaded: if (item && ("window" in item)) item.window = win
            }
        }
    }
}
