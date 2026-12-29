import QtQuick
import ShelfKit

// The one card of the Jarvis app and of Spotlight's answer card (shell/CMakeLists.txt compiles this very file). A rich card under Jarvis' answer (agent/shelf_agent/tools.py, "card"): the weather, a switch for what was turned on or off, and lists of
// files, notes, windows and reminders whose rows can be clicked, and of events, which only say what is on. Whoever shows it hands `used` to the daemon (UseCard), which only does what the
// card lists and answers with the card as it is now. Everything a card shows is text from outside: always plain text, never markup.
Rectangle {
    id: card
    property var item: ({})
    readonly property string kind: item.kind || ""
    readonly property var info: item.data || ({})
    readonly property bool leaves: kind === "files" || kind === "notes" || kind === "windows"   // a click goes on in another window
    signal used(string action)

    // Spotlight's glass is dark in both appearances: white ink there
    property bool onGlass: false
    readonly property color ink: onGlass ? "white" : Tokens.labelPrimary
    readonly property color ink2: onGlass ? Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha) : Tokens.labelSecondary
    readonly property color hoverFill: onGlass ? Qt.rgba(1, 1, 1, Tokens.jarvisCardButtonAlpha) : Tokens.jarvisAppChip

    objectName: "card-" + kind
    width: Math.min(parent ? parent.width : Tokens.jarvisAppRichCardWidth, Tokens.jarvisAppRichCardWidth)
    implicitHeight: body.item ? body.item.implicitHeight + 2 * (kind === "weather" || kind === "setting" ? Tokens.jarvisAppRichCardPadding : Tokens.jarvisAppRichCardPadding / 2) : 0
    radius: Tokens.jarvisAppRichCardRadius
    color: onGlass ? Tokens.jarvisSheetFill : Tokens.jarvisAppComposer
    gradient: kind === "weather" ? sky : null
    border.width: kind === "weather" ? 0 : 1
    border.color: onGlass ? Tokens.jarvisCodeStroke : Tokens.jarvisAppComposerStroke
    WeatherSky { id: sky; sky: card.kind === "weather" && card.info.current ? card.info.current.sky : "clear" }

    Loader {
        id: body
        x: Tokens.jarvisAppRichCardPadding
        width: parent.width - 2 * x
        anchors.verticalCenter: parent.verticalCenter
        sourceComponent: card.kind === "weather" ? weather : card.kind === "setting" ? setting
                         : ["files", "notes", "windows", "reminders", "events"].includes(card.kind) ? rows : null
    }

    Component {
        id: weather
        Column {
            id: wx
            readonly property var now: card.info.current || ({})
            spacing: Tokens.jarvisAppRichCardGap
            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Weather in %1: %2 degrees, %3").arg(card.info.city || "").arg(now.temp).arg(now.condition || "")
            Item {
                width: parent.width
                height: left.height
                Column {
                    id: left
                    width: parent.width * 0.6
                    Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: card.info.city || ""; font: Tokens.widgetCityFont; color: Tokens.widgetDimInk }
                    Text { objectName: "cardTemp"; text: wx.now.temp + "\u00b0"; font: Tokens.widgetTempFont; color: Tokens.widgetDimInk }
                }
                WeatherGlyph { id: glyph; anchors.right: parent.right; name: wx.now.symbol || ""; color: Tokens.widgetDimInk }
                Column {
                    anchors { right: parent.right; bottom: left.bottom }
                    Text { anchors.right: parent.right; text: card.info.stale ? qsTr("Not up to date") : wx.now.condition || ""; textFormat: Text.PlainText; font: Tokens.widgetCaptionFont; color: Tokens.widgetDimInk }
                    Text { anchors.right: parent.right; text: "H:" + wx.now.high + "\u00b0 L:" + wx.now.low + "\u00b0"; font: Tokens.widgetCaptionFont; color: Tokens.widgetDimInk }
                }
            }
            Row {
                id: hours
                readonly property var list: card.info.hourly || []
                visible: list.length > 0
                Repeater {
                    model: hours.list
                    Column {
                        required property var modelData
                        width: wx.width / hours.list.length
                        spacing: Tokens.widgetsWeatherHourGap
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.label; textFormat: Text.PlainText; font: Tokens.widgetHourFont; color: Tokens.widgetDimInk }
                        WeatherGlyph { anchors.horizontalCenter: parent.horizontalCenter; name: modelData.symbol; pointSize: Tokens.widgetsWeatherHourGlyph; color: Tokens.widgetDimInk }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.temp + "\u00b0"; font: Tokens.widgetCaptionFont; color: Tokens.widgetDimInk }
                    }
                }
            }
        }
    }

    Component {
        id: setting
        Item {
            implicitHeight: Tokens.jarvisAppRichCardIcon
            SFSymbol {
                id: mark
                anchors.verticalCenter: parent.verticalCenter
                name: card.info.setting === "wifi" ? "wifi" : card.info.setting === "bluetooth" ? "bluetooth" : "circle.lefthalf.filled"
                color: card.ink
                pointSize: Tokens.jarvisAppRichCardCheck
            }
            Text {
                x: Tokens.jarvisAppRichCardIcon + Tokens.jarvisAppRichCardGap
                anchors.verticalCenter: parent.verticalCenter
                text: card.info.label || ""
                textFormat: Text.PlainText
                font: Tokens.bodyStyleFont
                color: card.ink
            }
            Switch {
                objectName: "cardSwitch"
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                checked: !!card.info.on
                offColor: card.onGlass ? Qt.rgba(1, 1, 1, Tokens.jarvisCardButtonHoverAlpha) : Tokens.settingsControl
                Accessible.role: Accessible.CheckBox
                Accessible.name: card.info.label || ""
                Accessible.checked: checked
                onToggled: (on) => card.used(on ? "on" : "off")
            }
        }
    }

    Component {
        id: rows
        Column {
            id: list
            readonly property var entries: card.info[card.kind] || []
            Repeater {
                model: list.entries.length   // the rows stay, and keep the keyboard, when the card changes
                Item {
                    id: row
                    required property int index
                    readonly property var modelData: list.entries[index] || ({})
                    readonly property bool reminder: card.kind === "reminders"
                    readonly property bool still: card.kind === "events"   // nothing to click
                    readonly property string head: {
                        switch (card.kind) {
                        case "files": return String(modelData.path).split("/").pop()
                        case "reminders": return modelData.text || ""
                        case "events": return modelData.title || ""
                        case "notes": return modelData.name || ""
                        default: return modelData.app || ""
                        }
                    }
                    readonly property string line: {
                        switch (card.kind) {
                        case "files": return String(modelData.path).split("/").slice(0, -1).join("/") || "/"
                        case "reminders": case "notes": return modelData.when || ""
                        case "events": return modelData.when + (modelData.repeats ? ", " + modelData.repeats : "") + (modelData.place ? " \u00b7 " + modelData.place : "")
                        default: return modelData.title || (modelData.minimized ? qsTr("Minimized") : "")
                        }
                    }
                    objectName: "cardRow-" + index
                    width: list.width
                    height: Tokens.jarvisAppRichCardRow
                    activeFocusOnTab: !still
                    Keys.onSpacePressed: act()
                    Keys.onReturnPressed: act()
                    Accessible.role: reminder ? Accessible.CheckBox : still ? Accessible.StaticText : Accessible.Button
                    Accessible.name: head
                    Accessible.description: line
                    Accessible.checked: reminder && !!modelData.done
                    Accessible.onPressAction: act()
                    function act() {
                        if (still) return
                        card.used(card.kind === "files" || card.kind === "notes" ? "open:" + modelData.path : reminder ? (modelData.done ? "open:" : "done:") + modelData.id : "front:" + modelData.id)
                    }
                    Rectangle {
                        anchors { fill: parent; leftMargin: -Tokens.jarvisAppRichCardPadding / 2; rightMargin: anchors.leftMargin }
                        radius: Tokens.jarvisAppRowRadius
                        color: !row.still && (tap.pressed || hover.hovered) ? card.hoverFill : "transparent"
                        FocusRing { target: row; targetRadius: parent.radius }
                    }
                    Item {
                        id: face
                        anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.jarvisAppRichCardIcon; height: width
                        SFSymbol {
                            visible: card.kind !== "windows"
                            anchors.centerIn: parent
                            name: row.still ? "calendar" : card.kind === "notes" ? "note.text" : !row.reminder ? (row.modelData.folder ? "folder" : "doc") : row.modelData.done ? "checkmark.circle.fill" : "circle"
                            color: row.reminder && row.modelData.done ? Tokens.accent : card.ink2
                            pointSize: Tokens.jarvisAppRichCardCheck
                        }
                        AppIcon { visible: card.kind === "windows"; anchors.fill: parent; size: parent.width; name: visible ? row.modelData.appId || "" : "" }
                    }
                    Column {
                        anchors { left: face.right; leftMargin: Tokens.jarvisAppRichCardGap; right: parent.right; verticalCenter: parent.verticalCenter }
                        Text {
                            width: parent.width; elide: Text.ElideRight; maximumLineCount: 1
                            text: row.head; textFormat: Text.PlainText
                            font.family: Tokens.bodyStyleFont.family; font.pixelSize: Tokens.bodyStyleFont.pixelSize; font.strikeout: row.reminder && !!row.modelData.done
                            color: row.reminder && row.modelData.done ? card.ink2 : card.ink
                        }
                        Text {
                            width: parent.width; elide: card.kind === "files" ? Text.ElideMiddle : Text.ElideRight; maximumLineCount: 1
                            visible: text !== ""
                            text: row.line; textFormat: Text.PlainText
                            font: Tokens.subheadlineStyleFont
                            color: row.reminder && row.modelData.late && !row.modelData.done ? Tokens.jarvisDanger : card.ink2
                        }
                    }
                    HoverHandler { id: hover }
                    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: row.act() }
                }
            }
            Text {
                visible: (card.info.more || 0) > 0
                height: Tokens.jarvisAppChipHeight
                verticalAlignment: Text.AlignVCenter
                text: qsTr("%1 more").arg(card.info.more || 0)
                font: Tokens.subheadlineStyleFont
                color: card.ink2
            }
        }
    }
}
