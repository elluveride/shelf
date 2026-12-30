/* Shelf Music, inside Apple Music's page: the commands from Music's menus and the state their ticks show. Everything goes through
 * Apple's own MusicKit object of the page (MusicKit.getInstance(), documented) or presses the page's own links and buttons; a
 * target that isn't there: nothing happens. Playing, songs and the time line are the browser's (Media Session, MPRIS).
 *
 * background.js sends { shelf: "<command>" }. The answer, and a message after every change, is { shelfState: {...} }: booleans,
 * "off|all|one", 0-100, a page's name, or null for "can't tell". No text of the page and nothing of the account ever goes out. */
"use strict";

(() => {
  if (window.top !== window || location.origin !== "https://music.apple.com") {
    return;
  }
  const $ = selector => document.querySelector(selector);
  const OFF = 0, ONE = 1, ALL = 2;   // MusicKit.PlayerRepeatMode
  const STEP = 0.0625;               // 16 steps, as the volume keys

  /* The page's own object: only plain values are taken from it, and each is checked. It isn't there before the page has asked for
   * Widevine, which without internet never ends. */
  function kit() {
    try {
      return window.wrappedJSObject.MusicKit.getInstance() || null;
    } catch {
      return null;
    }
  }
  function kept(name, type) {
    try {
      const v = kit()[name];
      return typeof v === type ? v : null;
    } catch {
      return null;
    }
  }

  const press = e => { if (e && !e.disabled) { e.click(); } };
  const PLACES = {
    home: "[data-testid=navigation] [data-testid=home]", new: "[data-testid=navigation] [data-testid=new]",
    radio: "[data-testid=navigation] [data-testid=radio]",
    // the library is only there when signed in
    "recently-added": "[data-testid=navigation] a[href*='/library/recently-added']", artists: "[data-testid=navigation] a[href*='/library/artists']",
    albums: "[data-testid=navigation] a[href*='/library/albums']", songs: "[data-testid=navigation] a[href*='/library/songs']",
  };

  function pageName() {
    const at = location.pathname.split("/").filter(p => p && !/^[a-z]{2}$/.test(p))[0] || "";
    return { home: "home", new: "explore", library: "library", search: "search" }[at] || "other";
  }

  function state() {
    if (!kit()) {
      return null;
    }
    const repeat = kept("repeatMode", "number"), shuffle = kept("shuffleMode", "number"), volume = kept("volume", "number");
    const queue = $("[data-testid=up-next-button]")?.getAttribute("aria-expanded");
    return {
      signedIn: kept("isAuthorized", "boolean"), page: pageName(), shuffle: shuffle === null ? null : shuffle === 1,
      repeat: { [OFF]: "off", [ONE]: "one", [ALL]: "all" }[repeat] ?? null, liked: null, lyrics: null,
      upNext: queue ? queue === "true" : null, volume: volume === null ? null : Math.round(volume * 100), fullPlayer: null,
    };
  }

  function search() {
    press($("[data-testid=navigation] [data-testid=search]"));
    let tries = 0;
    const focus = () => {
      const input = $("input[type=search], [data-testid=search-input] input, [role=search] input");
      if (input) {
        input.focus();
        input.select();
      } else if (++tries < 20) {
        setTimeout(focus, 100);
      }
    };
    focus();
  }

  function volume(by) {
    const now = kept("volume", "number");
    if (now !== null) {
      kit().volume = Math.min(1, Math.max(0, now + by));
    }
  }

  function run(command) {
    if (command.startsWith("go:")) {
      const target = PLACES[command.slice(3)];
      return target && press($(target));
    }
    switch (command) {
      case "search": return search();
      case "sign-in": return press($("[data-testid=sign-in-button]"));
      case "up-next": return press($("[data-testid=up-next-button]"));
      case "volume-up": return volume(STEP);
      case "volume-down": return volume(-STEP);
      case "shuffle": {
        const now = kept("shuffleMode", "number");
        return now !== null && void (kit().shuffleMode = now === 1 ? 0 : 1);
      }
      case "repeat": {   // off, all, one: the order MusicLink.setRepeat steps through
        const now = kept("repeatMode", "number");
        return now !== null && void (kit().repeatMode = { [OFF]: ALL, [ALL]: ONE, [ONE]: OFF }[now] ?? OFF);
      }
      default: return undefined;   // covered and seen: api.js stops the drawing
    }
  }

  let last = "";
  function tell() {
    const now = state(), text = JSON.stringify(now);
    if (now && text !== last) {
      last = text;
      browser.runtime.sendMessage({ shelfState: now }).catch(() => {});
    }
  }

  browser.runtime.onMessage.addListener(message => {
    if (typeof message?.shelf !== "string") {
      return undefined;
    }
    try {
      run(message.shelf);
    } catch {
      // the page has changed: the command is for nobody
    }
    return new Promise(done => setTimeout(() => { last = JSON.stringify(state()); done({ shelfState: state() }); }, 60));
  });

  const heard = exportFunction(() => { setTimeout(tell, 50); }, window);
  function listen() {
    const k = kit();
    if (!k) {
      setTimeout(listen, 1000);
      return;
    }
    for (const name of ["shuffleModeDidChange", "repeatModeDidChange", "playbackVolumeDidChange", "authorizationStatusDidChange"]) {
      k.addEventListener(name, heard);
    }
    new MutationObserver(tell).observe(document.head, { childList: true, subtree: true, characterData: true });   // the title: another page
    tell();
  }
  listen();
})();
