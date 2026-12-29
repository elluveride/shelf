import QtQuick
import ShelfKit

// Product page: icon, name, summary, the Get / Open / Update button; screenshots; description; What's New;
// Information grid. Uninstall sits next to Open for installed apps (macOS has no uninstall in the store, but on
// Linux the store is the only GUI for it).
Page {
    id: page
    property string appId: ""
    showTitle: false
    readonly property var app: store.revision >= 0 && store.catalogRevision >= 0 ? store.app(appId) : ({})
    readonly property string st: store.revision >= 0 ? store.stateName(appId) : ""
    readonly property bool installed: st === "open" || st === "update" || st === "updating"
    property bool confirmUninstall: false   // uninstalling takes a second click
    onAppIdChanged: confirmUninstall = false
    Timer { running: page.confirmUninstall; interval: Tokens.appStoreConfirmMs; onTriggered: page.confirmUninstall = false }

    // an id the catalog doesn't have (an old link, a removed app)
    readonly property bool known: !!app.name || st !== "unavailable"
    NoCatalog { id: noCatalog; width: page.columnWidth; visible: needed && !page.known }
    EmptyState {
        visible: !page.known && !noCatalog.needed
        width: page.columnWidth
        symbol: "app.store"
        title: qsTr("App Not Available")
        subtitle: qsTr("This app is no longer in the App Store.")
    }

    // header
    Item {
        visible: page.known
        width: page.columnWidth
        height: Tokens.appStoreProductIcon
        AppIconImage {
            id: icon
            appId: page.appId
            source: page.app.icon || ""
            size: Tokens.appStoreProductIcon
        }
        Column {
            anchors.left: icon.right
            anchors.leftMargin: Tokens.appStoreProductIconGap
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.appStoreHeroTitleGap
            Text {
                width: parent.width
                text: page.app.name || page.appId
                horizontalAlignment: Text.AlignLeft
                font: Tokens.appStoreProductNameFont
                color: Tokens.labelPrimary
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: page.app.summary || ""
                horizontalAlignment: Text.AlignLeft
                font: Tokens.title3StyleFont
                color: Tokens.labelSecondary
                elide: Text.ElideRight
            }
            Item { width: 1; height: Tokens.appStoreHeroSubtitleGap }
            Row {
                spacing: Tokens.appStoreAppRowGap
                GetButton {
                    appId: page.appId
                    large: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    visible: page.installed && page.st !== "updating"
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.confirmUninstall ? qsTr("Click Again to Uninstall") : qsTr("Uninstall")
                    font: Tokens.bodyStyleFont
                    color: page.confirmUninstall ? Tokens.appStoreBadge : Tokens.accent
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Tokens.appStoreHitSlop
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (page.app.package) {
                                store.uninstall(page.appId)   // asks itself, with what else goes
                            } else if (page.confirmUninstall) {
                                page.confirmUninstall = false
                                store.uninstall(page.appId)
                            } else {
                                page.confirmUninstall = true
                            }
                        }
                    }
                }
                Text {
                    visible: !!page.app.developer
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.max(0, parent.parent.width - x))
                    elide: Text.ElideRight
                    text: page.app.developer || ""
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelSecondary
                }
            }
        }
    }

    Rectangle { visible: page.known; width: page.columnWidth; height: Tokens.appStoreHairline; color: Tokens.separator }

    ScreenshotCarousel {
        width: page.width - Tokens.appStoreContentMargin   // runs to the window edge
        shots: page.app.screenshots || []
    }

    Text {
        visible: text !== ""
        width: Math.min(page.columnWidth, Tokens.appStoreDescriptionWidth)
        text: page.app.description || ""
        textFormat: Text.RichText
        font: Tokens.bodyStyleFont
        color: Tokens.labelPrimary
        wrapMode: Text.Wrap
        lineHeight: Tokens.appStoreDescriptionLineHeight
    }

    Column {
        visible: !!page.app.releaseNotes || !!page.app.version
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        SectionHeader { width: parent.width; text: qsTr("What’s New") }
        Item {
            width: parent.width
            height: versionText.implicitHeight
            Text {
                id: versionText
                text: page.app.version ? qsTr("Version %1").arg(page.app.version) : ""
                font: Tokens.calloutStyleFont
                color: Tokens.labelSecondary
            }
            Text {
                anchors.right: parent.right
                text: page.app.released || ""
                font: Tokens.calloutStyleFont
                color: Tokens.labelSecondary
            }
        }
        Text {
            visible: text !== ""
            width: Math.min(parent.width, Tokens.appStoreDescriptionWidth)
            text: page.app.releaseNotes || ""
            textFormat: Text.RichText
            font: Tokens.bodyStyleFont
            color: Tokens.labelPrimary
            wrapMode: Text.Wrap
        }
    }

    Column {
        visible: page.known
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        SectionHeader { width: parent.width; text: qsTr("Information") }
        Flow {
            width: parent.width
            spacing: Tokens.appStoreInfoRowGap
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Developer"); value: page.app.developer || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Category"); value: page.app.category || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Version"); value: page.app.version || "" }
            InfoItem {
                width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Installed")
                value: page.app.installedVersion !== undefined
                       ? [page.app.installedVersion || qsTr("Yes"), page.app.installedSize || "",
                          page.app.installation === "system" || page.app.installation === "arch" ? qsTr("(all users)") : ""].filter(s => s !== "").join(" ")
                       : ""
            }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("License"); value: page.app.license || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Source"); value: page.app.package ? qsTr("Arch Linux · %1").arg(page.app.remote) : page.app.remote ? qsTr("Flatpak · %1").arg(page.app.remote) : "" }
            InfoItem {
                width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Website")
                value: page.app.homepage ? page.app.homepage.replace(/^https?:\/\//, "").replace(/\/$/, "") : ""
                link: page.app.homepage || ""
            }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Identifier"); value: page.appId }
        }
    }
}
