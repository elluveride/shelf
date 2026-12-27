import QtQuick
import ShelfKit
import ShelfSettings

Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    function minutes(m) {
        if (m === 0) return qsTr("Never")
        if (m < 60) return m === 1 ? qsTr("For 1 minute") : qsTr("For %1 minutes").arg(m)
        return m === 60 ? qsTr("For 1 hour") : qsTr("For %1 hours").arg(m / 60)
    }
    function grace(s) {
        if (s < 0) return qsTr("Never")
        if (s === 0) return qsTr("Immediately")
        if (s < 60) return s === 1 ? qsTr("After 1 second") : qsTr("After %1 seconds").arg(s)
        if (s < 3600) return s === 60 ? qsTr("After 1 minute") : qsTr("After %1 minutes").arg(Math.round(s / 60))
        return s === 3600 ? qsTr("After 1 hour") : qsTr("After %1 hours").arg(Math.round(s / 3600))
    }
    function options(list, fmt, current) {
        const out = list.map((v) => ({ value: v, text: fmt(v) }))
        if (!list.includes(current)) out.push({ value: current, text: fmt(current) })   // set in KDE's own settings
        return out
    }

    // KDE's idle chain (Power backend): kscreenlocker locks after the idle time (the screen saver plays on the lock
    // screen, docs/screen-saver.md), PowerDevil turns the display off, and the lock's grace period decides when a password is needed.
    Group {
        SettingRow {
            label: qsTr("Start Screen Saver when inactive")
            detail: ShellSettings.screenSaverEnabled ? qsTr("The wallpaper plays on the lock screen.") : qsTr("The screen saver is off: Shelf shows the lock screen.")
            PopupButton {
                options: pane.options(Power.screenSaverOptions, pane.minutes, Power.screenSaverMinutes)
                value: Power.screenSaverMinutes
                onActivated: (v) => Power.setScreenSaverMinutes(v)
            }
        }
        SettingRow {
            label: qsTr("Turn display off when inactive")
            PopupButton {
                options: pane.options(Power.displayOffOptions, pane.minutes, Power.displayOffMinutes)
                value: Power.displayOffMinutes
                onActivated: (v) => Power.setDisplayOffMinutes(v)
            }
        }
        SettingRow {
            label: qsTr("Require password after screen saver begins or display is turned off")
            wrapLabel: true
            PopupButton {
                options: pane.options(Power.passwordOptions, pane.grace, Power.passwordGraceSeconds)
                value: Power.passwordGraceSeconds
                onActivated: (v) => Power.setPasswordGraceSeconds(v)
            }
        }
    }

    SectionHeader { text: qsTr("Lock Screen") }
    Group {
        SettingRow {
            label: qsTr("Show message when locked")
            detail: qsTr("Show a short message to people trying to log in while this computer is locked.")
            Switch {
                checked: ShellSettings.lockScreenMessageEnabled
                onToggled: (value) => ShellSettings.lockScreenMessageEnabled = value
            }
        }
        SettingRow {
            label: qsTr("Message")
            enabled: ShellSettings.lockScreenMessageEnabled
            Item {
                width: 260
                height: 32
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.controlRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: Tokens.separator
                    opacity: messageField.enabled ? 1 : 0.5
                }
                TextInput {
                    id: messageField
                    anchors { left: parent.left; right: parent.right; leftMargin: 9; rightMargin: 9; verticalCenter: parent.verticalCenter }
                    maximumLength: 120
                    text: ShellSettings.lockScreenMessage
                    enabled: ShellSettings.lockScreenMessageEnabled
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    clip: true
                    selectByMouse: true
                    onEditingFinished: ShellSettings.lockScreenMessage = text
                    Text {
                        visible: !messageField.text.length
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Type a message")
                        font: messageField.font
                        color: Tokens.labelTertiary
                    }
                }
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("The message appears in the locked-session login window. A short contact message can help someone return a misplaced computer; do not include sensitive information.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
