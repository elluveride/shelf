/* Shelf Music, the part that runs inside Zen (docs/music.md). userChrome.css hides the browser; this file does what CSS
 * can't: links that lead elsewhere open in the default browser, the red light and Cmd+W put the window away while the
 * music goes on, a "Back to Music" bar shows on every page that isn't YouTube Music, and `shelf-music` can send commands
 * to the running app. If a Zen update breaks this file the player still works, as a page without these extras. */
"use strict";

/* globals ExtensionAPI, Services, Cc, Ci, Cr, Cu, Components, ChromeUtils, WebExtensionPolicy */

/* Zen runs the scripts of all extension APIs in one scope, so nothing here may leak out of this function */
this.shelfMusic = (() => {

const { URL } = Cu.getGlobalForObject(Services);

/* ---- rules: which pages belong in the Music window. tools/tests/test_shelf_music.py runs this part in Node. */
const MUSIC_HOST = "music.youtube.com";
const HOME = "https://music.youtube.com/";

function parse(url) {
  try {
    return new URL(url);
  } catch {
    return null;
  }
}

function isMusic(url) {
  const u = parse(url);
  return !!u && u.protocol === "https:" && u.hostname === MUSIC_HOST;
}

/* Only this page starts a sign-in; see staysHere */
function startsSignIn(url) {
  const u = parse(url);
  return !!u && u.protocol === "https:" && u.hostname === "accounts.google.com";
}

/* Google's sign-in and consent pages. Not every country's google.xx is Google's, so those (accounts.google.co.uk) count
 * only in the middle of a sign-in, which passes through them. */
function isSignIn(url) {
  const u = parse(url);
  if (!u || u.protocol !== "https:") {
    return false;
  }
  if (/^((accounts|consent|gds)\.google|(accounts|consent)\.youtube)\.com$/.test(u.hostname)) {
    return true;
  }
  return /^(www\.)?youtube\.com$/.test(u.hostname) &&
    /^\/(signin|signin_prompt|accounts|logout|channel_switcher|oops)(\/|$)/.test(u.pathname);
}

/* signingIn: the tab was at Google's sign-in a moment ago. A school or work account goes on to its own server from there,
 * so then every encrypted page stays, under the bar with its address; only Google's and YouTube's other pages go out. */
function staysHere(url, signingIn) {
  const u = parse(url);
  if (!u || (u.protocol !== "https:" && u.protocol !== "http:")) {
    return true; // about:, moz-extension:, blob: ... are not links to the web
  }
  if (isMusic(url) || isSignIn(url)) {
    return true;
  }
  return !!signingIn && u.protocol === "https:" && !/^((support|policies|www)\.google\.|((www|m)\.)?youtube\.com$)/.test(u.hostname);
}

/* What the bar shows of a host. A long one loses its beginning: the end says whose it is
 * (accounts.google.com.something.example is example's) */
function shortHost(host) {
  return host.length > 36 ? "\u2026" + host.slice(-35) : host;
}
/* ---- end of rules */

const { setInterval, clearInterval } = ChromeUtils.importESModule("resource://gre/modules/Timer.sys.mjs");
const { Subprocess } = ChromeUtils.importESModule("resource://gre/modules/Subprocess.sys.mjs");

const BROWSER_URL = "chrome://browser/content/browser.xhtml";
const LYRICS_ID = "betterlyrics@boidu.dev";
const COMPANION_ID = "music@shelf.invalid";
const SIGN_IN_MINUTES = "shelf.music.sign-in-minutes";   // so long after Google's last page a school's server may take
const MAX_ADDRESS = 8000;                                // characters handed to the default browser
const OUTSIDE = [4, 10000];                              // at most so many addresses in so many ms
const FLAG = "shelf-music";
const RETRY_MS = 10000;
const FIRST_SIZE = [1180, 760];
const LYRICS_SIZE = [760, 680];

/* Keys that do something in a music player. Every other browser key (new tab, address bar, bookmarks, Zen's own) is
 * switched off, or it would bring browser parts back. */
const KEEP_COMMANDS = new Set([
  "cmd_close", "cmd_closeWindow", "cmd_minimizeWindow", "cmd_maximizeWindow", "cmd_restoreWindow",
  "cmd_quitApplication", "Browser:Back", "Browser:Forward",
  "Browser:Reload", "Browser:ReloadSkipCache", "Browser:Stop", "View:FullScreen", "cmd_fullZoomEnlarge",
  "cmd_fullZoomReduce", "cmd_fullZoomReset", "cmd_find", "cmd_findAgain", "cmd_findPrevious", "cmd_undo", "cmd_redo",
  "cmd_cut", "cmd_copy", "cmd_paste", "cmd_pasteNoFormatting", "cmd_delete", "cmd_selectAll", "cmd_toggleMute",
]);

const log = (...a) => console.error("shelf-music:", ...a);

const Music = {
  main: null,
  timer: 0,
  signingIn: new WeakMap(), // <browser> in the middle of a sign-in -> when that ends
  used: new WeakSet(),      // <browser>s that have shown a page
  outside: [],              // { at, url }: addresses handed to the default browser
  lyricsWindow: null,

  start() {
    Services.obs.addObserver(this, "browser-delayed-startup-finished");
    Services.obs.addObserver(this, "http-on-modify-request");
    for (const win of Services.wm.getEnumerator("navigator:browser")) {
      if (win.gBrowserInit?.delayedStartupFinished) {
        this.adopt(win);
      }
    }
    CommandLine.register();
    onlySigned().catch(e => log("signatures", e));
  },

  stop() {
    Services.obs.removeObserver(this, "browser-delayed-startup-finished");
    Services.obs.removeObserver(this, "http-on-modify-request");
    clearInterval(this.timer);
    CommandLine.unregister();
  },

  observe(subject, topic) {
    try {
      if (topic === "browser-delayed-startup-finished") {
        this.adopt(subject);
      } else {
        this.filter(subject.QueryInterface(Ci.nsIHttpChannel));
      }
    } catch (e) {
      log(topic, e);
    }
  },

  /* ---------------------------------------------------------------- windows */

  adopt(win) {
    if (win === this.lyricsWindow) {
      this.title(win, "Lyrics Settings");
      return;
    }
    if (win === this.main || win.location.href !== BROWSER_URL) {
      return;
    }
    if (win.document.documentElement.hasAttribute("popup-window")) {
      // a floating window a page draws (picture in picture) has no bar: YouTube Music's own only
      if (win.browsingContext.isDocumentPiP && !this.isMusicsOwn(win.gBrowser.selectedBrowser)) {
        win.close();
      }
      return;
    }
    if (this.main && !this.main.closed) {   // there is one Music window
      const wanted = win.arguments?.[0];    // "Open Link in New Window"
      const url = typeof wanted === "string" ? wanted : wanted instanceof Ci.nsISupportsString ? wanted.data : "";
      win.close();
      if (isMusic(url) && url !== HOME) {
        this.home(url);
      } else if (/^https?:/.test(url) && !isMusic(url)) {
        this.openOutside(url);
        return;
      }
      this.show();
      return;
    }
    this.main = win;
    const root = win.document.documentElement;
    root.setAttribute("shelf-music", "main");
    this.title(win, "Music");
    this.keys(win);
    this.closing(win);
    this.bar(win);
    win.gBrowser.addTabsProgressListener({
      onLocationChange: (browser, progress) => progress.isTopLevel && this.moved(browser),
    });
    win.gBrowser.tabContainer.addEventListener("TabSelect", () => this.update());
    win.gBrowser.tabContainer.addEventListener("TabClose", e => this.closed(e.target));
    win.addEventListener("unload", () => {   // Cmd+Q closes the window: the app ends with it, whatever else is open
      if (win === this.main) {
        Services.startup.quit(Ci.nsIAppStartup.eAttemptQuit);
      }
    }, { once: true });
    if (!Services.prefs.getBoolPref("shelf.music.sized", false)) {
      Services.prefs.setBoolPref("shelf.music.sized", true);
      win.resizeTo(Math.min(FIRST_SIZE[0], win.screen.availWidth), Math.min(FIRST_SIZE[1], win.screen.availHeight));
    }
    const music = this.tabs().filter(t => isMusic(this.address(t)));
    if (!music.length) {
      this.home();
    }
    // full screen hides the bar, so only YouTube Music may use it
    win.addEventListener("fullscreenchange", () => {
      if (win.document.fullscreenElement && this.away()) {
        win.document.exitFullscreen().catch(() => {});
      }
    }, true);
    clearInterval(this.timer);
    this.timer = setInterval(() => this.retry(), RETRY_MS);
    this.update();
    const wanted = Services.env.get("SHELF_MUSIC_OPEN");
    Services.env.set("SHELF_MUSIC_OPEN", "");
    if (wanted) {
      this.run(wanted);
    }
  },

  title(win, name) {   // "Music", not "YouTube Music — Zen Browser"
    win.gBrowser.getWindowTitleForBrowser = () => name;
    win.gBrowser.updateTitlebar();
  },

  keys(win) {
    win.addEventListener("command", e => {
      const el = e.target;
      const id = el.localName === "key" ? el.getAttribute("command") || el.id : el.id;
      if ((el.localName === "key" || el.localName === "command") && !KEEP_COMMANDS.has(id)) {
        e.preventDefault();
        e.stopImmediatePropagation();
      }
    }, true);
    win.addEventListener("keydown", e => {
      // Cmd arrives as Ctrl or as Super, depending on the key (keyd/base.conf)
      if (e.altKey || !(e.ctrlKey || e.metaKey)) {
        return;
      }
      if (e.shiftKey && e.code === "KeyH") {          // Cmd+Shift+H: Home, the way back from everywhere
        this.home();
      } else if (!e.shiftKey && e.code === "Comma") { // Cmd+,: settings, as in every Mac app
        this.lyrics();
      } else {
        return;
      }
      e.preventDefault();
      e.stopImmediatePropagation();
    }, true);
  },

  /* The red light and Cmd+W arrive here; Cmd+Q and the Dock's Quit close the window from outside, which still ends the app */
  closing(win) {
    const away = () => win.minimize();
    win.BrowserCommands.tryToCloseWindow = away;
    win.BrowserCommands.closeTabOrWindow = () => {
      if (this.away()) {
        this.home();
      } else {
        away();
      }
    };
  },

  bar(win) {
    const doc = win.document;
    const make = (name, cls, text = "") => {
      const el = doc.createElementNS("http://www.w3.org/1999/xhtml", name);
      el.className = cls;
      el.textContent = text;
      return el;
    };
    const bar = make("div", "shelf-music-bar");
    bar.id = "shelf-music-bar";
    const back = make("button", "shelf-music-back", "Back to Music");
    back.addEventListener("click", () => this.home());
    bar.append(back, make("span", "shelf-music-host"));
    doc.querySelector(".titlebar-buttonbox-container").append(bar);   // with the lights, so they are always on top of it
  },

  /* ---------------------------------------------------------------- tabs: there is one, plus pages it opens (sign-in) */

  tabs() {
    return Array.from(this.main.gBrowser.tabs).filter(t => !t.closing && !t.hasAttribute("zen-empty-tab"));
  },

  address(tab) {
    const b = tab.linkedBrowser;
    const uri = b.currentURI?.spec || "";
    return uri === "about:blank" ? b.userTypedValue || uri : uri;
  },

  isMusicsOwn(browser) {
    const p = browser.contentPrincipal;
    return !!p?.isContentPrincipal && isMusic(p.spec);
  },

  /* Whether the bar has to show. An empty page counts too, except the one Music starts with: a page can open an empty
   * one and write into it what it likes, a false sign-in for example. */
  away() {
    const b = this.main.gBrowser.selectedBrowser;
    const url = b.currentURI?.spec || "about:blank";
    return url === "about:blank" ? this.used.has(b) || !!b.browsingContext?.opener : !isMusic(url);
  },

  /* Whose page it is, for the bar */
  whose(browser) {
    const uri = browser.currentURI;
    if (uri.schemeIs("moz-extension")) {
      const policy = WebExtensionPolicy.getByHostname(uri.host);
      return policy?.id === LYRICS_ID ? "Better Lyrics" : policy?.name || "Extension";
    }
    let host = "";
    try {
      host = uri.host;
    } catch {
      host = browser.contentPrincipal?.isContentPrincipal ? browser.contentPrincipal.host : "";   // about:blank, blob:
    }
    return host ? (uri.schemeIs("http") ? "Not secure: " : "") + shortHost(host) : "Unknown page";
  },

  update() {
    const root = this.main.document.documentElement;
    const away = this.away();
    root.toggleAttribute("shelf-music-away", away);
    if (away) {
      this.main.document.querySelector(".shelf-music-host").textContent = this.whose(this.main.gBrowser.selectedBrowser);
    }
  },

  moved(browser) {
    const url = browser.currentURI.spec;
    if (isMusic(url)) {
      this.signingIn.delete(browser);
    }
    if (url !== "about:blank") {
      this.used.add(browser);
    }
    this.update();
  },

  closed(tab) {   // a page it opened is done: back to the player, never to an empty window
    this.main.setTimeout(() => {
      const left = this.tabs();
      if (!left.length) {
        this.home();
      } else if (this.main.gBrowser.selectedTab.hasAttribute("zen-empty-tab")) {
        this.main.gBrowser.selectedTab = left[0];
      }
      this.update();
    }, 0);
  },

  home(url = HOME) {
    const { gBrowser } = this.main;
    const tabs = this.tabs();
    const player = tabs.find(t => isMusic(this.address(t))) || tabs[0];
    const options = { triggeringPrincipal: Services.scriptSecurityManager.getSystemPrincipal() };
    if (!player) {
      gBrowser.selectedTab = gBrowser.addTrustedTab(url);
    } else {
      gBrowser.selectedTab = player;
      if (url !== HOME || !isMusic(player.linkedBrowser.currentURI?.spec)) {
        player.linkedBrowser.fixupAndLoadURIString(url, options);
      }
      for (const t of tabs) {
        if (t !== player) {
          gBrowser.removeTab(t, { animate: false });
        }
      }
    }
    this.update();
  },

  retry() {   // the page failed to load (no internet): try again until it does
    const b = this.main?.closed === false && this.main.gBrowser.selectedBrowser;
    if (b && isMusic(b.currentURI?.spec) && b.documentURI?.spec.startsWith("about:neterror") && !Services.io.offline) {
      b.reload();
    }
  },

  /* ---------------------------------------------------------------- links that lead elsewhere */

  filter(channel) {
    const info = channel.loadInfo;
    if (info?.externalContentPolicyType !== Ci.nsIContentPolicy.TYPE_DOCUMENT) {
      return;
    }
    const browser = (info.targetBrowsingContext || info.browsingContext)?.top?.embedderElement;
    const win = browser?.documentGlobal;
    if (win?.location?.href !== BROWSER_URL) {
      return;
    }
    const url = channel.URI.spec;
    if (win === this.main) {   // no other window has the bar, so no web page may show in one
      if (startsSignIn(url)) {   // here and not in moved(): a redirect passes without ever being shown
        this.signingIn.set(browser, Date.now() + Services.prefs.getIntPref(SIGN_IN_MINUTES, 15) * 60000);
      }
      if (staysHere(url, this.signingIn.get(browser) > Date.now())) {
        return;
      }
    }
    channel.cancel(Cr.NS_BINDING_ABORTED);
    if (channel.requestMethod === "GET") {   // what a form sends can't be handed over
      this.openOutside(url);
    }
    const tab = win.gBrowser.getTabForBrowser(browser);
    const fresh = !browser.currentURI || browser.currentURI.spec === "about:blank";
    if (win === this.main && fresh && tab && this.tabs().length > 1) {
      win.setTimeout(() => win.gBrowser.removeTab(tab, { animate: false }), 0);
    }
  },

  async openOutside(url) {   // in the Flatpak xdg-open asks the desktop portal, which starts the default browser
    const now = Date.now(), [most, within] = OUTSIDE;
    this.outside = this.outside.filter(o => now - o.at < within);
    if (this.outside.some(o => o.url === url && now - o.at < 2000)) {   // a new window's request and adopt() both bring it
      return;
    }
    if (!/^https?:/.test(url) || url.length > MAX_ADDRESS || this.outside.length >= most) {
      log("a link was not opened: too long, or too many at once");
      return;
    }
    this.outside.push({ at: now, url });
    try {
      const proc = await Subprocess.call({
        command: await Subprocess.pathSearch("xdg-open"), arguments: [url], stderr: "ignore",
      });
      await proc.wait();
    } catch (e) {
      log("can't open a link", e.name || "");   // no addresses in the log
    }
  },

  /* ---------------------------------------------------------------- commands from `shelf-music` */

  show() {
    if (this.main.windowState === this.main.STATE_MINIMIZED) {
      this.main.restore();
    }
    this.main.focus();
  },

  lyrics() {
    if (this.lyricsWindow && !this.lyricsWindow.closed) {
      this.lyricsWindow.focus();
      return;
    }
    const policy = WebExtensionPolicy.getByID(LYRICS_ID);
    if (!policy) {
      Services.prompt.alert(this.main, "Lyrics Settings",
        "Better Lyrics isn’t installed yet. Connect to the internet, then quit and reopen Music.");
      return;
    }
    const url = Cc["@mozilla.org/supports-string;1"].createInstance(Ci.nsISupportsString);
    url.data = policy.getURL("options/index.html");
    const args = Cc["@mozilla.org/array;1"].createInstance(Ci.nsIMutableArray);
    args.appendElement(url);
    for (let i = 0; i < 7; i++) {
      args.appendElement(null);
    }
    args.appendElement(Services.scriptSecurityManager.getSystemPrincipal());
    const [width, height] = LYRICS_SIZE;
    const win = Services.ww.openWindow(null, BROWSER_URL, "_blank",
      `chrome,dialog=no,resizable,minimizable,titlebar,close,centerscreen,width=${width},height=${height}`, args);
    win._zenStartupSyncFlag = "unsynced";
    this.lyricsWindow = win;
    win.addEventListener("load", () => {
      win.document.documentElement.setAttribute("shelf-music", "lyrics");
      this.keys(win);
    }, { once: true });
  },

  run(command) {
    switch (command) {
      case "show": return this.show();
      case "home": this.home(); return this.show();
      case "back": return this.main.gBrowser.canGoBack ? this.main.gBrowser.goBack() : this.home();
      case "lyrics": return this.lyrics();
      case "quit": return Services.startup.quit(Ci.nsIAppStartup.eAttemptQuit);
      default: return log("unknown command", command);
    }
  },
};

/* The profile accepts unsigned extensions, because the companion is one (docs/music.md). As soon as it runs, it is the only
 * one: every other needs Mozilla's signature again, to be installed, to be updated and to stay switched on. */
async function onlySigned() {
  const { XPIExports } = ChromeUtils.importESModule("resource://gre/modules/addons/XPIExports.sys.mjs");
  const { AddonManager } = ChromeUtils.importESModule("resource://gre/modules/AddonManager.sys.mjs");
  const db = XPIExports.XPIDatabase;
  const { mustSign, isUsableAddon } = db;
  let own = false;
  db.mustSign = function (type) {
    return own ? mustSign.call(this, type) : this.SIGNED_TYPES.has(type);
  };
  db.isUsableAddon = function (addon) {
    own = addon.id === COMPANION_ID;
    try {
      return isUsableAddon.call(this, addon);
    } finally {
      own = false;
    }
  };
  await AddonManager.getAddonsByTypes(["extension"]);   // the list is read
  db.updateAddonAppDisabledStates();                    // one that was put into the folder meanwhile is switched off
}

/* `zen --profile P --shelf-music CMD` started a second time reaches the running Zen, which asks this handler first */
const CommandLine = {
  cid: Components.ID("{6d2f0c5e-6a8b-4f0e-9a55-0d8f4f1f7a51}"),
  contract: "@shelf.invalid/music/command-line;1",
  entry: "a-shelf-music",
  QueryInterface: ChromeUtils.generateQI(["nsICommandLineHandler", "nsIFactory"]),
  createInstance(iid) {
    return this.QueryInterface(iid);
  },
  get registrar() {
    return Components.manager.QueryInterface(Ci.nsIComponentRegistrar);
  },
  register() {
    this.registrar.registerFactory(this.cid, "Shelf Music commands", this.contract, this);
    Services.catMan.addCategoryEntry("command-line-handler", this.entry, this.contract, false, true);
  },
  unregister() {
    Services.catMan.deleteCategoryEntry("command-line-handler", this.entry, false);
    this.registrar.unregisterFactory(this.cid, this);
  },
  helpInfo: "",
  handle(cmdLine) {
    let command = null;
    try {
      command = cmdLine.handleFlagWithParam(FLAG, false);
    } catch (e) {
      log(e);
    }
    if (command === null && cmdLine.state === Ci.nsICommandLine.STATE_INITIAL_LAUNCH) {
      return;
    }
    cmdLine.preventDefault = true;
    if (Music.main && !Music.main.closed) {
      Music.run(command || "show");
    }
  },
};

return class extends ExtensionAPI {
  onStartup() {
    Music.start();
  }
  onShutdown(isAppShutdown) {
    if (!isAppShutdown) {
      Music.stop();
    }
  }
  getAPI() {
    return { shelfMusic: {} };
  }
};

})();
