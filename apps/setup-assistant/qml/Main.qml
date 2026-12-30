import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfSetup

// Setup Assistant (IDEA.md 9.3): the one interactive step of a Shelf install. A big rounded card centred over the
// live desktop, macOS Setup Assistant style: icon, large title, subtitle, the page, page dots bottom-left and
// Back / Continue bottom-right. Every choice is written at once through ShellSettings (the shell's own class, the
// keys System Settings uses), so the desktop behind the card changes live. Get Started swaps the install's
// setup-assistant.pending marker for setup-assistant.done and quits.
Window {
    id: win
    width: Tokens.setupAssistantWindowWidth
    height: Tokens.setupAssistantWindowHeight
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: qsTr("Setup Assistant")

    property bool asksMusic: false   // decided once: the page stays when its question has been answered
    readonly property var pages: [
        { id: "welcome", file: "WelcomePage.qml" },
        { id: "wifi", file: "WifiPage.qml" },
        { id: "appearance", file: "AppearancePage.qml" },
        { id: "accent", file: "AccentPage.qml" },
        { id: "wallpaper", file: "WallpaperPage.qml" },
        { id: "dock", file: "DockPage.qml" },
        ...(asksMusic ? [{ id: "music", file: "MusicPage.qml" }] : []),
        { id: "keyboard", file: "KeyboardPage.qml" },
        { id: "picture", file: "PicturePage.qml" },
        { id: "done", file: "DonePage.qml" }
    ]
    property int index: 0
    // read by main.cpp for the KWin drop shadow's corner
    readonly property real cornerRadius: Tokens.setupAssistantRadius
    readonly property string pageId: pages[index].id
    readonly property var page: loader.item

    // the card follows the shell's appearance live, exactly like System Settings
    Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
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
    Binding {
        target: Tokens; property: "glassOpacity"; when: ShellSettings.glassOpacity >= 0
        value: ShellSettings.glassOpacity
    }

    function go(i) {
        if (i < 0 || i >= pages.length || i === index)
            return
        index = i
    }
    function proceed() {
        if (!page || !page.canContinue)
            return
        if (pageId === "done") {
            SetupAssistant.finish()
            if (MusicSetup.finishHidden())
                win.hide()   // the music app is still being installed
            else
                Qt.quit()
            return
        }
        go(index + 1)
    }
    function back() { go(index - 1) }
    // open at a page (shelf-setup-assistant --page <id>, screenshots)
    function openPage(id) {
        for (let i = 0; i < pages.length; ++i)
            if (pages[i].id === id)
                go(i)
    }
    Component.onCompleted: {
        const first = typeof initialPage !== "undefined" && initialPage ? initialPage : ""
        asksMusic = ShellSettings.musicServiceOpen || first === "music"
        if (first) openPage(first)
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: !(win.activeFocusItem instanceof TextInput)
        onActivated: win.proceed()
    }
    Shortcut { sequences: ["Meta+[", "Alt+Left"]; onActivated: win.back() }

    Rectangle {
        id: card
        anchors.fill: parent
        radius: Tokens.setupAssistantRadius
        color: Tokens.setupAssistantCard
        Behavior on color { MotionColorAnimation { role: "fade" } }

        DragHandler {   // the card moves like a window (it has no title bar)
            target: null
            onActiveChanged: if (active) win.startSystemMove()
        }

        // header: icon, large title, subtitle
        Column {
            id: header
            visible: !!win.page && win.page.headerVisible
            x: Tokens.setupAssistantPadding
            width: parent.width - 2 * Tokens.setupAssistantPadding
            y: Tokens.setupAssistantIconTop
            spacing: 0
            SFSymbol {
                anchors.horizontalCenter: parent.horizontalCenter
                name: win.page ? win.page.symbol : ""
                pointSize: Tokens.setupAssistantIconSize / 1.25
                color: Tokens.accent
            }
            Item { width: 1; height: Tokens.setupAssistantTitleTop - Tokens.setupAssistantIconTop - Tokens.setupAssistantIconSize }
            Text {
                objectName: "pageTitle"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: win.page ? win.page.title : ""
                font: Tokens.largeTitleFont
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.setupAssistantSubtitleGap }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Tokens.setupAssistantSubtitleWidth
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: win.page ? win.page.subtitle : ""
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
                lineHeight: Tokens.bodyStyleLineHeight + 2
                lineHeightMode: Text.FixedHeight
            }
        }

        Loader {
            id: loader
            x: (parent.width - width) / 2
            y: item && !item.headerVisible ? 0 : Tokens.setupAssistantContentTop
            width: item && !item.headerVisible ? parent.width : Tokens.setupAssistantContentWidth
            height: parent.height - y - Tokens.setupAssistantFooterHeight
            source: Qt.resolvedUrl(win.pages[win.index].file)
            onLoaded: fadeIn.restart()
            MotionAnimation { id: fadeIn; target: loader.item; property: "opacity"; from: 0; to: 1; role: "fade"; curve: "easeOut" }
        }

        // footer: page dots, Back, Continue
        Row {
            id: dots
            x: Tokens.setupAssistantPadding
            anchors.verticalCenter: buttons.verticalCenter
            spacing: Tokens.setupAssistantDotGap
            Repeater {
                model: win.pages.length
                Rectangle {
                    required property int index
                    width: Tokens.setupAssistantDot; height: width; radius: width / 2
                    color: index === win.index ? Tokens.labelPrimary : Tokens.labelTertiary
                    opacity: index === win.index ? 0.85 : 0.5
                }
            }
        }
        Row {
            id: buttons
            anchors.right: parent.right
            anchors.rightMargin: Tokens.setupAssistantPadding
            anchors.bottom: parent.bottom
            anchors.bottomMargin: (Tokens.setupAssistantFooterHeight - Tokens.setupAssistantButtonHeight) / 2
            spacing: Tokens.setupAssistantButtonGap
            SetupButton {
                objectName: "backButton"
                visible: win.index > 0 && win.pageId !== "done"
                text: qsTr("Back")
                onClicked: win.back()
            }
            SetupButton {
                objectName: "continueButton"
                primary: true
                enabled: !!win.page && win.page.canContinue
                text: win.page ? win.page.continueText : qsTr("Continue")
                onClicked: win.proceed()
            }
        }

        Rectangle {   // hairline outline, like every Golden Gate window
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 1
            border.color: Tokens.setupAssistantCardOutline
        }
    }
}
