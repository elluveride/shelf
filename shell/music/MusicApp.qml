import QtQuick
import QtQml
import ShelfKit
import ShelfShell

// What makes Music (docs/music.md: YouTube Music or Apple Music in Zen, or Spotify) an app like the others: closing its window without ending it, the
// MiniPlayer in its place, and the commands of its menus. MusicLink is the line to it, WindowTracker has its windows.
QtObject {
    id: app
    property var screen        // where the MiniPlayer goes the first time
    property var screenFor     // name -> screen, null when it isn't connected
    // the app id its windows have: another one from the Flatpak than from a packaged Zen
    readonly property string windowId: AppsModel.count >= 0 && WindowTracker.runningAppIds.find((r) => AppsModel.forAppId(r).appId === "org.shelf.music") || ""
    // the player; Music's other window is the lyrics settings. Spotify has one window and calls it after the song
    function player() {
        const all = windowId === "" ? [] : WindowTracker.windowsOf(windowId)
        return ShellSettings.musicService === "spotify" ? all[0] : all.find((w) => w.title === "Music")
    }

    property Binding running: Binding { target: MusicLink; property: "running"; value: app.windowId !== "" }
    onWindowIdChanged: if (windowId !== "") ShellSettings.noteNotificationApp("org.shelf.music", "Music", "music")   // Settings > Notifications has its switch

    function closePlayer() {
        const w = player()
        return w !== undefined && WindowTracker.closeWindowOnly(w.uuid)
    }
    function show() {
        MusicLink.mini = false
        if (windowId === "" || !WindowTracker.activateApp(windowId)) AppsModel.launch("org.shelf.music")
    }
    property Connections link: Connections {
        target: MusicLink
        function onCloseRequested() { if (app.closePlayer()) MusicLink.closed() }
        function onShowRequested() { app.show() }
        function onMiniRequested() {
            if (MusicLink.mini) app.show()
            else if (app.closePlayer()) MusicLink.mini = true
        }
        function onQuitRequested() { WindowTracker.closeApp(app.windowId) }
    }
    // the window came back some other way (Dock, Cmd+Tab, Spotlight): there is one of the two
    property Connections windows: Connections {
        target: WindowTracker
        function onClosedChanged() {
            const w = app.player()
            if (MusicLink.mini && w !== undefined && !WindowTracker.isClosed(w.uuid)) MusicLink.mini = false
        }
    }
    // Zen draws on below a window that covers it, 60 times a second and more, because nobody tells it: the shell does. Awake at
    // once, asleep only after a moment, so nothing flickers while windows are being moved about.
    function look() {
        const w = MusicLink.running ? player() : undefined
        const covered = w !== undefined && WindowTracker.isCovered(w.uuid)
        if (!covered) { rest.stop(); MusicLink.covered = false }
        else if (!MusicLink.covered && !rest.running) rest.start()
    }
    property Timer rest: Timer {
        interval: 1000
        onTriggered: {
            const w = app.player()
            MusicLink.covered = w !== undefined && WindowTracker.isCovered(w.uuid)
        }
    }
    property Connections arrangement: Connections {
        target: WindowTracker
        function onArrangementChanged() { app.look() }
    }
    property OnDemand miniPlayer: OnDemand {
        id: miniHost
        wanted: MusicLink.mini
        MiniPlayer { live: miniHost.live; home: app.screen; screenFor: app.screenFor }
    }
}
