import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Apps (ex-Launchpad, IDEA.md 5.7). Full-screen glass over the desktop, search focused. Default "By Category":
// a Suggestions row (recently used / running), then category tiles showing 3 large icons + a mini-grid of the rest.
// Typing switches to a flat grid of matches; Return opens the first one.
Window {
    id: av
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-apps"
    visible: false

    property string query: ""
    property string openCategory: ""     // a category tile expanded to show all its apps
    // computed when the view opens, not at shell startup
    readonly property var apps: { AppsModel.count; return ShellState.appsOpen ? AppsModel.all() : [] }
    readonly property var categories: {
        const by = {}
        for (const a of apps) (by[a.category] = by[a.category] || []).push(a)
        const order = ["Productivity & Finance", "Creativity", "Social", "Utilities", "Entertainment",
                       "Information & Reading", "Developer Tools", "Education", "Games", "Other"]
        return order.filter((c) => by[c]).map((c) => ({ name: c, apps: by[c] }))
    }
    readonly property var suggestions: {
        const out = []
        for (const wl of WindowTracker.appsByRecency) {
            const a = AppsModel.forAppId(wl)
            if (a.appId) out.push(a)
        }
        for (const a of apps) if (out.length < 7 && !out.some((o) => o.appId === a.appId)) out.push(a)
        return out.slice(0, 7)
    }
    readonly property var results: {
        if (query.trim() === "") return openCategory ? (categories.find((c) => c.name === openCategory) || { apps: [] }).apps : []
        const avail = new Set(apps.map((a) => a.appId))
        return AppsModel.search(query, 40).filter((r) => avail.has(r.appId))
    }

    Component.onCompleted: {
        LayerShell.configure(av, "shelf-apps", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.appsOpen)
    }
    onVisibleChanged: if (visible) { query = ""; openCategory = ""; field.text = ""; field.forceActiveFocus(); appear.restart() }

    function launch(id) { ShellState.appsOpen = false; AppsModel.launch(id) }

    // dim + tint over the compositor blur (the whole surface is glass)
    Rectangle { anchors.fill: parent; color: Tokens.dark ? Qt.rgba(0, 0, 0, 0.38) : Qt.rgba(0.55, 0.5, 0.45, 0.22) }
    MouseArea { anchors.fill: parent; onClicked: av.openCategory ? (av.openCategory = "") : (ShellState.appsOpen = false) }

    Item {
        id: content
        anchors.fill: parent
        ParallelAnimation {
            id: appear
            NumberAnimation { target: content; property: "opacity"; from: 0; to: 1; duration: Tokens.windowOpenDuration; easing.type: Easing.OutCubic }
            NumberAnimation { target: content; property: "scale"; from: 1.04; to: 1; duration: Tokens.windowOpenDuration; easing.type: Easing.OutCubic }
        }

        // search pill
        Rectangle {
            id: pill
            anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: Tokens.menuBarHeight + 36 }
            width: 300; height: 34; radius: 17
            color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.55)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.3)
            SFSymbol {
                id: mag
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                name: "magnifyingglass"; pointSize: 12; color: Tokens.labelSecondary
            }
            TextInput {
                id: field
                anchors { left: mag.right; leftMargin: 8; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                font: Tokens.bodyStyleFont
                color: Tokens.labelPrimary
                clip: true
                onTextChanged: av.query = text
                Text { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: !parent.text; text: "Search"; font: parent.font; color: Tokens.labelSecondary }
                Keys.onEscapePressed: {
                    if (text) text = ""
                    else if (av.openCategory) av.openCategory = ""
                    else ShellState.appsOpen = false
                }
                Keys.onReturnPressed: if (av.results.length) av.launch(av.results[0].appId)
            }
        }

        // ---- By Category
        Flickable {
            id: cats
            visible: av.query === "" && av.openCategory === ""
            anchors { top: pill.bottom; topMargin: 28; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
            width: av.width - 120
            contentHeight: catCol.height + 140
            clip: true
            Column {
                id: catCol
                width: parent.width
                spacing: 26
                Column {   // Suggestions
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    Text { text: "Suggestions"; font: Tokens.title3StyleEmphasizedFont; color: "white"; style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.2) }
                    Row {
                        spacing: 24
                        Repeater {
                            model: av.suggestions
                            AppCell { required property var modelData; app: modelData; size: 64; onActivated: av.launch(modelData.appId) }
                        }
                    }
                }
                Grid {
                    id: catGrid
                    anchors.horizontalCenter: parent.horizontalCenter
                    columns: Math.min(av.categories.length, Math.max(2, Math.floor((av.width - 120) / (Tokens.appsTile + Tokens.appsGap))))
                    spacing: Tokens.appsGap
                    Repeater {
                        model: av.categories
                        CategoryTile {
                            required property var modelData
                            category: modelData
                            onOpenApp: (id) => av.launch(id)
                            onOpenCategory: av.openCategory = modelData.name
                        }
                    }
                }
            }
        }

        // ---- search results / one category expanded
        Text {
            visible: av.openCategory !== "" && av.query === ""
            anchors { horizontalCenter: parent.horizontalCenter; top: pill.bottom; topMargin: 24 }
            text: av.openCategory
            font: Tokens.title2StyleEmphasizedFont
            color: "white"
        }
        GridView {
            id: grid
            visible: av.query !== "" || av.openCategory !== ""
            anchors { top: pill.bottom; topMargin: av.openCategory && !av.query ? 70 : 36; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
            width: Math.min(av.width - 160, 7 * cellWidth)
            cellWidth: 140; cellHeight: 130
            model: av.results
            delegate: AppCell { required property var modelData; app: modelData; size: 80; onActivated: av.launch(modelData.appId) }
            Text {
                anchors.centerIn: parent
                visible: av.query !== "" && av.results.length === 0
                text: "No Results"
                font: Tokens.title2StyleFont
                color: Qt.rgba(1, 1, 1, 0.7)
            }
        }
    }
}
