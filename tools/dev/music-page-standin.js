/* Test only: stands in for session/music/companion/page.js. Writes down what it is asked (data-shelf-got on <html>) and keeps
 * a pretended state, which it answers with and sends when it starts, as the real one does. "break" makes it send nonsense,
 * "signed-in" pretends somebody is. */
"use strict";
const root = document.documentElement;
const state = { signedIn: false, page: "home", shuffle: false, repeat: "off", liked: false, lyrics: false, upNext: false, volume: 50, fullPlayer: false };
const NEXT = { off: "all", all: "one", one: "off" };
browser.runtime.onMessage.addListener(async ({ shelf }) => {
  root.dataset.shelfGot = (root.dataset.shelfGot || "") + shelf + " ";
  const flag = { shuffle: "shuffle", like: "liked", lyrics: "lyrics", "up-next": "upNext", "full-player": "fullPlayer" }[shelf];
  if (flag) {
    state[flag] = !state[flag];
  } else if (shelf === "repeat") {
    state.repeat = NEXT[state.repeat];
  } else if (shelf.startsWith("volume")) {
    state.volume = Math.max(0, Math.min(100, state.volume + (shelf === "volume-up" ? 5 : -5)));
  } else if (shelf.startsWith("go:")) {
    state.page = shelf === "go:home" ? "home" : shelf === "go:new" ? "explore" : "library";
  } else if (shelf === "search") {
    document.querySelector("input, ytmusic-search-box input")?.focus();
  }
  return { shelfState: { ...state } };
});
addEventListener("shelf-break", () => browser.runtime.sendMessage({ shelfState: { ...state, shuffle: "<b>yes</b>", page: "https://evil.test/", volume: 1e9,
  title: "https://evil.test/secret", do: "close" }, app: "quit", do: "close" }));
addEventListener("shelf-signed-in", () => {
  state.signedIn = true;
  browser.runtime.sendMessage({ shelfState: { ...state } });
});
browser.runtime.sendMessage({ shelfState: { ...state } });
