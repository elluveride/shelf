/* The way between api.js (Zen's side) and page.js (inside YouTube Music). Commands go in, the player's state comes out and
 * nothing else; api.js checks every field of it. */
"use strict";

const MUSIC = "https://music.youtube.com/";

function take(message) {
  if (message && typeof message === "object" && message.shelfState) {
    browser.shelfMusic.state(message.shelfState);
  }
}

browser.runtime.onMessage.addListener((message, sender) => {
  if (sender.id === browser.runtime.id && sender.tab?.active && sender.frameId === 0 && String(sender.url).startsWith(MUSIC)) {
    take(message);
  }
});

browser.shelfMusic.onCommand.addListener(async command => {
  try {
    const [tab] = await browser.tabs.query({ url: MUSIC + "*", active: true });
    if (tab) {
      take(await browser.tabs.sendMessage(tab.id, { shelf: command }, { frameId: 0 }));
    }
  } catch {
    // no page.js there (it is loading, or an error page): the command is for nobody
  }
});
