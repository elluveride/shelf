// Shelf's Music app: the preferences of its own Zen profile. `shelf-music` puts them in <profile>/user.js as a marked
// block at every start; lines outside the block are yours and stay. Your normal Zen profile is never touched.

// Start: one window with YouTube Music, nothing restored, no tour, no questions.
user_pref("browser.startup.page", 1);
user_pref("browser.startup.homepage", "https://music.youtube.com/");
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("browser.sessionstore.max_tabs_undo", 0);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.tabs.warnOnClose", false);
user_pref("browser.warnOnQuit", false);
// No "Leave this page?": it would hold up quitting, logging out and shutting down.
user_pref("dom.disable_beforeunload", true);
user_pref("zen.welcome-screen.seen", true);
user_pref("zen.updates.show-update-notification", false);
user_pref("zen.watermark.enabled", false);
user_pref("zen.window-sync.enabled", false);
user_pref("zen.session-store.restore-unsynced-windows", false);
user_pref("zen.urlbar.open-on-startup", false);
user_pref("zen.urlbar.replace-newtab", false);
user_pref("browser.uitour.enabled", false);
user_pref("browser.messaging-system.whatsNewPanel.enabled", false);
user_pref("browser.newtabpage.activity-stream.asrouter.userprefs.cfr.addons", false);
user_pref("browser.newtabpage.activity-stream.asrouter.userprefs.cfr.features", false);
user_pref("browser.translations.enable", false);
user_pref("signon.rememberSignons", false);
user_pref("extensions.formautofill.addresses.enabled", false);
user_pref("extensions.formautofill.creditCards.enabled", false);
user_pref("permissions.default.desktop-notification", 2);
user_pref("permissions.default.geo", 2);
// A page can't put files into Downloads unasked: Zen asks where to save.
user_pref("browser.download.useDownloadDir", false);

// Nothing is reported to anyone.
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("datareporting.healthreport.uploadEnabled", false);
user_pref("toolkit.telemetry.unified", false);
user_pref("app.normandy.enabled", false);
user_pref("app.shield.optoutstudies.enabled", false);

// The look: chrome/userChrome.css, window controls at the left of the page, no gap around it.
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
user_pref("browser.tabs.inTitlebar", 1);
user_pref("zen.view.experimental-force-window-controls-left", true);
user_pref("zen.view.experimental-no-window-controls", false);
user_pref("zen.view.hide-window-controls", false);
user_pref("zen.view.compact.enable-at-startup", false);
user_pref("zen.view.grey-out-inactive-windows", false);
user_pref("zen.theme.content-element-separation", 0);
user_pref("zen.view.window.scheme", 2);
user_pref("layout.css.prefers-color-scheme.content-override", 2);
user_pref("widget.gtk.rounded-bottom-corners.enabled", true);
user_pref("widget.gtk.overlay-scrollbars.enabled", true);
user_pref("general.smoothScroll", true);
user_pref("full-screen-api.warning.timeout", 0);
// Empty parts of the page's top row move the window (Zen leaves buttons, links and text fields alone).
user_pref("zen.view.drag-window-from-content", true);
user_pref("zen.view.drag-window-from-content.height-percentage", 9);

// Pages that YouTube Music opens (sign-in) stay in this window, under the "Back to Music" bar.
user_pref("browser.link.open_newwindow", 3);
user_pref("browser.link.open_newwindow.restriction", 0);
user_pref("zen.glance.enabled", false);

// The player: play when told to, media keys and Now Playing.
user_pref("media.autoplay.default", 0);
user_pref("media.hardwaremediakeys.enabled", true);
// No "Pop out this video" of the browser on the film: the MiniPlayer is Shelf's.
user_pref("media.videocontrols.picture-in-picture.video-toggle.enabled", false);

// One page needs little: no pages prepared in advance, few processes, nothing kept for tabs that don't exist.
user_pref("browser.newtabpage.enabled", false);
user_pref("browser.newtab.preload", false);
user_pref("dom.ipc.processPrelaunch.enabled", false);
user_pref("browser.sessionhistory.max_total_viewers", 1);
user_pref("browser.sessionstore.interval", 600000);
user_pref("network.prefetch-next", false);

// Extensions in <profile>/extensions start without a question: Better Lyrics (signed by Mozilla, checked by its hash)
// and Shelf's own companion, which is not signed. The preference counts for every extension; companion/api.js (onlySigned)
// takes it back for all but itself, and web pages can't offer extensions at all. Zen keeps Better Lyrics up to date.
user_pref("extensions.autoDisableScopes", 0);
user_pref("xpinstall.signatures.required", false);
user_pref("extensions.experiments.enabled", true);
user_pref("xpinstall.enabled", false);
user_pref("extensions.originControls.grantByDefault", true);
user_pref("extensions.update.enabled", true);
user_pref("extensions.update.autoUpdateDefault", true);
