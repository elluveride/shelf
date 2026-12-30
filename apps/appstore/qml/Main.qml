import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfAppStore

// App Store window (macOS 27 Golden Gate): frameless, edge-to-edge sidebar, scrolling content with large titles.
// Pages: discover | create | work | play | develop | categories | updates | category:<Name> | search | app:<id>.
Window {
    id: win
    width: Tokens.appStoreWindowWidth
    height: Tokens.appStoreWindowHeight
    minimumWidth: Tokens.appStoreMinWidth
    minimumHeight: Tokens.appStoreMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: qsTr("App Store")

    property string page: ""
    property var history: []
    property string sidebarItem: "discover"
    property string query: ""
    property var ahead: []          // left with "back", nearest last
    readonly property bool canGoBack: history.length > 1
    readonly property bool canGoForward: ahead.length > 0
    readonly property var topLevel: ["discover", "create", "work", "play", "develop", "categories", "updates"]

    Binding { target: Tokens; property: "dark"; value: forcedAppearance === "" ? ShellSettings.darkNow : forcedAppearance === "dark" }
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconMode === "dark" || (ShellSettings.iconMode === "auto" && Tokens.dark)
    }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }
    Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }
    Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.solidSurfaces }

    function openPage(p) {
        p = String(p)
        if (p === "" || p === page)
            return
        if (p.startsWith("search:")) {
            query = p.slice(7)
            p = "search"
        }
        ahead = []
        if (topLevel.indexOf(p) >= 0) {
            history = [p]   // sidebar items start a new navigation stack, like the App Store
            sidebarItem = p
            if (query !== "")
                query = ""
        } else {
            history = history.concat([p])
        }
        page = p
    }
    function back() {
        if (history.length < 2)
            return
        const h = history.slice(0, history.length - 1)
        history = h
        ahead = ahead.concat([page === "search" ? "search:" + query : page])
        if (page === "search")
            query = ""
        page = h[h.length - 1]
    }
    function forward() {
        if (!canGoForward)
            return
        const rest = ahead.slice(0, -1)
        openPage(ahead[ahead.length - 1])
        ahead = rest
    }
    function search(text) {
        query = text
        if (text !== "" && page !== "search")
            openPage("search")
        else if (text === "" && page === "search")
            back()
    }

    onPageChanged: {
        const p = page
        let url = "", props = { router: win }
        if (p === "discover") url = "DiscoverPage.qml"
        else if (p === "categories") url = "CategoriesPage.qml"
        else if (p === "updates") url = "UpdatesPage.qml"
        else if (p === "search") url = "SectionPage.qml"
        else if (p.startsWith("app:")) { url = "ProductPage.qml"; props.appId = p.slice(4) }
        else if (p.startsWith("category:")) { url = "SectionPage.qml"; props.sectionId = p.slice(9) }
        else { url = "SectionPage.qml"; props.sectionId = p }
        loader.setSource(Qt.resolvedUrl(url), props)
        if (p === "search" && loader.item)
            loader.item.query = Qt.binding(() => win.query)
    }
    Component.onCompleted: {
        openPage("discover")
        if (initialPage !== "discover")
            openPage(initialPage)
    }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: [StandardKey.Find, "Meta+F"]; onActivated: sidebar.focusSearch() }
    Shortcut { sequences: ["Meta+[", "Alt+Left", StandardKey.Back]; onActivated: win.back() }
    Shortcut { sequences: ["Meta+]", "Alt+Right", StandardKey.Forward]; onActivated: win.forward() }
    Shortcut { sequences: [StandardKey.Refresh, "Meta+R"]; onActivated: { store.refreshInstalled(); store.refreshMetadata(); store.checkSystem(true) } }

    Rectangle {
        id: body
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.appStoreContent

        Sidebar {
            id: sidebar
            window: win
            width: Tokens.appStoreSidebarWidth
            height: parent.height
        }
        Item {
            id: content
            x: sidebar.width
            width: parent.width - x
            height: parent.height
            clip: true
            SwipePages {   // two fingers sideways
                anchors { fill: parent; bottomMargin: Tokens.windowRadius / 2 }
                canGoBack: win.canGoBack
                canGoForward: win.canGoForward
                onBack: win.back()
                onForward: win.forward()
                Loader {
                    id: loader
                    objectName: "pageLoader"
                    anchors.fill: parent
                    asynchronous: false
                }
            }
            Toolbar {
                window: win
                width: parent.width
                scrolled: loader.item ? loader.item.contentY - loader.item.originY : 0
            }
            // errors from the backend (failed install, no network) in a dismissable capsule at the bottom
            Rectangle {
                visible: store.message !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Tokens.appStoreContentMargin / 2
                width: Math.min(parent.width - 2 * Tokens.appStoreContentMargin, msg.implicitWidth + 3 * height / 2)
                height: Tokens.appStoreGetLargeHeight + Tokens.appStoreAppRowGap
                radius: height / 2
                color: Tokens.appStoreCard
                border.width: Tokens.appStoreHairline
                border.color: Tokens.separator
                Text {
                    id: msg
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - parent.height)
                    text: store.message
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                MouseArea { anchors.fill: parent; onClicked: store.clearMessage() }
            }
        }
        QuestionSheet { anchors.fill: parent }
        // hairline outline, like every Golden Gate window
        Rectangle {
            anchors.fill: parent
            radius: Tokens.windowRadius
            color: "transparent"
            border.width: Tokens.appStoreHairline
            border.color: Tokens.windowOutline
        }
        MouseArea {
            anchors.bottom: parent.bottom
            width: parent.width - Tokens.appStoreResizeGrip; height: Tokens.appStoreResizeGrip
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            anchors.right: parent.right
            width: Tokens.appStoreResizeGrip; height: parent.height - Tokens.appStoreResizeGrip
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            anchors.right: parent.right; anchors.bottom: parent.bottom
            width: Tokens.appStoreResizeGrip; height: width
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
        }
    }
}
