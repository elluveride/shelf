import QtQuick
import ShelfKit

// One row of a Group: label (+ optional detail line and pane-style icon) on the left, controls on the right.
// `header` is the pane's intro row (Wi-Fi, Bluetooth, Notifications): 26 pt icon, title, wrapped description and a
// large switch. `status` adds a coloured dot + short state under the label (Network: "Connected").
// Disabled rows (settings Shelf can't apply yet) are dimmed and ignore input, never silently do nothing.
Item {
    id: row
    property string label
    property string detail
    property string icon
    property string iconColor: "grey"
    property string status
    property color statusColor: Tokens.settingsStatusOff
    property bool header: false
    property int indent: 0          // sub-option rows ("when screen is locked" under "Show Notifications:")
    property bool checkable: false  // leading checkbox column (Menu Bar > controls list)
    property bool checkHidden: false   // keep the checkbox column's space without a box (Clock row)
    property bool checked: false
    property bool checkEnabled: enabled
    property real iconSizeOverride: 0
    signal checkToggled(bool checked)
    property bool topSeparator: false
    property bool alignTop: false
    property real minHeight: Tokens.settingsItemHeight
    property color labelColor: Tokens.labelPrimary
    property bool clickable: false
    property bool wrapLabel: false   // long macOS labels wrap instead of eliding (Lock Screen's password row)
    signal clicked()
    default property alias trailing: trail.data
    readonly property real pad: Tokens.settingsGroupPadding
    readonly property real vpad: header ? Tokens.settingsHeaderPadding : 0
    readonly property real iconSize: iconSizeOverride > 0 ? iconSizeOverride : header ? Tokens.settingsHeaderIcon : Tokens.settingsLinkIcon
    readonly property real leadX: indent * Tokens.settingsIndent
                                  + (checkable || checkHidden ? Tokens.settingsCheckX + Tokens.settingsCheckbox + Tokens.settingsCheckGap - pad : 0)
    readonly property real textX: leadX + (icon !== "" ? pad + iconSize + (header ? Tokens.settingsHeaderIconGap : pad) : pad)
    readonly property bool topAligned: alignTop || header

    width: parent ? parent.width : 0
    height: Math.max(minHeight, header ? iconSize + 2 * vpad : 0,
                     header ? vpad + Tokens.settingsHeaderTextTop + texts.height + Tokens.settingsHeaderTextBottom
                            : texts.height + 2 * Math.max(Math.round(pad / 2), Math.round((Tokens.settingsItemHeight - labelText.height) / 2)),
                     topAligned ? trail.height + 2 * Math.max(vpad, pad) : trail.height + pad)
    onVisibleChanged: if (parent && parent.parent && parent.parent.relayout) parent.parent.relayout()

    Rectangle {   // press feedback on rows that open something (General > About, Network > Wi-Fi)
        visible: tap.pressed && row.clickable
        anchors.fill: parent
        color: Tokens.settingsRowPressed
        radius: Tokens.settingsGroupRadius
    }
    TapHandler {
        id: tap
        enabled: row.clickable && row.enabled
        onTapped: row.clicked()
    }
    Rectangle {
        visible: row.topSeparator
        x: row.pad; width: parent.width - 2 * row.pad; height: 1; opacity: 0.5   // half as strong as elsewhere, in both stills
        color: Tokens.separator
    }
    CheckBox {
        visible: row.checkable
        x: Tokens.settingsCheckX; anchors.verticalCenter: parent.verticalCenter
        checked: row.checked
        enabled: row.checkEnabled
        onToggled: (v) => row.checkToggled(v)
    }
    PaneIcon {
        visible: row.icon !== ""
        x: row.leadX + row.pad
        y: row.header ? row.vpad : (parent.height - height) / 2
        size: row.iconSize; symbol: row.icon; tint: row.iconColor
        opacity: row.enabled ? 1 : Tokens.settingsDisabledOpacity
    }
    Column {
        id: texts
        x: row.textX
        y: row.header ? row.vpad + Tokens.settingsHeaderTextTop
           : row.alignTop ? Math.round((Tokens.settingsItemHeight - labelText.height) / 2) - 0.5 : Math.round(row.height - height) / 2
        width: Math.max(0, trail.x - x - Tokens.settingsTrailGap)
        spacing: row.header ? Tokens.settingsHeaderTextGap : Tokens.settingsDetailGap
        opacity: row.enabled ? 1 : Tokens.settingsDisabledOpacity
        Text {
            id: labelText
            // for Hover Text and VoiceOver; the control beside it has the same name
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            width: parent.width
            text: row.label
            horizontalAlignment: Text.AlignLeft   // a Hebrew network name too
            font: Tokens.settingsLabelFont
            color: row.labelColor
            elide: row.wrapLabel ? Text.ElideNone : Text.ElideRight
            wrapMode: row.wrapLabel ? Text.WordWrap : Text.NoWrap
        }
        Text {
            visible: row.detail !== ""
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            width: parent.width
            text: row.detail
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap   // a name without spaces too
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.settingsDetailLineHeight
        }
        Row {
            visible: row.status !== ""
            spacing: Tokens.settingsStatusGap
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: Tokens.settingsStatusDot; height: width; radius: width / 2
                color: row.statusColor
            }
            Text { text: row.status; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
        }
    }
    Row {
        id: trail
        anchors.right: parent.right
        anchors.rightMargin: row.pad
        // header rows hang the control on the title line (Wi-Fi's large switch), like macOS
        y: row.header ? Math.round(texts.y + labelText.height / 2 - height / 2)
           : row.alignTop ? row.pad : Math.round((row.height - height) / 2)
        spacing: Tokens.settingsTrailSpacing
        opacity: row.enabled ? 1 : Tokens.settingsDisabledOpacity
        // A value longer than its place ends in an ellipsis: a host name, a processor, a font
        readonly property real most: Math.max(40, row.width - row.textX - row.pad - Tokens.settingsTrailGap - Math.min(labelText.implicitWidth, row.width * 0.4))
        function fit() {
            for (const c of children)
                if (c instanceof Text && c.elide === Text.ElideNone && c.wrapMode === Text.NoWrap && Math.abs(c.width - c.implicitWidth) < 0.5) {   // not one with a width of its own
                    const t = c
                    t.elide = Text.ElideRight
                    t.width = Qt.binding(() => {
                        let others = 0
                        for (const o of trail.children) if (o !== t && o.visible) others += o.width + trail.spacing
                        return Math.min(Math.ceil(t.implicitWidth), Math.max(24, trail.most - others))
                    })
                }
        }
        Component.onCompleted: fit()
        onChildrenChanged: Qt.callLater(fit)   // later: the last children go while the row itself is being taken down
    }
}
