import QtQuick
import ShelfKit
import ShelfSettings

// Spotlight (Golden Gate): intro card, keyboard shortcut, which kinds of results Shelf's Spotlight shows (live
// ShellSettings.spotlightDisabled), and KDE's Baloo file index (balooctl6) that file search in Finder uses.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: SpotlightIndex.refresh()

    HeroCard {
        symbol: "magnifyingglass"; tint: "grey"; title: qsTr("Spotlight")
        text: qsTr("Spotlight helps you quickly find apps, do calculations and ask Jarvis from anywhere on your computer.")
    }
    Group {
        SettingRow {
            label: qsTr("Keyboard shortcut")
            detail: qsTr("Press it anywhere to search, calculate or ask Jarvis.")
            Text { text: SpotlightIndex.shortcut; font: Tokens.symbolFont; color: Tokens.labelSecondary }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Results from Apps")
            detail: qsTr("Choose which kinds of results appear in Spotlight.")
        }
        Repeater {
            model: [
                { id: "apps", label: qsTr("Applications"), icon: "app.store", tint: "blue" },
                { id: "calculator", label: qsTr("Calculator & Conversions"), icon: "calculator", tint: "grey" },
                { id: "definition", label: qsTr("Definition"), icon: "book.fill", tint: "red" },
                { id: "files", label: qsTr("Documents & Folders"), icon: "folder", tint: "blue" },
                { id: "settings", label: qsTr("System Settings"), icon: "gearshape", tint: "grey" },
                { id: "actions", label: qsTr("Actions"), icon: "square.stack.3d.up", tint: "indigo" },
                { id: "clipboard", label: qsTr("Clipboard"), icon: "doc.on.clipboard", tint: "grey" },
                { id: "web", label: qsTr("Search the Web"), icon: "globe", tint: "blue" },
                { id: "jarvis", label: qsTr("Ask Jarvis"), icon: "jarvis", tint: "indigo" }
            ]
            SettingRow {
                id: result
                required property var modelData
                label: modelData.label; icon: modelData.icon; iconColor: modelData.tint
                Switch {
                    checked: !ShellSettings.spotlightDisabled.includes(result.modelData.id)
                    onToggled: (v) => ShellSettings.setSpotlightResultsShown(result.modelData.id, v)
                }
            }
        }
    }
    SectionHeader { text: qsTr("File Indexing") }
    Group {
        SettingRow {
            label: qsTr("Index files for search")
            detail: {
                switch (SpotlightIndex.state) {
                case "running": return SpotlightIndex.summary || qsTr("Baloo is indexing your files.")
                case "stopped": return qsTr("Indexing is on, but the Baloo indexer isn't running right now.")
                case "disabled": return qsTr("File contents and names aren't indexed. Finder search scans folders instead.")
                case "unavailable": return qsTr("Baloo (balooctl6) isn't installed.")
                case "checking": return qsTr("Checking…")
                }
                return qsTr("balooctl6 didn't answer.")
            }
            enabled: SpotlightIndex.state !== "unavailable" && !SpotlightIndex.busy
            Switch {
                checked: SpotlightIndex.state === "running" || SpotlightIndex.state === "stopped"
                onToggled: (v) => SpotlightIndex.setIndexingEnabled(v)
            }
        }
    }
}
