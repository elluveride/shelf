/* Shelf Music, the part that runs inside Zen (docs/music.md). userChrome.css hides the browser; this file does what CSS
 * can't: links that lead elsewhere open in the default browser, the red light and Cmd+W close the window while the music
 * goes on, a "Back to Music" bar shows on every page that isn't YouTube Music, the Mac's keys work, and `shelf-music` and
 * the shell's menus can send commands to the running app. If a Zen update breaks this file the player still works, as a page without these extras. */
"use strict";

/* globals ExtensionAPI, ExtensionCommon, Services, Cc, Ci, Cr, Cu, Components, ChromeUtils, WebExtensionPolicy */

/* Zen runs the scripts of all extension APIs in one scope, so nothing here may leak out of this function */
this.shelfMusic = (() => {

const { URL } = Cu.getGlobalForObject(Services);

/* ---- rules: which pages belong in the Music window. tools/tests/test_shelf_music.py runs this part in Node. */
/* Which player this profile is: YouTube Music, or Apple Music when session/music/apple/user.js says so (no test runs Zen's Services) */
const APPLE = typeof Services !== "undefined" && Services.prefs.getStringPref("shelf.music.service", "") === "apple";
const MUSIC_HOST = APPLE ? "music.apple.com" : "music.youtube.com";
const HOME = `https://${MUSIC_HOST}/`;
const APPLE_SIGN_IN = /^(idmsa|appleid|account|authorize\.music)\.apple\.com$/;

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
  return !!u && u.protocol === "https:" && (APPLE ? APPLE_SIGN_IN.test(u.hostname) : u.hostname === "accounts.google.com");
}

/* Google's sign-in and consent pages. Not every country's google.xx is Google's, so those (accounts.google.co.uk) count
 * only in the middle of a sign-in, which passes through them. */
function isSignIn(url) {
  const u = parse(url);
  if (!u || u.protocol !== "https:") {
    return false;
  }
  if (APPLE) {
    return APPLE_SIGN_IN.test(u.hostname);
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
  if (APPLE && /(^|\.)apple\.com$/.test(u.hostname)) {
    return false; // Apple's other pages; a school's server is not one
  }
  return !!signingIn && u.protocol === "https:" && !/^((support|policies|www)\.google\.|((www|m)\.)?youtube\.com$)/.test(u.hostname);
}

/* What the bar shows of a host. A long one loses its beginning: the end says whose it is
 * (accounts.google.com.something.example is example's) */
function shortHost(host) {
  return host.length > 36 ? "\u2026" + host.slice(-35) : host;
}
/* What the shell may ask of the page (page.js), and nothing else ever reaches it */
const PAGE_COMMANDS = new Set(["shuffle", "repeat", "like", "lyrics", "up-next", "search", "current-song", "volume-up", "volume-down",
  "full-player", "go:home", "go:new", "go:radio", "go:recently-added", "go:artists", "go:albums", "go:songs", "go:playlists"]);
/* ... and of the app */
const APP_COMMANDS = new Set(["show", "home", "lyrics", "sign-in", "covered", "seen"]);

/* What page.js says about the player. It runs in a web page: only these fields with these values go on to the shell,
 * everything else is null (unknown). Not an object at all: null. */
function cleanState(s) {
  if (!s || typeof s !== "object" || Array.isArray(s)) {
    return null;
  }
  const bool = v => typeof v === "boolean" ? v : null;
  const one = (v, of) => of.includes(v) ? v : null;
  return {
    signedIn: bool(s.signedIn), page: one(s.page, ["home", "explore", "library", "search", "other"]),
    shuffle: bool(s.shuffle), repeat: one(s.repeat, ["off", "all", "one"]), liked: bool(s.liked), lyrics: bool(s.lyrics),
    upNext: bool(s.upNext), volume: Number.isFinite(s.volume) && s.volume >= 0 && s.volume <= 100 ? Math.round(s.volume) : null,
    fullPlayer: bool(s.fullPlayer),
  };
}

const CMD_KEYS = new Map([["ArrowRight", "next"], ["ArrowLeft", "previous"], ["ArrowUp", "volume-up"], ["ArrowDown", "volume-down"],
  ["KeyL", "current-song"], ["KeyF", "search"], ["KeyU", "up-next"]]);

/* Which of Music's shortcuts a key is, "" for none. Cmd arrives as Ctrl or as Super. keyd (cmdArrows) sends Cmd with an
 * arrow as Home, End, Ctrl+Home and Ctrl+End (keyd/base.conf), so there those keys are Cmd+arrow too. */
function shortcut({ code, ctrl, meta, alt, shift }, cmdArrows) {
  const cmd = ctrl !== meta;
  if (alt) {
    return code === "KeyM" && cmd && !shift ? "mini" : "";
  }
  if (shift) {
    return code === "KeyF" && cmd ? "full-player" : "";
  }
  if (!ctrl && !meta) {
    return code === "Space" ? "playpause" : cmdArrows && code === "Home" ? "previous" : cmdArrows && code === "End" ? "next" : "";
  }
  if (cmdArrows && ctrl && !meta && (code === "Home" || code === "End")) {
    return code === "Home" ? "volume-up" : "volume-down";
  }
  return cmd && CMD_KEYS.get(code) || "";
}
/* ---- end of rules */

const { setInterval, clearInterval, setTimeout, clearTimeout } = ChromeUtils.importESModule("resource://gre/modules/Timer.sys.mjs");
const { Subprocess } = ChromeUtils.importESModule("resource://gre/modules/Subprocess.sys.mjs");

const BROWSER_URL = "chrome://browser/content/browser.xhtml";
const LYRICS_ID = "betterlyrics@boidu.dev";
const COMPANION_ID = "music@shelf.invalid";
const SIGN_IN_MINUTES = "shelf.music.sign-in-minutes";   // so long after Google's last page a school's server may take
const MAX_ADDRESS = 8000;                                // characters handed to the default browser
const OUTSIDE = [4, 10000];                              // at most so many addresses in so many ms
const FLAG = "shelf-music";
const SOCKET = APPLE ? "/shelf-music-apple.sock" : "/shelf-music.sock";
const RETRY_MS = 10000;
const FIRST_SIZE = [1180, 760];
const LYRICS_SIZE = [860, 700];
const SHELL_ANSWER_MS = 700;                             // so long the shell may take to close the window
const CMD_ARROWS = Services.env.get("SHELF_MUSIC_CMD_ARROWS") === "1";
// YouTube Music's own Sign In link
const SIGN_IN = "https://accounts.google.com/ServiceLogin?ltmpl=music&service=youtube&passive=true&continue=" +
  encodeURIComponent("https://www.youtube.com/signin?action_handle_signin=true&app=desktop&next=" + encodeURIComponent(HOME));

/* Keys that do something in a music player. Every other browser key (new tab, address bar, bookmarks, Zen's own) is
 * switched off, or it would bring browser parts back. */
const KEEP_COMMANDS = new Set([
  "cmd_close", "cmd_closeWindow", "cmd_minimizeWindow", "cmd_maximizeWindow", "cmd_restoreWindow",
  "cmd_quitApplication", "Browser:Back", "Browser:Forward",
  "Browser:Reload", "Browser:ReloadSkipCache", "Browser:Stop", "View:FullScreen", "cmd_fullZoomEnlarge",
  "cmd_fullZoomReduce", "cmd_fullZoomReset", "cmd_undo", "cmd_redo",
  "cmd_cut", "cmd_copy", "cmd_paste", "cmd_pasteNoFormatting", "cmd_delete", "cmd_selectAll", "cmd_toggleMute",
]);

// Cmd+F is Music's search in the player, so Zen's find bar is only for the lyrics settings
const KEEP_IN_LYRICS = new Set(["cmd_find", "cmd_findAgain", "cmd_findPrevious"]);

/* Zen notes the version when it has loaded Widevine; its own page of plugins goes by the same (GMPProvider.sys.mjs, isInstalled) */
const WIDEVINE = "media.gmp-widevinecdm.version";
function hasWidevine() {
  return Services.prefs.getBoolPref("media.eme.enabled", false) && !!Services.prefs.getStringPref(WIDEVINE, "");
}

const log = (...a) => console.error("shelf-music:", ...a);

const Music = {
  main: null,
  timer: 0,
  signingIn: new WeakMap(), // <browser> in the middle of a sign-in -> when that ends
  used: new WeakSet(),      // <browser>s that have shown a page
  outside: [],              // { at, url }: addresses handed to the default browser
  lyricsWindow: null,
  closingTimer: 0,
  asleep: false,
  restTimer: 0,

  start() {
    Services.obs.addObserver(this, "browser-delayed-startup-finished");
    Services.obs.addObserver(this, "http-on-modify-request");
    for (const win of Services.wm.getEnumerator("navigator:browser")) {
      if (win.gBrowserInit?.delayedStartupFinished) {
        this.adopt(win);
      }
    }
    CommandLine.register();
    Link.start();
    onlySigned().catch(e => log("signatures", e));
  },

  stop() {
    Services.obs.removeObserver(this, "browser-delayed-startup-finished");
    Services.obs.removeObserver(this, "http-on-modify-request");
    clearInterval(this.timer);
    CommandLine.unregister();
    Link.stop();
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
      onLocationChange: (browser, progress, request, uri, flags) => {
        if (progress.isTopLevel) {
          this.moved(browser);
          if (!(flags & Ci.nsIWebProgressListener.LOCATION_CHANGE_SAME_DOCUMENT)) {
            Link.setState(null);   // page.js of the new page says how things are there
          }
        }
      },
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
    if (APPLE) {
      this.protectedMusic(win);
    }
  },

  /* Apple's songs are protected. Zen fetches Widevine from Google by itself when the page first asks for it; until it is there the
   * page waits without a word (nothing plays, not even previews), so a line at the bottom says why. */
  protectedMusic(win) {
    const line = win.document.createElementNS("http://www.w3.org/1999/xhtml", "div");
    line.id = "shelf-music-widevine";
    line.textContent = "Apple Music can\u2019t play yet: Zen Browser hasn\u2019t loaded Widevine from Google, which protected music needs. This takes the internet and a moment.";
    win.document.getElementById("browser").append(line);
    const look = () => win.document.documentElement.toggleAttribute("shelf-music-no-widevine", !hasWidevine());
    Services.prefs.addObserver(WIDEVINE, look);
    win.addEventListener("unload", () => Services.prefs.removeObserver(WIDEVINE, look), { once: true });
    look();
  },

  title(win, name) {   // "Music", not "YouTube Music — Zen Browser"
    win.gBrowser.getWindowTitleForBrowser = () => name;
    win.gBrowser.updateTitlebar();
  },

  keys(win) {
    win.addEventListener("command", e => {
      const el = e.target;
      const id = el.localName === "key" ? el.getAttribute("command") || el.id : el.id;
      if ((el.localName === "key" || el.localName === "command") && !KEEP_COMMANDS.has(id) && !(win === this.lyricsWindow && KEEP_IN_LYRICS.has(id))) {
        e.preventDefault();
        e.stopImmediatePropagation();
      }
    }, true);
    win.addEventListener("keydown", e => {
      if (win === this.main && this.key(e)) {
        e.preventDefault();
        e.stopImmediatePropagation();
        return;
      }
      // Cmd arrives as Ctrl or as Super, depending on the key (keyd/base.conf)
      if (e.altKey || !(e.ctrlKey || e.metaKey)) {
        return;
      }
      if (e.shiftKey && e.code === "KeyH") {          // Cmd+Shift+H: Home, the way back from everywhere
        this.home();
      } else if (!e.shiftKey && e.code === "Comma") { // Cmd+,: settings, as in every Mac app
        this.lyrics();
      } else if (!e.shiftKey && e.metaKey && !e.ctrlKey && e.code === "KeyW") {   // as Ctrl it is Zen's own key
        win.BrowserCommands.closeTabOrWindow(e);
      } else {
        return;
      }
      e.preventDefault();
      e.stopImmediatePropagation();
    }, true);
  },

  /* Music's shortcuts; true: the key was one. Not on other pages (sign-in), and not while a text field has the keyboard, which
   * Zen's own side knows of the page through the input method. */
  key(e) {
    const what = shortcut({ code: e.code, ctrl: e.ctrlKey, meta: e.metaKey, alt: e.altKey, shift: e.shiftKey }, CMD_ARROWS);
    if (!what || this.away() || this.typing()) {
      return false;
    }
    if (what === "mini") {
      return e.repeat || !!Link.tell({ do: "mini" });
    }
    if (what === "playpause" || what === "next" || what === "previous") {
      const player = this.main.gBrowser.selectedBrowser.browsingContext?.mediaController;   // what the media keys steer
      if (!player?.isActive) {
        return what !== "playpause";   // nothing has played yet: Space stays the page's
      }
      if (!e.repeat) {
        what === "next" ? player.nextTrack() : what === "previous" ? player.prevTrack() : player.isPlaying ? player.pause() : player.play();
      }
      return true;
    }
    if (!e.repeat || what.startsWith("volume")) {
      this.toPage(what);
    }
    return true;
  },

  typing() {
    const u = this.main.windowUtils;
    return u.IMEStatus === u.IME_STATUS_ENABLED || u.IMEStatus === u.IME_STATUS_PASSWORD;
  },

  toPage(command) {
    if (PAGE_COMMANDS.has(command) && !this.away()) {
      this.tellPage(command);
    }
  },

  tellPage(command) {
    for (const send of Link.toPage) {
      send(command);
    }
  },

  /* The red light and Cmd+W arrive here; Cmd+Q and the Dock's Quit close the window from outside, which still ends the app.
   * The shell takes the window off the screen: as on a Mac there is no tile then, only the Dock's dot, and it knows how to
   * bring it back. Zen stays as it is and plays on. Without the shell the window is minimized, never just gone. */
  close(win) {
    if (win.document.fullscreenElement) {
      win.document.exitFullscreen().catch(() => {});
    }
    clearTimeout(this.closingTimer);
    if (!Link.tell({ do: "close" })) {
      win.minimize();
      return;
    }
    this.closingTimer = setTimeout(() => win.minimize(), SHELL_ANSWER_MS);
  },

  closing(win) {
    const away = () => this.close(win);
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
    if (Link.tell({ do: "show" })) {
      return;
    }
    if (this.main.windowState === this.main.STATE_MINIMIZED) {
      this.main.restore();
    }
    this.main.focus();
  },

  /* Another window covers this one, says the shell; on Wayland nobody else does. The page then rests as in a minimized window:
   * no drawing, no animations, the music goes on. Its last picture stays, for windows one can see through and for the moment
   * it comes back. */
  sleep(on) {
    if (on === this.asleep) {
      return;
    }
    this.asleep = on;
    clearTimeout(this.restTimer);
    const draw = yes => {
      const b = this.main.gBrowser.selectedBrowser;
      b.preserveLayers?.(!yes);
      b.docShellIsActive = yes && this.main.windowState !== this.main.STATE_MINIMIZED;
    };
    if (on) {
      this.tellPage("rest");          // one more picture, on which nothing moves
      this.restTimer = setTimeout(() => { this.asleep && !this.main.closed && draw(false); }, 300);
    } else {
      draw(true);
      this.tellPage("wake");
    }
  },

  lyrics() {
    if (APPLE) {
      return;
    }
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
      case "sign-in": APPLE ? this.tellPage("sign-in") : this.home(SIGN_IN); return this.show();
      case "covered": return this.sleep(true);
      case "seen": return this.sleep(false);
      case "quit": return Services.startup.quit(Ci.nsIAppStartup.eAttemptQuit);
      default: return log("unknown command", command);
    }
  },
};

/* The shell's end of Music (shell/backend/musiclink.h): a socket in the user's own runtime folder, which nobody else can open.
 * Lines of JSON. To the shell: {state: {...} | null}, {do: "close" | "show" | "mini"}. From it: {page: command},
 * {app: command}, {did: "close"}. When Zen ends or crashes the connection does too, and the shell knows. */
const Link = {
  MAX_LINE: 4096,
  MAX_CLIENTS: 4,
  server: null,
  timer: 0,
  clients: new Set(),
  toPage: new Set(),   // background.js
  state: null,

  file() {
    const run = Services.env.get("XDG_RUNTIME_DIR"), app = Services.env.get("FLATPAK_ID");
    if (!run.startsWith("/")) {
      return null;
    }
    const f = Cc["@mozilla.org/file/local;1"].createInstance(Ci.nsIFile);
    f.initWithPath(run + (app ? `/app/${app}` : "") + SOCKET);   // the one folder a Flatpak shares with the desktop
    return f;
  },

  start() {
    try {
      const file = this.file();
      if (!file) {
        return;
      }
      if (file.exists()) {
        file.remove(false);   // of a Zen that crashed: there is one Music per profile
      }
      this.server = Cc["@mozilla.org/network/server-socket;1"].createInstance(Ci.nsIServerSocket);
      this.server.initWithFilename(file, 0o600, 4);
      this.server.asyncListen(this);
    } catch (e) {
      log("no connection to the shell", e.name || e);
      this.server = null;
      this.again();
    }
  },

  stop() {
    clearTimeout(this.timer);
    const { server } = this;
    this.server = null;
    server?.close();
    for (const c of this.clients) {
      this.drop(c);
    }
    try {
      this.file()?.remove(false);
    } catch {}
  },

  again() {
    clearTimeout(this.timer);
    this.timer = setTimeout(() => this.start(), RETRY_MS);
  },

  onSocketAccepted(server, transport) {
    if (this.clients.size >= this.MAX_CLIENTS) {
      transport.close(Cr.NS_ERROR_ABORT);
      return;
    }
    const client = { transport, text: "", out: transport.openOutputStream(0, 0, 0),
      in: transport.openInputStream(0, 0, 0).QueryInterface(Ci.nsIAsyncInputStream) };
    client.reader = Cc["@mozilla.org/scriptableinputstream;1"].createInstance(Ci.nsIScriptableInputStream);
    client.reader.init(client.in);
    this.clients.add(client);
    this.write(client, { state: this.state });
    this.listen(client);
  },

  onStopListening() {
    if (this.server) {
      this.server = null;
      this.again();
    }
  },

  drop(client) {
    this.clients.delete(client);
    client.transport.close(Cr.NS_OK);
    if (!this.clients.size && Music.main && !Music.main.closed) {
      Music.sleep(false);   // nobody would wake it
    }
  },

  listen(client) {
    client.in.asyncWait({ onInputStreamReady: () => {
      try {
        client.text += client.reader.read(client.in.available());   // throws at the end
        const lines = client.text.split("\n");
        client.text = lines.pop();
        if (client.text.length > this.MAX_LINE) {
          throw new Error("too long");
        }
        lines.forEach(line => this.got(line));
        this.listen(client);
      } catch {
        this.drop(client);
      }
    } }, 0, 0, Services.tm.mainThread);
  },

  got(line) {
    let m = null;
    try {
      m = JSON.parse(line);
    } catch {}
    if (!m || !Music.main || Music.main.closed) {
      return;
    }
    if (m.did === "close") {
      clearTimeout(Music.closingTimer);
    } else if (PAGE_COMMANDS.has(m.page)) {
      Music.toPage(m.page);
    } else if (APP_COMMANDS.has(m.app)) {
      Music.run(m.app);
    }
  },

  write(client, message) {
    const line = JSON.stringify(message) + "\n";
    try {
      if (client.out.write(line, line.length) === line.length) {
        return true;
      }
    } catch {}
    this.drop(client);   // it doesn't read
    return false;
  },

  /* whether somebody is there to hear it */
  tell(message) {
    return [...this.clients].filter(c => this.write(c, message)).length > 0;
  },

  setState(state) {
    if (JSON.stringify(state) !== JSON.stringify(this.state)) {
      this.state = state;
      this.tell({ state });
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
  getAPI(context) {
    return { shelfMusic: {
      state(state) {
        if (Music.main && !Music.main.closed && !Music.away()) {
          Link.setState(cleanState(state));
        }
      },
      onCommand: new ExtensionCommon.EventManager({
        context,
        name: "shelfMusic.onCommand",
        register: fire => {
          const send = command => fire.async(command);
          Link.toPage.add(send);
          return () => Link.toPage.delete(send);
        },
      }).api(),
    } };
  }
};

})();
