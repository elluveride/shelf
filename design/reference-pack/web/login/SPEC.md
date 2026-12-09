# macOS 26 Tahoe / 27 Golden Gate: login password entry and lock screen. Layout spec (pt)

Tags: [V-img] = measured or seen in a saved image (file in this folder). [V-src] = stated in a cited text source. [INF] = inferred.
Scale: iDB lock shots are 1470x956 pt @2x (exact). 512px Tahoe is 1440x900 @2x. TidBITS is a 1440x900 screen at 1.778 px/pt (checked: its clock height matches the 512px shot). The Apple GG reset crop is exactly 2 px/pt (its field is 320x56 px). Text sizes come from fitting SF Pro ink widths, about ±0.5 pt. "H" = screen height. y is measured from the top.

## 0. States and when things appear
- LOGIN WINDOW, list mode (startup, Log Out, or Login Window... from fast user switching): large clock at the top, a vertical user list at bottom centre, and NO password field until a user is picked [V-img 10-login-window, login-window-tahoe-user-list-512px].
- PICKING A USER: the list collapses to that one avatar, with name and password (or Touch ID) below it [V-src AppleInsider Sonoma article; INF that 26/27 is unchanged]. There is NO Back or Cancel button in any 26/27 image [V-img]. To get back to the list, press Esc or click the avatar [V-src MacRumors Tahoe thread "press ESC to bring back the user list"; AppleInsider "click on the current user ... icons pop back into view"].
- AFTER A RESTART (Touch ID unavailable): the field is visible at once, with "Your password is required to log in" under it [V-img login-password-field-gg-apple-support, login-password-reset-gg-apple-support; V-src Macworld 2026-05: "macOS will force you to type in your password following a reboot"].
- LOCK SCREEN (logged-in user locked): clock, current user's avatar, name, and the hint "Touch ID or Enter Password". No field is shown [V-img login-lock-tahoe-single-user-touchid-hint]. The field appears on hover over the login area or when you start typing [V-src AppleInsider: "when you hover over the right area, or start typing — there is also a password field"]. With the field shown and a password typed: bullets, plus a round arrow-submit button inside the field on the right [V-img login-lock-tahoe-password-typed-yt-crop]. On a Mac without Touch ID: "Enter Password" [INF]. Shelf has no Touch ID, so use the field-plus-"Enter Password" flow.
- WIDGETS on the lock screen: none. "You cannot natively add Lock Screen widgets" [V-src sekin.in Tahoe guide]. None appear in any 26/27 shot [V-img].

## 1. Wallpaper
Same wallpaper as the desktop, dimmed. Lock pixels are 0.72–0.89x the desktop pixels (mean ≈0.80), so use ≈20% black overlay [V-img: 512px Tahoe lock vs desktop]. No blur [V-img].

## 2. Large clock (lock and login)
- Horizontally centred [V-img].
- Date ("Fri Sep 12" = EEE MMM d): SF Pro ≈25 pt semibold (fits 24.5–26.5). Ink top y≈86.5–92. Same glass tint as the clock [V-img 512px, iDB, TidBITS].
- Time ("8:10", no AM/PM): digits ink from y≈123 to 215, so 92 pt tall, about 126 pt font size by SF Pro metrics. Ink width of "8:10" is 227.5 pt, narrower than SF Pro Bold, so a reduced wdth or a custom clock face [V-img 512px; INF on the font]. Gap from date baseline to digit top ≈17 pt [V-img].
- Colour: translucent "glass" white that takes on the wallpaper hue (light blue on the Tahoe lake, beige on the GG dune) [V-img].
- The font and weight are user-configurable in Wallpaper › Clock Appearance. "Show large clock: Never" removes it, and the date and time then show in the top-right status area [V-img login-lock-tahoe-clock-hidden-menubar-time; V-src iDB].
- GG: same position (date about y 85–105, digits about y 117–212 on 1408x881) [V-img 10-login-window, approximate].

## 3. Bottom login cluster. The stack is bottom-anchored and grows upward [V-img/INF]
### 3a. Lock, no field (iDB, H=956)
- Avatar: 48 pt circle, centred. Top at y 790.5 (H−165.5), bottom at H−117. Faint drop shadow [V-img].
- Name: SF Pro ≈14.5–15 pt semibold, white, soft text shadow. Ink 857–869 (baseline ≈H−87). Gap from avatar bottom to name cap top: 17.5 [V-img].
- Hint "Touch ID or Enter Password": SF Pro 12 pt medium or semibold, white about 70% (secondary). Ink 889–898.5 (baseline H−57.5). Name-to-hint baseline distance 29.5 [V-img].
- Lock message (Settings › Lock Screen › Show message when locked): ≈12.5–13 pt regular white, centred, ONE line about 41 pt above the avatar top (iDB: ink 736.5–749, avatar top 790.5) [V-img login-lock-tahoe-lock-message].

### 3b. Field visible (TidBITS H=900; Apple GG crop @2x)
- Avatar 48 pt (about 697–750, H−203…H−150). The whole stack rises about 37 pt compared with 3a [V-img].
- Name: 14.5 pt semibold. Ink 769–779.6. Gap from avatar to name cap top ≈19 [V-img].
- Password field: 160 x 28 pt capsule (radius 14), centred on the screen [V-img Apple crop 320x56 px; TidBITS 160x27]. Fill: white at about 30% (Apple crop: 156 over a 106–122 background) with no stroke. It reads as light glass [V-img]. Gap from name baseline to field top ≈19. Field top at H−101 [V-img TidBITS].
- Placeholder "Enter Password": ≈12.5 pt regular, white about 55%. Left-aligned. Caret at x inset ≈13 pt, caret height ≈15 pt [V-img TidBITS, Macworld].
- "?" button (password hint): OUTSIDE the field on the right, 9 pt gap. 22 pt circle with a ~1–1.5 pt white ring (about 60%), a "?" glyph, and no fill. The field stays centred and the ? hangs off to the right [V-img Apple crop, TidBITS]. Clicking it shows the hint or reset options [V-src Apple 102633].
- Under the field: secondary text ≈12 pt semibold, white about 75%, centred, wrapping at about 170 pt, 15–16 pt line height, 11 pt below the field. Examples: "Your password is required to log in" (restart), "Your password is required to enable Touch ID" [V-img].
- Typed state: "•" bullets, left-aligned. The ? disappears. A submit button appears INSIDE the field, flush right: about 21–22 pt circle outline (white about 55%) with a → glyph, inset ≈3 pt [V-img YT crop; sizes scaled from field height].
- Sonoma ancestor: with the field shown, "Touch ID or Enter Password" sits BELOW the field [V-img login-sonoma-promo-field-touchid-hint]. For 26/27 this is [INF].

### 3c. User list (Esc on lock / login window)
- 48 pt avatars, row pitch 61 pt (13 pt gap). The name is 14.5 pt semibold, left-aligned, 10.5 pt right of the avatar [V-img iDB list].
- The current or last user is the BOTTOM row, at the same y as the single avatar in 3a (790.5). Bottom-right of their avatar has an orange checkmark badge [V-img iDB, 512px, 10].
- The block is roughly centred (iDB 654–810 → centre 732 on a 735 screen centre) [V-img].
- GG 10 measures about 44–48 avatar and 58 pitch on a busy wallpaper (lower confidence) [V-img].

## 4. Wrong password and reset
- Wrong password: a 1–2 s pause, then the password box shakes horizontally, then you can retry [V-src Macworld 2026-05-26].
- Shake curve is [INF]: about 3 damped oscillations, ±10 pt, ~0.45 s. The field clears and stays focused [INF].
- After 3 wrong attempts: hint or reset message [V-src Apple mh11784/102633].
- Lockouts: 4 wrong = 1 min, 5 = 5 min, 6 = 15 min … up to 8 h after 9 attempts [V-src Macworld].
- GG reset layout [V-img login-password-reset-gg-apple-support @2x], top to bottom, centred:
  1. Message: ≈12.5–13 pt regular white, up to 3 lines, 16 pt line height, up to ~275 pt wide. Text: "If you forgot your password, you can use your Apple Account or recovery key to reset it. Your Mac will restart to continue."
  2. 11.5 pt gap.
  3. "Reset Password" row: a 16 pt solid white circle with a dark →, a 7 pt gap, then ≈12–12.5 pt semibold white text.
  4. 29 pt gap.
  5. Field and ?.
  6. "Your password is required to log in".

## 5. Top-right status items (no menu bar, no Apple menu, no app menus) [V-img]
- LOGIN WINDOW (512px Tahoe 1440 wide, GG 10 the same), all x in pt:
  - "U.S." (13 pt text): 1240–1263
  - keyboard glyph: 1269.5–1285.5 (16x10)
  - battery icon WITHOUT %: 1305–1330.5 (25.5x12, bolt when charging)
  - Wi-Fi: 1349.5–1364.5 (15x11)
  - POWER ⏻: 1394–1407 (13x13.5)
  - Gaps: 6.5 / 19.5 / 19 / 29.5. Right margin 33 pt. Vertical centre y≈13 [V-img].
  - The input-source name follows the active layout, e.g. "ABC – AZERTY" [V-img TidBITS].
- LOCK SCREEN (iDB 1470 wide):
  - input source, then battery WITH "61%" (the user's setting carries over), then Wi-Fi
  - NO power icon [V-img iDB and YT lock]
  - Right margin ≈22 pt. Text ink y 10–20 (centre ≈15). Gaps ≈16–19.
  - If the large clock is hidden, "Mon Oct 20  6:48 PM" is added as the right-most item (margin 21.5) [V-img].
  - Screen sharing can add a "Your screen is being observed" item [V-img YT].
- Power ⏻ only on the login window (startup). Clicking it opens a menu: Sleep / Restart / Shut Down [V-src MacRumors 2406501 ("power icon until you click it and the menu appears"), 2405833; Apple mh11784 "Show the Sleep, Restart, and Shut Down buttons"]. Hidden when that setting is off [V-src].
- Menu look: no screenshot found [INF]. Use a standard Golden Gate glass dropdown, right-aligned under ⏻, text-only items "Sleep", "Restart…", "Shut Down…".

## 6. Settings that change the layout
- Login window shows "List of users" or "Name and password" (two fields). No 26/27 screenshot of the second mode was found [V-src Apple mh11784].
- Show password hints [V-src].
- Show message when locked [V-src].
- Show Sleep/Restart/Shut Down [V-src].
- Clock font, weight, and show/hide [V-src iDB].
