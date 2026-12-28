/* Shelf Music, inside YouTube Music's page: what a style sheet can't do. The sidebar's entries, the title, the buttons for Lyrics and
 * Up Next, the pane they open, and the commands from Music's menus.
 *
 *  - Everything here presses YouTube Music's own buttons, opens its own pages and reads its own elements. A target that isn't
 *    there: nothing happens.
 *  - The look is userContent.css. <html shelf-page> says this script is at work; without it the page keeps YouTube's own sidebar.
 *    <html shelf-pane="lyrics|up-next"> makes YouTube's player page the pane at the right.
 *  - background.js sends { shelf: "<command>" }. The answer, and a message after every change, is { shelfState: {...} }: booleans,
 *    "off|all|one", 0-100, a page's name, or null for "can't tell". No text of the page ever goes out. */
"use strict";

(() => {
  if (window.top !== window || location.origin !== "https://music.youtube.com") {
    return;
  }
  const root = document.documentElement;
  const $ = (selector, from = document) => from.querySelector(selector);

  /* ---------- the parts of YouTube's page ---------- */

  const layout = () => $("ytmusic-app-layout");
  const bar = () => $("ytmusic-app-layout > :is(ytmusic-player-bar, ytmusic-miniplayer)");       // it has two and gives a visitor one
  const video = () => $("ytmusic-player video");
  const songBar = () => { const b = bar(); return b && layout()?.hasAttribute("player-visible") ? b : null; };
  const tabs = () => [...document.querySelectorAll("#side-panel tp-yt-paper-tab")];              // Up next, Lyrics, ...
  const TAB = { "up-next": 0, lyrics: 1 };
  const inBar = (oldBar, newBar) => { const b = songBar(); return b && (b.matches("ytmusic-player-bar") ? $(oldBar, b) : newBar(b)); };
  const control = name => b => $(`.ytmusicPlayerControls${name}Button`, b);
  const parts = {
    shuffle: () => inBar(".right-controls-buttons .shuffle", control("Shuffle")),
    repeat: () => inBar(".right-controls-buttons .repeat", control("Repeat")),
    like: () => inBar(".like", b => $("like-button-view-model", b)),
    toggle: () => inBar(".toggle-player-page-button", b => b),
    volume: () => inBar("#volume-slider", b => $(".ytMusicMiniPlayerVolumePopup input[type=range]", b)),
    seek: () => inBar("#progress-bar", b => $("input.ytMusicMiniPlayerProgressBar", b)),
    album: () => inBar(".byline a[href*='browse/MPRE']", b => $(".ytmusicTrackInfoByline a[href*='browse/MPRE']", b)),
  };

  /** Only when it differs: these observe the page, and writing the same value again counts as a change, so they would call
   *  themselves for ever. null takes the attribute away. */
  function put(e, attribute, value) {
    if (e.getAttribute(attribute) !== value) {
      value === null ? e.removeAttribute(attribute) : e.setAttribute(attribute, value);
    }
  }

  function write(e, text) {
    if (e.textContent !== text) {
      e.textContent = text;
    }
  }

  function press(e) {
    const b = e?.matches("button, a, yt-icon-button, tp-yt-paper-tab, ytmusic-miniplayer") ? e : e && $("button", e);
    if (!b || b.disabled || b.getAttribute("aria-disabled") === "true") {
      return false;
    }
    b.click();
    return true;
  }

  /** A value YouTube's page keeps about itself (its elements' getState), by names; undefined when it isn't there. The page's own
   *  object, so only plain values are taken from it, and each is checked where it is used. */
  function kept(...names) {
    try {
      let v = $("ytmusic-app").wrappedJSObject.getState();
      for (const n of names) {
        v = v[n];
      }
      return typeof v === "object" ? undefined : v;
    } catch {
      return undefined;
    }
  }

  /* ---------- pages ---------- */

  /* YouTube Music's own pages for Apple's entries, by what YouTube calls them. */
  const PLACES = {
    home: { id: "FEmusic_home", label: "Home" },
    new: { id: "FEmusic_explore", label: "New" },
    radio: { id: "FEmusic_radio_builder", label: "Radio" },
    "recently-added": { id: "FEmusic_library_landing", label: "Recently Added" },
    artists: { id: "FEmusic_library_corpus_track_artists", label: "Artists" },
    albums: { id: "FEmusic_liked_albums", label: "Albums" },
    songs: { id: "FEmusic_liked_videos", label: "Songs" },
    "made-for-you": { id: "FEmusic_mixed_for_you", label: "Made for You" },
    playlists: { id: "FEmusic_liked_playlists", label: "All Playlists" },
  };
  const BELOW_NEW = /^FEmusic_(explore|new_releases|charts|moods_and_genres)/, BELOW_LIBRARY = /^FEmusic_(library|liked)/;
  let depth = 0;                 // pages opened from the first one on: is there something to go back to?

  /** Opens a page the way YouTube's own links do: with its yt-navigate event. The music goes on. */
  function open(place) {
    const app = $("ytmusic-app"), target = PLACES[place];
    if (app && target) {
      const detail = cloneInto({ endpoint: { browseEndpoint: { browseId: target.id } } }, window);
      app.dispatchEvent(new CustomEvent("yt-navigate", { bubbles: true, composed: true, detail }));
    }
  }

  /** What stands in the content area, also while the player page lies over it: YouTube's name of the page, "search" or null. */
  function shown() {
    const at = ["navigation", "mainContent", "endpoint", "data"], id = kept(...at, "browseId");
    return typeof id === "string" ? id : typeof kept(...at, "query") === "string" ? "search" : null;
  }

  function placeOf(id) {
    return id === null ? null : Object.keys(PLACES).find(k => PLACES[k].id === id) ?? (BELOW_NEW.test(id) ? "new" : null);
  }

  function pageName() {
    const id = shown();
    return id === null ? null : id === "search" ? "search" : id === PLACES.home.id ? "home" : BELOW_NEW.test(id) ? "explore" : BELOW_LIBRARY.test(id) ? "library" : "other";
  }

  function search() {
    const box = $("ytmusic-nav-bar ytmusic-search-box"), input = box && $("input", box);
    if (!input) {
      return;
    }
    full() && setOpen(false);
    if (!input.offsetWidth || box.offsetWidth < 60) {
      press($(".search-button", box));
    }
    input.focus();
    input.select();
  }

  /* ---------- the player page: a pane at the right, or the whole window ---------- */

  let pane = null;               // "lyrics", "up-next" or null
  let expected = false;          // the change that comes now is ours or the user's
  let left = 0;                  // when YouTube last went to another page
  let ready = false;

  const opened = () => !!layout()?.hasAttribute("player-page-open");
  const fullscreen = () => !!layout()?.hasAttribute("player-fullscreened");
  const full = () => fullscreen() || opened() && !pane;
  const shownTab = () => { const i = tabs().findIndex(t => t.getAttribute("aria-selected") === "true"); return i < 0 ? null : i; };

  function setPane(name) {
    pane = name;
    const was = root.getAttribute("shelf-pane");
    name ? root.setAttribute("shelf-pane", name) : root.removeAttribute("shelf-pane");
    if (!was !== !name) {
      window.dispatchEvent(new Event("resize"));      // YouTube fits its rows of covers to the room again
    }
  }

  function setOpen(want) {
    if (opened() !== want) {
      expected = true;
      setTimeout(() => { expected = false; }, 1500);
      press(parts.toggle());
    }
  }

  function choose(name) {
    const tab = tabs()[TAB[name]];
    if (tab && shownTab() !== TAB[name]) {
      press(tab);
    }
  }

  /** The buttons for Lyrics and Up Next. In the full player they change what stands beside the cover. */
  function togglePane(name) {
    if (!songBar() || !tabs().length || fullscreen()) {
      return;
    }
    if (full()) {
      choose(name);
    } else if (pane === name) {
      return closePane();
    } else {
      setPane(name);
      setOpen(true);
      choose(name);
    }
    changed();
  }

  let closing = 0;
  function closePane() {
    if (closing) {
      return;
    }
    root.setAttribute("shelf-pane-out", "");
    closing = setTimeout(() => {
      closing = 0;
      quietly(() => { setOpen(false); setPane(null); });
      root.removeAttribute("shelf-pane-out");
      changed();
    }, matchMedia("(prefers-reduced-motion: reduce)").matches ? 0 : 200);
  }

  /** Without YouTube's sliding of the whole page. */
  let quiet = 0;
  function quietly(change) {
    clearTimeout(quiet);
    root.setAttribute("shelf-quiet", "");
    quiet = setTimeout(() => root.removeAttribute("shelf-quiet"), 600);
    change();
  }

  function fullPlayer() {
    if (!songBar() || fullscreen()) {
      return;
    }
    if (pane) {
      setPane(null);             // the page is open already
    } else {
      setOpen(!opened());
    }
    changed();
  }

  function playerPageChanged(was) {
    const now = opened();
    if (now === was || replaced()) {
      return;
    }
    if (now && !expected && ready && !pane) {
      quietly(() => setOpen(false));   // a song was started from a list: YouTube opens the whole player, Apple stays where you are
    } else if (!now && pane && !closing) {
      if (Date.now() - left < 3000 && songBar()) {
        setOpen(true);           // another page: YouTube closes its player page, the pane stays
      } else {
        setPane(null);
      }
    }
  }

  /** Better Lyrics and YouTube change the tab by themselves with a new song: the pane shows what was asked for. */
  let corrected = 0;
  function tabChanged() {
    if (pane && !replaced() && opened() && shownTab() !== TAB[pane] && Date.now() - corrected > 1000) {
      corrected = Date.now();
      choose(pane);
    }
  }

  /* ---------- volume ---------- */

  function volume() {
    const s = parts.volume(), v = Number(s?.getAttribute("aria-valuenow") ?? s?.value ?? NaN);
    return Number.isFinite(v) ? Math.round(Math.min(100, Math.max(0, v))) : null;
  }

  function changeVolume(by) {
    const s = parts.volume(), now = volume();
    if (now === null) {
      return;
    }
    const value = Math.min(100, Math.max(0, now + by));
    if (s.matches("input")) {
      s.value = value;
      s.dispatchEvent(new Event("input", { bubbles: true }));
    } else {
      s.wrappedJSObject.value = value;
      s.dispatchEvent(new CustomEvent("change", { bubbles: true, composed: true }));
    }
  }

  /* ---------- the song's album, or its place in the queue ---------- */

  function currentSong() {
    if (!songBar()) {
      return;
    }
    if (!press(parts.album()) && !(pane === "up-next" || full() && shownTab() === 0)) {
      togglePane("up-next");
    }
    $("ytmusic-player-queue-item[selected]")?.scrollIntoView({ block: "center" });
  }

  /* ---------- commands from the menus ---------- */

  /* Zen keeps the last picture of a covered window, and with it goes on moving what moves for ever (the drifting colours, a
   * theme's background). api.js says "rest" before it stops the page's drawing and "wake" after it. */
  let resting = [];
  function rest() {
    const all = document.getAnimations().filter(a => a.playState === "running" && a.effect?.getComputedTiming().iterations === Infinity);
    all.forEach(a => a.pause());
    resting.push(...all);
  }
  function wake() {
    resting.splice(0).forEach(a => a.playState === "paused" && a.play());
  }

  const COMMANDS = {
    shuffle: () => press(parts.shuffle()),
    repeat: () => press(parts.repeat()),
    like: () => press(parts.like()),
    lyrics: () => togglePane("lyrics"),
    "up-next": () => togglePane("up-next"),
    search,
    "current-song": currentSong,
    "volume-up": () => changeVolume(10),
    "volume-down": () => changeVolume(-10),
    "full-player": fullPlayer,
    rest,
    wake,
  };
  for (const place of ["home", "new", "radio", "recently-added", "artists", "albums", "songs", "playlists"]) {
    COMMANDS[`go:${place}`] = () => open(place);
  }

  function pressed(e) {
    const v = e && (e.getAttribute("aria-pressed") ?? $("[aria-pressed]", e)?.getAttribute("aria-pressed"));
    return v === "true" ? true : v === "false" ? false : null;
  }

  function repeatMode() {
    return songBar() ? { NONE: "off", ALL: "all", ONE: "one" }[kept("queue", "repeatMode") ?? songBar().getAttribute("repeat-mode")] ?? null : null;
  }

  function shuffled() {
    const on = kept("queue", "shuffleEnabled");
    return songBar() ? pressed(parts.shuffle()) ?? (typeof on === "boolean" ? on : null) : null;
  }

  function liked() {
    const e = parts.like(), status = e?.closest("[like-status]")?.getAttribute("like-status");
    return status ? status === "LIKE" : pressed(e);
  }

  function signedIn() {
    const nav = $("ytmusic-nav-bar .right-content");
    return nav && $(".sign-in-link", nav) ? false : nav && $("ytmusic-settings-button", nav) ? true : null;
  }

  function state() {
    const known = !!layout();
    return {
      signedIn: signedIn(),
      page: pageName(),
      shuffle: shuffled(),
      repeat: repeatMode(),
      liked: songBar() ? liked() : null,
      lyrics: known ? opened() && shownTab() === TAB.lyrics : null,
      upNext: known ? opened() && shownTab() === TAB["up-next"] : null,
      volume: volume(),
      fullPlayer: known ? full() : null,
    };
  }

  browser.runtime.onMessage.addListener(message => {
    if (replaced()) {
      return undefined;
    }
    const command = typeof message?.shelf === "string" && Object.hasOwn(COMMANDS, message.shelf) ? COMMANDS[message.shelf] : null;
    command?.();
    return message?.shelf === undefined ? undefined : Promise.resolve({ shelfState: state() });
  });

  /* ---------- our own elements ---------- */

  function make(tag, attributes = {}, ...children) {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(attributes)) {
      e.setAttribute(k, v);
    }
    e.append(...children);
    return e;
  }

  /* Drawn after the picture (design/reference-pack/web/27/SPEC-music.md): 24 x 24 pt, lines 1.6 pt wide. "." = filled. */
  const ICONS = {
    search: ["M10.7 10.2m-5.9 0a5.9 5.9 0 1 0 11.8 0a5.9 5.9 0 1 0 -11.8 0", "M15 14.5l4.2 4.2"],
    home: ["M4.9 9.2L12.5 3.6L20.1 9.2V18.4A1.2 1.2 0 0 1 18.9 19.6H6.1A1.2 1.2 0 0 1 4.9 18.4Z", ".M10 13.4h5v6.2h-5z"],
    new: ["M5.3 4.1h5.2v5.2H5.3zM14.3 4.1h5.2v5.2h-5.2zM5.3 13.1h5.2v5.2H5.3zM14.3 13.1h5.2v5.2h-5.2z"],
    radio: [".M12.1 11m-1.6 0a1.6 1.6 0 1 0 3.2 0a1.6 1.6 0 1 0 -3.2 0", "M8.7 8.3a4.6 4.6 0 0 0 0 5.4M15.5 8.3a4.6 4.6 0 0 1 0 5.4",
      "M5.7 6.2a8.2 8.2 0 0 0 0 9.6M18.5 6.2a8.2 8.2 0 0 1 0 9.6", "M4.3 4.8a10.6 10.6 0 0 0 0 12.6M19.7 4.8a10.6 10.6 0 0 1 0 12.6"],
    "recently-added": ["M12.3 11.3m-7.5 0a7.5 7.5 0 1 0 15 0a7.5 7.5 0 1 0 -15 0", "M12.3 6.4v5H8.1"],
    artists: [".M14.3 4.9a3.6 3.6 0 0 1 5.4 5.3l-1.3 .5l-4.8 -4.7z", "M13.3 6.7L5.6 16.6l1.6 1.6l9.9 -7.8", "M5.9 18l-1 .9M12.4 14.6v4.8"],
    albums: ["M5.7 8.3A1.9 1.9 0 0 1 7.6 6.4H16.7A1.9 1.9 0 0 1 18.6 8.3V17.4A1.9 1.9 0 0 1 16.7 19.3H7.6A1.9 1.9 0 0 1 5.7 17.4Z", "M7.2 3.9h10M9 1.7h6.4"],
    songs: [".M9.8 17.3m-2.4 0a2.4 2.2 0 1 0 4.8 0a2.4 2.2 0 1 0 -4.8 0", ".M10.9 17.3V5.1a.9 .9 0 0 1 .7 -.9l5.1 -1.2a.7 .7 0 0 1 .9 .7V6.5a.9 .9 0 0 1 -.7 .9l-4.7 1.1v8.8z"],
    "made-for-you": ["M12.4 11.1m-7.7 0a7.7 7.7 0 1 0 15.4 0a7.7 7.7 0 1 0 -15.4 0", "M12.4 9.2m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0", "M7.5 16.6a5.4 5.4 0 0 1 9.8 0"],
    playlists: [4.8, 10.8, 16.5].flatMap(x => [4.2, 9.9, 15.6].map(y => `M${x} ${y}h3.2v3.2h-3.2z`)),
    lyrics: ["M7 4.1h10A3 3 0 0 1 20 7.1v6.4a3 3 0 0 1 -3 3H11.6L8.2 19.6v-3.1H7a3 3 0 0 1 -3 -3V7.1a3 3 0 0 1 3 -3z",
      ".M8.6 9.3a1.5 1.5 0 1 1 2.9 .5c-.2 1.3 -.9 2.1 -2 2.5l-.3 -.5c.5 -.2 .8 -.6 .9 -1a1.5 1.5 0 0 1 -1.5 -1.5zM12.7 9.3a1.5 1.5 0 1 1 2.9 .5c-.2 1.3 -.9 2.1 -2 2.5l-.3 -.5c.5 -.2 .8 -.6 .9 -1a1.5 1.5 0 0 1 -1.5 -1.5z"],
    "up-next": ["M8.3 6.8h12M8.3 12h12M8.3 17.2h12", ".M3.2 6.8a1.2 1.2 0 1 0 2.4 0a1.2 1.2 0 1 0 -2.4 0M3.2 12a1.2 1.2 0 1 0 2.4 0a1.2 1.2 0 1 0 -2.4 0M3.2 17.2a1.2 1.2 0 1 0 2.4 0a1.2 1.2 0 1 0 -2.4 0"],
    back: ["M14.8 5.2l-6.8 6.8l6.8 6.8"],
  };

  function icon(name) {
    const NS = "http://www.w3.org/2000/svg", svg = document.createElementNS(NS, "svg");
    svg.setAttribute("viewBox", "0 0 24 24");
    svg.setAttribute("class", "shelf-icon");
    svg.setAttribute("aria-hidden", "true");
    for (const d of ICONS[name]) {
      const p = document.createElementNS(NS, "path");
      p.setAttribute("d", d.replace(/^\./, ""));
      p.setAttribute("class", d[0] === "." ? "shelf-solid" : "shelf-line");
      svg.append(p);
    }
    return svg;
  }

  function entry(name, label, action) {
    const e = make("button", { type: "button", class: "shelf-item", "data-place": name, title: label }, icon(name), make("span", {}, label));
    e.addEventListener("click", action);
    return e;
  }

  const places = (...names) => names.map(n => entry(n, PLACES[n].label, () => open(n)));
  const heading = text => make("div", { class: "shelf-head", role: "heading", "aria-level": "2" }, text);

  const sidebar = make("nav", { class: "shelf-nav", "aria-label": "Music" },
    entry("search", "Search", search), ...places("home", "new", "radio"),
    heading("Library"), ...places("recently-added", "artists", "albums", "songs", "made-for-you"),
    heading("Playlists"), ...places("playlists"));
  /* the folded sidebar of small windows: the same without words */
  const narrow = make("nav", { class: "shelf-nav shelf-narrow", "aria-label": "Music" },
    entry("search", "Search", search), ...places("home", "new", "radio", "recently-added", "artists", "albums", "songs", "playlists"));

  const back = make("button", { type: "button", class: "shelf-back", title: "Back", "aria-label": "Back", hidden: "" }, icon("back"));
  back.addEventListener("click", () => {
    left = Date.now();
    history.go(pane && opened() && location.pathname === "/watch" ? -2 : -1);
  });
  const name = make("span", { role: "heading", "aria-level": "1" });
  const title = make("div", { class: "shelf-title" }, back, name);

  const paneButton = (which, label) => {
    const e = make("button", { type: "button", class: `shelf-pane-button shelf-${which}`, title: label, "aria-label": label, "aria-pressed": "false" }, icon(which));
    e.addEventListener("click", event => { event.stopPropagation(); togglePane(which); });
    return e;
  };
  const lyricsButton = paneButton("lyrics", "Lyrics"), queueButton = paneButton("up-next", "Up Next");
  const elapsed = make("span", { class: "shelf-time shelf-elapsed", "aria-hidden": "true" });
  const remaining = make("span", { class: "shelf-time shelf-remaining", "aria-hidden": "true" });

  /* An update of the companion puts a second copy of this script into the open page: the newer one takes over. */
  const me = crypto.randomUUID();
  const replaced = () => root.getAttribute("shelf-script") !== me;
  function takeOver() {
    root.setAttribute("shelf-script", me);
    document.querySelectorAll(".shelf-nav, .shelf-title, .shelf-pane-button, .shelf-time").forEach(e => e.remove());
    for (const a of ["shelf-pane", "shelf-pane-out", "shelf-quiet"]) {
      root.removeAttribute(a);
    }
  }

  /** Puts them in; again when YouTube has built that part of its page anew. */
  function place() {
    const guide = $("#guide-wrapper ytmusic-guide-renderer"), mini = $("#mini-guide ytmusic-guide-renderer");
    const centre = $("ytmusic-nav-bar .center-content"), b = bar();
    if (guide && sidebar.parentNode !== guide) {
      guide.insertBefore(sidebar, $("#sections", guide));
    }
    if (mini && narrow.parentNode !== mini) {
      mini.prepend(narrow);
    }
    const field = $("ytmusic-nav-bar ytmusic-search-box input");
    if (field && field.placeholder !== "Search") {
      field.placeholder = "Search";                   // YouTube's words don't fit
    }
    if (centre && title.parentNode !== centre) {
      centre.prepend(title);
    }
    if (b && lyricsButton.parentNode !== b) {
      b.append(elapsed, remaining, lyricsButton, queueButton);
    }
    root.toggleAttribute("shelf-page", sidebar.isConnected);
  }

  /* ---------- keeping them right ---------- */

  const clock = s => `${Math.floor(s / 3600) ? `${Math.floor(s / 3600)}:${String(Math.floor(s / 60) % 60).padStart(2, "0")}` : Math.floor(s / 60)}:${String(Math.floor(s) % 60).padStart(2, "0")}`;

  function showTime() {
    const s = parts.seek(), now = Number(s?.getAttribute("aria-valuenow") ?? s?.value), end = Number(s?.getAttribute("aria-valuemax") ?? s?.max);
    const known = Number.isFinite(now) && end > 0;
    write(elapsed, known ? clock(now) : "");
    write(remaining, known ? `-${clock(Math.max(0, end - now))}` : "");
  }

  /** The name of the page: ours for the sidebar's pages, else the one YouTube wrote over it. */
  function pageTitle(id) {
    const at = placeOf(id);
    if (id === "search") {
      return "Search";
    }
    if (at) {
      return at === "playlists" ? "Playlists" : PLACES[at].label;
    }
    const own = $("#browse-page:not([hidden]) :is(ytmusic-responsive-header-renderer, ytmusic-immersive-header-renderer, ytmusic-visual-header-renderer, ytmusic-header-renderer) :is(h1, .title)");
    return own?.textContent.trim().slice(0, 120) ?? "";
  }

  let sent = "";
  function refresh() {
    if (replaced()) {
      return;
    }
    place();
    const id = shown(), at = id === "search" ? id : placeOf(id);
    for (const e of [...sidebar.children, ...narrow.children]) {
      if (e.dataset.place) {
        put(e, "aria-current", e.dataset.place === at ? "page" : null);
      }
    }
    const s = state(), text = pageTitle(id), level = s.volume === null || s.volume > 66 ? 3 : Math.ceil(s.volume / 33);
    write(name, text);
    back.hidden = !depth || id === "search" || Object.values(PLACES).some(p => p.id === id);     // the sidebar's own pages have none
    put(lyricsButton, "aria-pressed", String(!!s.lyrics));
    put(queueButton, "aria-pressed", String(!!s.upNext));
    root.toggleAttribute("shelf-signed-in", s.signedIn === true);
    root.toggleAttribute("shelf-playing", !!video() && !video().paused);
    put(root, "shelf-volume", String(s.volume && muted() ? 0 : level));
    put(root, "shelf-repeat", s.repeat ?? "off");
    root.toggleAttribute("shelf-shuffle", s.shuffle === true);
    const now = JSON.stringify(s);
    if (now !== sent) {
      sent = now;
      browser.runtime.sendMessage({ shelfState: s }).catch(() => {});    // nobody listens
    }
  }

  const muted = () => !!video()?.muted;

  /** After a change: once, a moment later, however many there are. */
  let waiting = 0;
  function changed() {
    waiting ||= setTimeout(() => { waiting = 0; refresh(); }, 60);
  }

  function watch() {
    const page = layout(), b = bar();
    if (!page || !b) {
      return false;
    }
    let was = opened();
    new MutationObserver(() => { const before = was; was = opened(); playerPageChanged(before); changed(); })
      .observe(page, { attributes: true, attributeFilter: ["player-page-open", "player-fullscreened", "player-visible"] });
    new MutationObserver(changed).observe(b, { subtree: true, childList: true, attributes: true,
      attributeFilter: ["repeat-mode", "like-status", "aria-pressed", "hidden", "href"] });
    new MutationObserver(showTime).observe(b, { subtree: true, attributes: true, attributeFilter: ["aria-valuenow", "aria-valuetext"] });
    new MutationObserver(changed).observe($("ytmusic-nav-bar"), { subtree: true, childList: true });
    const side = $("#side-panel tp-yt-paper-tabs");
    side && new MutationObserver(() => { tabChanged(); changed(); }).observe(side, { subtree: true, attributes: true, attributeFilter: ["aria-selected"] });
    const browse = $("#browse-page");
    browse && new MutationObserver(changed).observe(browse, { subtree: true, childList: true });
    for (const e of ["play", "pause", "volumechange", "loadedmetadata"]) {
      document.addEventListener(e, changed, true);
    }
    return true;
  }

  /* What the user does himself with YouTube's own button for the player page (it lies over the cover). On the window: these have
   * to come before the page's own listeners, which have closed an open menu by the time an event reaches the document. */
  window.addEventListener("click", event => {
    const b = bar();
    if (!event.isTrusted || replaced() || !b || !event.composedPath().includes(b) || event.target.closest?.(".shelf-pane-button")) {
      return;
    }
    const cover = event.target.closest(".toggle-player-page-button");
    if (cover || !event.target.closest("a, button, input, yt-icon-button, tp-yt-paper-slider, [role=button], [role=link], [role=slider]")) {
      const song = cover || event.target.closest(".middle-controls, .ytMusicMiniPlayerLeftSection");
      if (pane || !song) {       // YouTube takes a click anywhere on its bar; here only the song opens the player
        event.stopImmediatePropagation();
        event.preventDefault();
        song && fullPlayer();    // from the pane to the whole window
        return;
      }
    }
    expected = true;
    setTimeout(() => { expected = false; }, 1500);
  }, true);

  window.addEventListener("keydown", event => {
    if (!event.isTrusted || replaced() || event.target.closest?.("input, textarea, [contenteditable]")) {
      return;
    }
    if (event.key === "Escape" && !fullscreen() && opened() && !menuOpen()) {
      pane ? closePane() : setOpen(false);
    } else if (event.key === "q" || event.key === "f") {
      expected = true;           // YouTube's keys for its player page and full screen
      setTimeout(() => { expected = false; }, 1500);
    }
  }, true);

  document.addEventListener("yt-navigate", () => { left = Date.now(); }, true);
  const menuOpen = () => [...document.querySelectorAll("tp-yt-iron-dropdown, tp-yt-paper-dialog, ytmusic-popup-container dialog, yt-sheet-view-model")].some(e => e.offsetWidth);

  let address = null;            // of the last page that wasn't the player page
  window.navigation?.addEventListener("currententrychange", event => {
    if (location.pathname !== "/watch" && location.href !== address) {
      left = Date.now();
      depth = Math.max(0, depth + (event.navigationType === "traverse" ? -1 : event.navigationType === "push" && address !== null ? 1 : 0));
      address = location.href;
    }
    changed();
  });

  (function start(tries) {
    if (watch()) {
      takeOver();
      address = location.pathname === "/watch" ? null : location.href;
      refresh();
      setTimeout(() => { ready = true; }, 1500);
    } else if (tries < 600) {
      setTimeout(start, 100, tries + 1);
    }
  })(0);
})();
