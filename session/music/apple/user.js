// Apple Music's web player as Shelf's Music app: what differs from ../user.js, which comes before this in the profile's user.js.
user_pref("shelf.music.service", "apple");
user_pref("browser.startup.homepage", "https://music.apple.com/");
// Its songs are protected. Zen loads Google's Widevine by itself once protected playback is allowed; Shelf doesn't bring it along.
user_pref("media.eme.enabled", true);
