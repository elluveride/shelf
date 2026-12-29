import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfJarvis

// Jarvis app window (IDEA.md 7.3, Siri app position): frameless like System Settings, sidebar with search and the
// Pinned / Recents conversation lists, the open conversation on the right with the composer at the bottom.
// Follows the shell's appearance live (shell.conf via ShellSettings).
Window {
    id: win
    objectName: "jarvisWindow"
    width: Tokens.jarvisAppWindowWidth
    height: Tokens.jarvisAppWindowHeight
    minimumWidth: Tokens.jarvisAppMinWidth
    minimumHeight: Tokens.jarvisAppMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: Agent.title || qsTr("Jarvis")

    Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }
    Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.reduceTransparency || ShellSettings.increaseContrast }

    Connections {
        target: Agent
        // into the Dock, not hidden: a window shown again would stand somewhere else
        function onTakingScreenshot(now) {
            if (now) { win.showMinimized(); return }
            if (win.visibility === Window.Minimized) win.showNormal()
            win.requestActivate()
            composer.focusField()
        }
    }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Meta+N", StandardKey.New]; onActivated: { Agent.newConversation(); composer.focusField() } }
    Shortcut { sequences: [StandardKey.Find, "Meta+F"]; onActivated: sidebar.focusSearch() }
    Shortcut { sequences: ["Meta+.", "Ctrl+."]; onActivated: Agent.cancel() }

    Rectangle {
        id: body
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.jarvisAppContent

        Sidebar {
            id: sidebar
            window: win
            width: Tokens.jarvisAppSidebarWidth
            height: parent.height
        }

        Item {
            id: content
            x: sidebar.width
            width: parent.width - x
            height: parent.height

            // header: title, outside-content badge, pin, new conversation
            Item {
                id: header
                width: parent.width
                height: Tokens.jarvisAppHeaderHeight
                WindowDragArea { anchors.fill: parent; window: win }
                Text {
                    id: titleText
                    objectName: "conversationTitle"
                    x: Tokens.jarvisAppContentMargin
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, parent.width - x - buttons.width - badge.width - 3 * Tokens.jarvisAppContentMargin)
                    elide: Text.ElideRight
                    text: Agent.title || qsTr("New Conversation")
                    font: Tokens.headlineStyleFont
                    color: Tokens.labelPrimary
                }
                Row {
                    id: badge
                    visible: Agent.tainted
                    x: titleText.x + titleText.width + Tokens.jarvisAppNoticeGap * 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Tokens.jarvisAppNoticeGap
                    SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "info.circle"; color: Tokens.labelSecondary; pointSize: Tokens.jarvisAppPinGlyph + 2 }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Includes outside content")
                        font: Tokens.footnoteStyleFont
                        color: Tokens.labelSecondary
                    }
                }
                Row {
                    id: buttons
                    anchors { right: parent.right; rightMargin: Tokens.jarvisAppContentMargin / 2; verticalCenter: parent.verticalCenter }
                    spacing: Tokens.jarvisAppNoticeGap
                    Repeater {
                        model: [{ id: "pin", symbol: "pin.fill", show: Agent.currentId !== "" },
                                { id: "new", symbol: "square.and.pencil", show: true }]
                        Rectangle {
                            required property var modelData
                            objectName: "header-" + modelData.id
                            visible: modelData.show
                            width: Tokens.jarvisAppHeaderButton; height: width; radius: width / 2
                            color: ma.pressed ? Tokens.jarvisAppChip : "transparent"
                            SFSymbol {
                                anchors.centerIn: parent
                                name: parent.modelData.symbol
                                pointSize: Tokens.jarvisAppHeaderGlyph
                                color: parent.modelData.id === "pin" && Agent.pinned ? Tokens.jarvisAppPin : Tokens.labelSecondary
                            }
                            MouseArea {
                                id: ma
                                anchors.fill: parent
                                onClicked: {
                                    if (parent.modelData.id === "pin") Agent.setPinnedFor(Agent.currentId, !Agent.pinned)
                                    else { Agent.newConversation(); composer.focusField() }
                                }
                            }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.separator }
            }

            Transcript {
                id: transcript
                y: header.height
                width: parent.width
                height: composer.y - y
            }

            Composer {
                id: composer
                width: parent.width
                y: parent.height - height
            }
        }

        CalendarSheet { onShownChanged: if (!shown) composer.focusField() }
    }
}
