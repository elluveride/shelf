import QtQuick
import ShelfKit

// Stands in for a page while there is no app catalog: it is still being read or downloaded, or it never could be
// (first start without a network).
EmptyState {
    readonly property bool needed: store.appCount === 0
    visible: needed
    busy: store.loading || store.refreshing
    symbol: "app.store"
    title: busy ? qsTr("Loading Apps…") : qsTr("Cannot Connect to App Store")
    subtitle: busy ? "" : qsTr("Check your internet connection, then try again.")
    action: qsTr("Try Again")
    onActionClicked: store.refreshMetadata()
}
