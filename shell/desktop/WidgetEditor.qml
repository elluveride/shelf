import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// Edit "<Widget>" sheet (macOS widget configuration: Control-click a widget > Edit "Weather"). A glass popover
// beside the widget being configured (WidgetsModel.configuring): Weather = city search (Open-Meteo geocoding,
// the user picks a result; no IP geolocation), Notes = the note's text, World Clock = its cities (remove with the
// minus, add from a search over WorldClock's city list + the IANA time zones; saved live in the widget's config). Full-screen overlay surface so a click
// anywhere outside the panel closes it, like macOS ends widget editing; Escape / Done close it too.
Window {
    id: ed
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-weditor"
    visible: false
    property bool live: true   // OnDemand: complete and allowed to open
    property int uid: -1       // the widget being edited; stays while the popover goes
    readonly property var widget: { WidgetsModel.revision; return uid >= 0 ? WidgetsModel.get(uid) : ({}) }
    readonly property string kind: widget.kind || ""
    readonly property real cardW: widget.size ? W.span(W.cols(widget.size), Tokens.widgetsSmall, Tokens.widgetsGap) : 0
    readonly property real cardH: widget.size ? W.span(W.rows(widget.size), Tokens.widgetsSmall, Tokens.widgetsGap) : 0
    readonly property string kindName: {
        const ks = WidgetsModel.kinds()
        for (let i = 0; i < ks.length; ++i) if (ks[i].kind === kind) return ks[i].name
        return ""
    }

    Component.onCompleted: {
        LayerShell.configure(ed, "shelf-popover-weditor", ["top", "bottom", "left", "right"], -1, "overlay", "ondemand")
        visible = Qt.binding(() => motion.shown)
    }
    PanelMotion {
        id: motion
        popover: true
        window: ed
        target: panel
        open: ed.live && WidgetsModel.configuring >= 0
        keyboard: "ondemand"
        fromFirstFrame: true
        // the middle of the widget's edge: that is where it comes from
        property real tipY: 0
        property bool fromLeft: true
        origin: Qt.point(fromLeft ? 0.01 : panel.width, tipY)
    }
    Connections { target: WidgetsModel; function onConfiguringChanged() { ed.sync() } }
    onLiveChanged: sync()
    function sync() { if (live && WidgetsModel.configuring >= 0 && WidgetsModel.configuring !== uid) uid = WidgetsModel.configuring }
    onVisibleChanged: {
        if (!visible) { uid = -1; search.text = ""; Weather.search(""); citySearch.text = ""; return }
        if (uid === WidgetsModel.configuring) fill()
        else sync()   // -> onUidChanged
    }
    onUidChanged: if (visible && uid >= 0) fill()   // another widget while the popover still went: never the first one's text
    function fill() {
        place()
        search.text = ""; citySearch.text = ""
        noteEdit.text = WidgetsModel.config(uid, "text") || ""
        if (kind === "notes") noteEdit.forceActiveFocus()
        else if (kind === "worldclock") citySearch.forceActiveFocus()
        else search.forceActiveFocus()
        Qt.callLater(syncShape)
    }

    // beside the widget: right of it when there's room, else left; top-aligned, kept on screen
    function place() {
        let at = WidgetsModel.configureAt
        if (at.x < 0 && widget.place === "desktop")   // no position given (harness): the widget's grid cell
            at = Qt.point(Tokens.widgetsMargin + widget.col * (Tokens.widgetsSmall + Tokens.widgetsGap),
                          Tokens.menuBarHeight + Tokens.widgetsTop + widget.row * (Tokens.widgetsSmall + Tokens.widgetsGap))
        const right = at.x + cardW + Tokens.widgetsEditorGap
        motion.fromLeft = right + panel.width <= width - Tokens.widgetsMargin
        panel.x = right + panel.width <= width - Tokens.widgetsMargin ? right
                : Math.max(Tokens.widgetsMargin, at.x - Tokens.widgetsEditorGap - panel.width)
        panel.y = Math.max(Tokens.menuBarHeight + Tokens.widgetsTop, Math.min(at.y, height - panel.height - Tokens.widgetsBottomReserve))
        motion.tipY = Math.max(0.01, Math.min(panel.height, at.y + cardH / 2 - panel.y))
    }
    function syncShape() {
        LayerShell.setBlurRects(ed, [Qt.rect(panel.x, panel.y, panel.width, panel.height)])
    }
    function done() {
        if (kind === "notes") WidgetsModel.setConfig(uid, "text", noteEdit.text.trim() ? noteEdit.text : "")
        WidgetsModel.endConfigure()
    }
    // World Clock: the widget's cities (its config, else the defaults)
    readonly property var worldCities: { WidgetsModel.revision; return kind === "worldclock" ? WorldClock.citiesFrom(widget.config ? widget.config.cities : undefined) : [] }
    function setCities(list) { WidgetsModel.setConfig(uid, "cities", list.map((c) => ({ name: c.name, zone: c.zone }))) }
    function addCity(c) {
        if (worldCities.length >= WorldClock.maxCities) return
        setCities(worldCities.concat([c]))
        citySearch.text = ""
    }
    function removeCity(i) {
        if (worldCities.length <= 1) return   // a World Clock always shows a city
        setCities(worldCities.filter((c, j) => j !== i))
    }
    function choose(place) {
        Weather.setLocation(place)
        done()
    }

    MouseArea {   // outside the panel: done (macOS ends editing on an outside click)
        anchors.fill: parent
        onPressed: ed.done()
    }

    Item {
        id: panel
        width: Tokens.widgetsEditorWidth
        height: Tokens.widgetsEditorHeight
        Keys.onEscapePressed: ed.done()

        Capsule { anchors.fill: parent; radius: Tokens.widgetsEditorRadius }
        MouseArea { anchors.fill: parent }   // swallow clicks on the glass

        Text {
            id: title
            x: Tokens.widgetsEditorPad; y: Tokens.widgetsEditorPad
            text: ed.kindName
            font: Tokens.title3StyleEmphasizedFont
            color: Tokens.labelPrimary
        }

        // ---- Weather: location search
        Item {
            id: weatherPane
            visible: ed.kind === "weather"
            anchors { top: title.bottom; topMargin: Tokens.widgetsEditorPad / 2; left: parent.left; right: parent.right
                      bottom: footer.top; leftMargin: Tokens.widgetsEditorPad; rightMargin: Tokens.widgetsEditorPad }
            Text {
                id: locLabel
                text: Weather.hasLocation ? "Location: " + Weather.city + (Weather.region ? ", " + Weather.region : "")
                                          : "Choose a city for the forecast."
                width: parent.width
                elide: Text.ElideRight
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
            }
            Rectangle {
                id: field
                anchors { top: locLabel.bottom; topMargin: Tokens.widgetsEditorPad / 2 }
                width: parent.width; height: Tokens.widgetsEditorField; radius: height / 2
                color: Tokens.widgetEditorField
                border.width: search.activeFocus ? 2 : 1
                border.color: search.activeFocus ? Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, 0.55) : Tokens.separator
                SFSymbol {
                    id: lens
                    anchors { left: parent.left; leftMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                    name: "magnifyingglass"; pointSize: Tokens.widgetsWeatherGlyph * 0.85; color: Tokens.labelSecondary
                }
                TextInput {
                    id: search
                    anchors { left: lens.right; leftMargin: Tokens.widgetsEditorPad / 4; right: parent.right
                              rightMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                    clip: true
                    onTextChanged: debounce.restart()
                    Keys.onEscapePressed: if (text) text = ""; else ed.done()
                    Keys.onReturnPressed: if (Weather.results.length) ed.choose(Weather.results[0])
                    Keys.onEnterPressed: if (Weather.results.length) ed.choose(Weather.results[0])
                    Text { visible: !parent.text; text: "Search for a city or ZIP code"; font: parent.font; color: Tokens.labelSecondary }
                }
                Timer { id: debounce; interval: Tokens.popoverDuration * 2; onTriggered: Weather.search(search.text) }
            }
            ListView {
                id: list
                Scroller { of: list }
                anchors { top: field.bottom; topMargin: Tokens.widgetsEditorPad / 2; bottom: parent.bottom }
                width: parent.width
                clip: true
                model: Weather.results
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width; height: Tokens.widgetsEditorRow
                    radius: Tokens.widgetsRowSelectionRadius
                    color: hover.hovered ? Tokens.widgetEditorRowHover : "transparent"
                    Column {
                        anchors { left: parent.left; leftMargin: Tokens.widgetsEditorPad / 2; right: parent.right
                                  rightMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.name
                               font: Tokens.bodyStyleEmphasizedFont; color: Tokens.labelPrimary }
                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.region
                               font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
                    }
                    HoverHandler { id: hover }
                    TapHandler { onTapped: ed.choose(modelData) }
                }
                Text {
                    anchors.centerIn: parent
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: list.count === 0
                    text: Weather.searching ? "Searching\u2026" : Weather.searchError !== "" ? Weather.searchError
                        : search.text.trim().length >= 2 && !debounce.running ? "No Results"
                        : "Weather data from Open-Meteo.com"
                    font: Tokens.subheadlineStyleFont
                    color: Tokens.labelSecondary
                }
            }
        }

        // ---- Notes: the text
        Rectangle {
            visible: ed.kind === "notes"
            anchors { top: title.bottom; topMargin: Tokens.widgetsEditorPad / 2; left: parent.left; right: parent.right
                      bottom: footer.top; leftMargin: Tokens.widgetsEditorPad; rightMargin: Tokens.widgetsEditorPad }
            radius: Tokens.widgetsRowSelectionRadius
            color: Tokens.widgetEditorField
            border.width: 1; border.color: Tokens.separator
            Flickable {
                id: noteFlick
                Scroller { of: noteFlick }
                anchors { fill: parent; margins: Tokens.widgetsEditorPad / 2 }
                clip: true
                contentHeight: noteEdit.contentHeight
                boundsBehavior: Flickable.StopAtBounds
                TextEdit {
                    id: noteEdit
                    width: noteFlick.width
                    wrapMode: TextEdit.Wrap
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                    selectByMouse: true
                    Keys.onEscapePressed: ed.done()
                    onCursorRectangleChanged: {
                        if (cursorRectangle.y < noteFlick.contentY) noteFlick.contentY = cursorRectangle.y
                        else if (cursorRectangle.y + cursorRectangle.height > noteFlick.contentY + noteFlick.height)
                            noteFlick.contentY = cursorRectangle.y + cursorRectangle.height - noteFlick.height
                    }
                    Text { visible: !parent.text; text: "The first line becomes the title."; font: parent.font; color: Tokens.labelSecondary }
                }
            }
        }

        // ---- World Clock: cities
        Item {
            id: worldPane
            visible: ed.kind === "worldclock"
            anchors { top: title.bottom; topMargin: Tokens.widgetsEditorPad / 2; left: parent.left; right: parent.right
                      bottom: footer.top; leftMargin: Tokens.widgetsEditorPad; rightMargin: Tokens.widgetsEditorPad }
            Rectangle {
                id: cityField
                width: parent.width; height: Tokens.widgetsEditorField; radius: height / 2
                color: Tokens.widgetEditorField
                border.width: citySearch.activeFocus ? 2 : 1
                border.color: citySearch.activeFocus ? Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, 0.55) : Tokens.separator
                SFSymbol {
                    id: cityLens
                    anchors { left: parent.left; leftMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                    name: "magnifyingglass"; pointSize: Tokens.widgetsWeatherGlyph * 0.85; color: Tokens.labelSecondary
                }
                TextInput {
                    id: citySearch
                    anchors { left: cityLens.right; leftMargin: Tokens.widgetsEditorPad / 4; right: parent.right
                              rightMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                    clip: true
                    enabled: ed.worldCities.length < WorldClock.maxCities
                    Keys.onEscapePressed: if (text) text = ""; else ed.done()
                    Keys.onReturnPressed: if (cityList.model.length) ed.addCity(cityList.model[0])
                    Keys.onEnterPressed: if (cityList.model.length) ed.addCity(cityList.model[0])
                    Text {
                        visible: !parent.text
                        text: ed.worldCities.length < WorldClock.maxCities ? "Add a city" : "Remove a city to add another"
                        font: parent.font; color: Tokens.labelSecondary
                    }
                }
            }
            ListView {   // search results while typing, else the widget's cities
                id: cityList
                Scroller { of: cityList }
                anchors { top: cityField.bottom; topMargin: Tokens.widgetsEditorPad / 2; bottom: parent.bottom }
                width: parent.width
                clip: true
                readonly property bool searching: citySearch.text.trim() !== ""
                model: searching ? WorldClock.search(citySearch.text) : ed.worldCities
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: cityRow
                    required property var modelData
                    required property int index
                    width: ListView.view.width; height: Tokens.widgetsEditorRow
                    radius: Tokens.widgetsRowSelectionRadius
                    color: cityHover.hovered && cityList.searching ? Tokens.widgetEditorRowHover : "transparent"
                    readonly property var info: WorldClock.info(modelData.zone)
                    Column {
                        anchors { left: parent.left; leftMargin: Tokens.widgetsEditorPad / 2; right: cityAction.left
                                  rightMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                        Text { width: parent.width; elide: Text.ElideRight; text: cityRow.modelData.name
                               font: Tokens.bodyStyleEmphasizedFont; color: Tokens.labelPrimary }
                        Text { width: parent.width; elide: Text.ElideRight
                               text: (cityList.searching ? cityRow.modelData.region + " \u00b7 " : "")
                                     + cityRow.info.day + ", " + cityRow.info.offset
                               font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
                    }
                    Rectangle {   // remove (−) on a city row; add (+) on a search result
                        id: cityAction
                        anchors { right: parent.right; rightMargin: Tokens.widgetsEditorPad / 2; verticalCenter: parent.verticalCenter }
                        visible: cityList.searching || ed.worldCities.length > 1
                        width: Tokens.widgetsBadge; height: width; radius: width / 2
                        color: cityList.searching ? Tokens.accent : Tokens.widgetBadge
                        border.width: cityList.searching ? 0 : 1
                        border.color: Tokens.widgetBadgeRim
                        SFSymbol { anchors.centerIn: parent; visible: cityList.searching; name: "plus"
                                   pointSize: Tokens.widgetsBadge * 0.5; color: Tokens.widgetDimInk }
                        Rectangle {   // the minus, drawn like RemoveBadge's
                            anchors.centerIn: parent; visible: !cityList.searching
                            width: Tokens.widgetsMinusWidth; height: Tokens.widgetsMinusHeight; radius: height / 2
                            color: Tokens.widgetBadgeInk
                        }
                        TapHandler { onTapped: cityList.searching ? ed.addCity(cityRow.modelData) : ed.removeCity(cityRow.index) }
                    }
                    HoverHandler { id: cityHover }
                    TapHandler { enabled: cityList.searching; onTapped: ed.addCity(cityRow.modelData) }
                }
                Text {
                    anchors.centerIn: parent
                    visible: cityList.count === 0 && cityList.searching
                    text: "No Results"
                    font: Tokens.subheadlineStyleFont
                    color: Tokens.labelSecondary
                }
            }
        }

        // ---- footer
        Item {
            id: footer
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Tokens.widgetsFooterHeight
            Text {
                visible: ed.kind === "weather" && Weather.hasLocation
                anchors { left: parent.left; leftMargin: Tokens.widgetsEditorPad; verticalCenter: parent.verticalCenter }
                text: "Remove Location"
                font: Tokens.bodyStyleFont
                color: clearTap.pressed ? Qt.darker(Tokens.accent, 1.2) : Tokens.accent
                TapHandler { id: clearTap; onTapped: Weather.clearLocation() }
            }
            Rectangle {
                anchors { right: parent.right; rightMargin: Tokens.widgetsEditorPad; verticalCenter: parent.verticalCenter }
                width: Tokens.widgetsDoneWidth; height: Tokens.widgetsDoneHeight; radius: height / 2
                color: doneTap.pressed ? Qt.darker(Tokens.accent, 1.15) : Tokens.accent
                Text { anchors.centerIn: parent; text: "Done"; font: Tokens.bodyStyleEmphasizedFont; color: Tokens.widgetDimInk }
                TapHandler { id: doneTap; onTapped: ed.done() }
            }
        }
    }
}
