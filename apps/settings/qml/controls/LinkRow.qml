import QtQuick
import ShelfKit

// A row that opens a sub-pane (General > About …): icon, label, chevron. Rows without a target are disabled.
SettingRow {
    id: link
    property string target
    signal open(string target)
    minHeight: Tokens.settingsLinkRowHeight
    enabled: target !== ""
    clickable: true
    onClicked: link.open(link.target)
    SFSymbol { name: "chevron.right"; pointSize: Tokens.settingsChevronSize; color: Tokens.labelTertiary }
}
