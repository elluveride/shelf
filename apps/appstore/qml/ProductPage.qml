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
    readonly property bool installed: st === "open" || st === "update" || st === "updating" || st === "installed"
    readonly property bool aur: page.app.source === "aur"
    readonly property bool busy: st === "queued" || st === "installing" || st === "updating"
    readonly property var others: store.catalogRevision >= 0 ? store.otherSources(appId) : []
    property bool confirmUninstall: false   // uninstalling takes a second click
    onAppIdChanged: { confirmUninstall = false; store.loadDetails(appId) }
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
            Row {
                width: parent.width
                spacing: Tokens.appStoreAppRowGap
                Text {
                    width: Math.min(implicitWidth, parent.width - tag.width - parent.spacing)
                    text: page.app.name || page.appId
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignLeft
                    font: Tokens.appStoreProductNameFont
                    color: Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                SourceTag { id: tag; anchors.verticalCenter: parent.verticalCenter; text: page.app.sourceLabel || "" }
            }
            Text {
                width: parent.width
                text: page.app.summary || ""
                textFormat: Text.PlainText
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
                TextLink {       // what is newest in a -git package only its build finds out
                    visible: page.aur && !!page.app.vcs && (page.st === "open" || page.st === "installed")
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Build Newest Version")
                    onClicked: store.rebuild(page.appId)
                }
                Text {
                    visible: page.busy && text !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    text: store.revision >= 0 ? store.statusText(page.appId) : ""
                    textFormat: Text.PlainText
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelSecondary
                }
                TextLink {
                    visible: page.aur && store.revision >= 0 && store.hasLog(page.appId)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Show Log")
                    onClicked: page.router.showLog(page.appId)
                }
                Text {
                    visible: !!page.app.developer
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.max(0, parent.parent.width - x))
                    elide: Text.ElideRight
                    text: page.app.developer || ""
                    textFormat: Text.PlainText
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelSecondary
                }
            }
        }
    }

    Rectangle { visible: page.known; width: page.columnWidth; height: Tokens.appStoreHairline; color: Tokens.separator }

    Column {
        visible: page.known && page.aur
        width: Math.min(page.columnWidth, Tokens.appStoreDescriptionWidth)
        spacing: Tokens.appStoreReviewGap
        Warnings { width: parent.width; kinds: page.app.warnings || [] }
        Text {
            width: parent.width
            text: qsTr("From the Arch User Repository: published by a user, not checked by Arch Linux or Shelf. Before anything is built you see its build files.")
            font: Tokens.bodyStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
        }
    }
    Column {
        visible: page.others.length > 0
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        SectionHeader { width: parent.width; text: qsTr("Also Available From") }
        AppGrid { width: parent.width; apps: page.others; showSource: true; onOpenApp: id => page.router.openPage("app:" + id) }
    }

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
        visible: !!page.app.releaseNotes || (!!page.app.version && !!page.app.released)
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
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Source"); value: page.aur ? qsTr("Arch User Repository") : page.app.package ? qsTr("Arch Linux · %1").arg(page.app.remote) : page.app.remote ? qsTr("Flatpak · %1").arg(page.app.remote) : "" }
            InfoItem {
                width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Website")
                value: page.app.homepage ? page.app.homepage.replace(/^https?:\/\//, "").replace(/\/$/, "") : ""
                link: page.app.homepage || ""
            }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("AUR Page"); value: page.app.page ? page.app.page.replace(/^https:\/\//, "") : ""; link: page.app.page || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Maintainer"); value: page.aur && page.app.votes !== undefined ? page.app.maintainer || qsTr("Nobody (orphaned)") : "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Votes"); value: page.app.votes !== undefined ? String(page.app.votes) : "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Popularity"); value: page.app.popularity || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Last Updated"); value: page.app.modified || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("In the AUR Since"); value: page.app.submitted || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Marked Out of Date"); value: page.app.outOfDate || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Size"); value: page.app.size || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: qsTr("Needs"); value: page.app.depends || "" }
            InfoItem { width: Tokens.appStoreInfoColumnWidth; caption: page.app.package ? qsTr("Package") : qsTr("Identifier"); value: page.app.package || page.appId }
        }
    }
}
