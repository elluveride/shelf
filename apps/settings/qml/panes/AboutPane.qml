import QtQuick
import ShelfKit
import ShelfSettings

// General > About: real facts from /etc/os-release, uname, /proc, DMI and lspci (read-only).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property var disk: SystemInfo.storage("/")
    readonly property var record: UsageRecord.summary
    readonly property bool recorded: record.streak !== undefined
    Component.onCompleted: UsageRecord.refresh()
    function hours(s) { return s < 5400 ? qsTr("%1 minutes").arg(Math.round(s / 60)) : qsTr("%1 hours").arg(Math.round(s / 3600)) }

    Group {
        Column {
            width: parent.width
            topPadding: 22; bottomPadding: 18; spacing: 4
            PaneIcon { anchors.horizontalCenter: parent.horizontalCenter; size: 64; symbol: "desktopcomputer"; tint: "grey" }
            Item { width: 1; height: 6 }
            Text {
                x: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: SystemInfo.model !== "" ? SystemInfo.model : SystemInfo.hostName
                font: Tokens.title1StyleEmphasizedFont; color: Tokens.labelPrimary
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: SystemInfo.osName + (SystemInfo.osVersion !== "" ? " " + SystemInfo.osVersion : "")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }
    Group {
        SettingRow { label: qsTr("Name"); Text { text: SystemInfo.hostName; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { visible: SystemInfo.model !== ""; label: qsTr("Model"); Text { text: SystemInfo.model; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Processor"); Text { text: SystemInfo.cpu; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { visible: SystemInfo.graphics !== ""; label: qsTr("Graphics"); Text { text: SystemInfo.graphics; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Memory"); Text { text: SystemInfo.memory; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { visible: SystemInfo.serial !== ""; label: qsTr("Serial number"); Text { text: SystemInfo.serial; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Operating system"); Text { text: SystemInfo.osName + (SystemInfo.osVersion !== "" ? " " + SystemInfo.osVersion : ""); font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Kernel"); Text { text: SystemInfo.kernel + " (" + SystemInfo.architecture + ")"; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Desktop"); Text { text: "Shelf " + SystemInfo.shelfVersion; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
    }
    SectionHeader { visible: UsageRecord.available; text: qsTr("Reliability") }
    Group {
        visible: UsageRecord.available
        SettingRow {
            label: qsTr("Days in a row without a crash")
            detail: pane.recorded ? qsTr("Read from this computer\u2019s own journal. Nothing is sent anywhere.") : ""
            Text {
                text: pane.recorded ? qsTr("%1 of %2").arg(pane.record.streak).arg(pane.record.goal)
                    : UsageRecord.failed ? qsTr("The journal couldn\u2019t be read") : qsTr("Reading the journal\u2026")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
        SettingRow {
            visible: pane.recorded
            label: qsTr("Shelf used")
            Text { text: pane.recorded ? qsTr("%1 days, %2").arg(pane.record.daysUsed).arg(pane.hours(pane.record.seconds)) : ""; font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
        SettingRow {
            visible: pane.recorded
            label: qsTr("Last crash")
            Text {
                readonly property var last: pane.recorded && pane.record.crashes.length ? pane.record.crashes[0] : null
                text: last ? qsTr("%1, %2").arg(last.name).arg(Qt.formatDateTime(new Date(last.time * 1000), Qt.locale().dateTimeFormat(Locale.ShortFormat))) : qsTr("None")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
        SettingRow {
            visible: pane.recorded && pane.record.wentOff.length > 0
            label: qsTr("Went off without shutting down")
            detail: qsTr("A freeze, or the power: the journal can\u2019t tell. Not counted as a crash.")
            Text { text: pane.recorded ? pane.record.wentOff.length : ""; font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
        SettingRow {
            objectName: "lastSleep"
            visible: SleepRecord.available
            label: qsTr("Last sleep")
            detail: SleepRecord.detail
            Text {
                text: SleepRecord.result !== "" ? SleepRecord.result : qsTr("Reading the journal\u2026")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
        SettingRow {
            visible: SleepRecord.available && SleepRecord.advice !== ""
            label: qsTr("A refused sleep can hang")
            detail: SleepRecord.advice
        }
    }
    SectionHeader { text: qsTr("Displays") }
    Group {
        Repeater {
            model: Qt.application.screens
            SettingRow {
                required property var modelData
                label: modelData.manufacturer !== "" || modelData.model !== "" ? (modelData.manufacturer + " " + modelData.model).trim() : modelData.name
                Text { text: modelData.width * modelData.devicePixelRatio + " × " + modelData.height * modelData.devicePixelRatio; font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    SectionHeader { text: qsTr("Storage") }
    Group {
        SettingRow {
            label: pane.disk.name || qsTr("System")
            Text { text: qsTr("%1 available of %2").arg(pane.disk.available).arg(pane.disk.total); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
        SettingRow {
            label: qsTr("Storage Settings…")
            labelColor: Tokens.accent
            clickable: true
            onClicked: pane.navigate("general/storage")
        }
    }
}
