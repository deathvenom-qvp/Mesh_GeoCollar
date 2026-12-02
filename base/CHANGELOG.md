# Changelog

## 0.20.1

AIO collar board v0.13. New AIO collar firmware only; the base, the Heltec firmware and the phone app are
unchanged. **Nothing in this release has run on hardware**: the AIO firmware is checked by its PC tests and
compiled only by GitHub's build.

- **The AIO collar's vibration motor stays within its rating** (new AIO firmware). Board v0.13 feeds the motor
  straight from the battery (R26 is now 0 ohm), so a full-strength vibration put up to 4.4 V on a 3.7 V motor.
  Level 100 is now 88 % PWM, about 3.7 V on a full battery, and lower levels scale with it. Not yet felt on a
  real motor.
- **Docs for board v0.13**: the AIO firmware README (checked net by net against the v0.13 board: no pin moved),
  where the antennas go, battery plug polarity, charge currents and what to check on the first board.

## 0.20.0

A line-by-line check that the AIO collar board, the Heltec collars, the base and the phone app work
together. New collar firmware for both boards, base and phone app. Tested with the firmware's PC
tests (fences, corrections and, new, the AIO shock stage), the AIO battery and LED tests, the base's
tests and the app's tests, then reviewed line by line by six independent reviewers, with every
finding checked a second time. **Nothing in this release has run on any hardware**: no collar, AIO
board, base radio, phone or Home Assistant install. The firmware is compiled only by GitHub's
build; everything else ran only in the PC tests.

- **The AIO collar runs GeoCollar** (new AIO firmware). Until now the AIO image had no fences, no
  home mode and no link to the base: only its own text commands. It now runs the same GeoCollar as
  the Heltec collars, and its corrections go to the hat: shock and vibrate at the level set on the
  base, used as a percentage on the AIO (vibrate up to 99, shock up to the base's cap of 30), beeps
  at full volume. A shock the stage refuses or cannot give (on
  USB, a stage that does not arm, a latched fault, or its own shock-time budget) becomes the
  strongest vibration instead. The AIO's old text commands (`!shock` and the rest) are gone: only
  the base, over GeoCollar's authenticated link, can make it shock, and the phone app can still
  only beep or vibrate it. Flash an AIO board by hand for now (its README says how), then press
  **Set up only** on the base; the base refuses to write the Heltec image to it. The AIO has no
  hardware switch that turns corrections off: unplug the hat to take the shock stage out, and
  bench-test with a resistor in place of the electrodes.
- **AIO shock stage fixes** (new AIO firmware). Only the first shock after a start worked: the
  check that the stage had let go ran at once instead of 500 ms later, found it still charged and
  locked shocks out until a restart. A shock at level 0 still shocked, at 5 pulses a second; it is
  refused now. The first beep after a start came out at the pitch of Meshtastic's start tune (low
  and quiet), and after the first correction Meshtastic's own beeps went silent: the buzzer is now
  shared with them properly. The safety deadline now covers the warning tone and the arming too,
  and no longer touches the pin settings from the other processor core while the driver does
  (which could crash the collar). A thread running late, or USB plugged in while the stage arms, no
  longer counts as a stage fault. The level and duration limits are enforced in the driver itself.
  A new PC test covers all of this. The shock-time budget is up to 10 s at once, refilling at 10 s
  a minute (the old notes said "10 s in any 60 s"; it can reach about 20 s); GeoCollar's own
  limits per breach and per hour are far tighter.
- **AIO status LED** (new AIO firmware): on USB with no battery found it blinks red every 5 s
  instead of showing green ("full"). Blue shows once the base has answered since the start and while
  it is in reach, and a command from the base or the phone flashes cyan.
- **A shock by hand obeys the fence's rules** (new firmware, both boards, and the base). A manual
  shock (the base's API, `POST /api/collars/<id>/command` with action `shock`; the page has no
  button for it) used to shock whatever the dog was doing, outside the per-breach and per-hour
  limits. It now works only while the dog is known to be inside the fences (Inside or near the line,
  with a GPS fix since the collar started or its fences changed, or home by the anchor; never past
  the line or lost), with corrections and shock on, and counts towards those limits. One that is
  playing stops when the dog goes past the line, like the fence's own. The base also refuses to send
  one unless the collar last said Inside or near the line, which protects collars on older firmware.
- **Message alerts off on every collar** (new firmware, both boards). Meshtastic turns its message
  alerts on for a board with a buzzer, so the AIO collar beeped at the dog for every text on the
  mesh. GeoCollar turns them off. The start and shutdown beeps stay.
- **The GPS can no longer be left off** (new firmware, both boards). Meshtastic 2.8 ignores its own
  "disable triple-click" setting, so a dog leaning on the button could switch the GPS off for good.
  The collar now turns it straight back on, within a second, however it was turned off (the button,
  the Meshtastic app or remote admin). Message alerts are likewise turned off again if someone
  turns them on.
- **Collar names and the home anchor after Meshtastic 2.8** (new firmware). Meshtastic 2.8 numbers
  a node from its key, no longer from its address, so names built from the node number did not
  match the Bluetooth name. A fresh collar is now named "GeoCollar 1a2b" after the end of its
  address, as Meshtastic does (or after its node number following a Meshtastic factory reset, again
  as Meshtastic does), and with the base radio as the home anchor the collar now looks for the
  radio's real Bluetooth name (the base sends its address).
- **Collar reports** (new firmware): a battery that cannot be read is sent as unknown, not 0 %; the
  distance to the line is that of the position in the report (it read 0 after a poor fix); and
  "fix age" no longer counts fixes the collar ignored.
- **Lost beacon pauses** (new firmware). After a phone disconnected, Meshtastic restarted its own
  fast Bluetooth advertising in the pauses between the lost beacon's bursts, which cost battery.
  The collar now puts the pauses right again within 10 s.
- **Flash refuses the wrong board** (base). The base and the page's browser flasher now read the
  collar's flash size before writing. The published firmware is for the Heltec Wireless Tracker
  (8 MB); a 16 MB board such as the AIO collar is refused with a note to flash it by hand, since
  the Heltec image would drive the AIO's shock pins. The Flash panel says which board the firmware
  is for. **Set up only** works on any board. After a refusal the base restarts the collar (reading
  the flash size stops it in its loader); if it does not restart, press its RST button once.
- **Home Assistant notification when a dog is lost** (base). Once, when a collar goes into lost
  mode, whether the base hears it over the mesh or a linked phone passes the report on; if Home
  Assistant does not answer (it is restarting, say), the next lost report tries again. In Docker,
  with no Home Assistant, it is a warning in the log instead.
- **A random Bluetooth PIN at every setup** (base). Only a setup with **Lock** gave the collar its
  own PIN; otherwise it kept Meshtastic's 123456 (or a PIN on a screen inside the case). Now every
  setup gives the collar a random PIN, shown on its card. The page also warns when the base's own
  radio uses no PIN or 123456.
- **The base radio as home anchor needs an nRF52 radio** (base). Meshtastic turns Bluetooth off on
  an ESP32 radio (a Heltec V3, a T-Beam) while a program is connected to it by USB, as the base is,
  so collars never heard such a base radio. The home-anchor card now says so, and the base sends
  its radio's Bluetooth address so collars look for the right name.
- **Manual shock level checked** (base). A manual shock through the API must have a level from 1 to
  the maximum (30); level 0 used to be passed on, and 31 to 99 were left to the collar to cap. Both
  now get an error.
- **Collar name and settings sent again after a failed send** (base). A send that failed on the
  mesh was counted as done, so the collar kept its old name or settings until something else
  changed. They now go again with the collar's next report, then 1, 2, 4 minutes apart and so on
  (at most hourly) while sends keep failing, so a lost collar at the edge of range does not fill
  the airtime.
- **Home Assistant integration** (base, integration 0.20.0). It now tells the base its addresses
  every hour, as meant: the hourly call failed, so phones could be given an old address.
- **Phone API details** (base): a phone that asks to link again with the same code (its answer lost
  on the way) gets the same answer; two phones linking at once no longer overwrite each other; a
  report a phone passes on is dated when the collar sent it, not when it arrived; a request signed
  before the base started is refused, measured on a clock that a time correction cannot move; a
  too-large request gets a proper error.
- **Page details** (base): the Log says "Fix ignored (8 satellites)" only for a fix from too few
  satellites, otherwise "No GPS fix"; the Shock row says the level is the one last sent; opening
  Settings refreshes the firmware and USB list; saving settings no longer changes a simulated
  collar's report interval; the GPS note no longer claims the Heltec's accuracy for every collar.
  A simulated collar follows the new manual-shock rules.
- **A phone linked to a base in Docker stays linked** (phone app). The base in Docker lists only
  its container's address, so after linking the app never tried the address it had linked by, and
  every sync failed. It now always tries the address that last worked first.
- **The phone app finds collars on Meshtastic 2.8** (phone app). It looked for the end of the
  collar's node number in the Bluetooth name, which Meshtastic 2.8 no longer puts there. It now
  goes by the collar's short name, which the base sends.
- **Shock shows in the phone app** (phone app). The collar's card shows **Shock: On, set on the
  base station** when it is. Pausing corrections then says the dog will get no shock either, and
  resuming asks first, since it turns automatic shocks back on. The app itself still never shocks.
- **Phone app details**: the distance to the line is hidden while the collar has no usable fix or
  is home; the GPS line says "8 satellites, 12 needed" when there are too few; the Bluetooth PIN
  hint points at the PIN the base shows (or, if it shows none, the collar's screen or 123456); a
  command the collar refuses says so. Syncing tries the base's other addresses when Home
  Assistant's proxy answers that it has no base, linking skips an address that answers with
  something other than the base (a hotel or café login page, say), scanning the same code again
  after a lost answer reuses the same key (so the base recognises the phone), and a "this phone was
  removed" answer is no longer kept after the app restarts (it is not signed, so anyone on the way
  could fake one).

## 0.19.16

- **In Bluetooth Range shows whenever the collar hears the home anchor** (new collar firmware,
  base and phone app). In 0.19.15 it showed only once home mode had turned the GPS off, so a
  collar that heard the anchor too weakly, or not for 20 s, showed plain Inside with no hint why.
  The collar now tells the base as soon as it hears the anchor at the "How close counts as home"
  strength, whatever the GPS, and again when it stops hearing it for 15 s. The collar's card has a
  new **Home anchor** row: "In range: heard at -68 dBm", "Heard at -85 dBm, weaker than the -75
  dBm set for home", "Not heard", or, for a collar on older firmware, that it does not say. A dog
  past a line or lost still shows Outside or Lost. The collar sends this in a new small message
  (at most one per 30 s on a change, and with a report every 5 minutes or so); older bases ignore
  it. Tested with the firmware's PC tests, the base's tests and the simulator, **not on a real
  collar**.

## 0.19.15

- **New state: In Bluetooth Range** (base page and phone app). While a collar hears its home
  anchor and has turned its GPS off (home mode), the State on its card, the collar list, the map
  tooltip and the Log tab now say "In Bluetooth Range" instead of Inside or Near the line, so you
  can see at a glance that the dog is at the house. A dog past a line or lost still shows Outside
  or Lost: the collar never goes home in those states. The phone app shows it the same way. No new
  collar firmware: collars on 0.19.2 or later already report it (status bit 7).

## 0.19.14

- **Hearing the home anchor turns the GPS off, with no GPS fix needed** (new collar firmware, and
  the simulator). Home mode used to start only after a GPS fix from 12 satellites or more showed
  the dog inside and clear of every band, at most 10 minutes before. Near the house, where the
  anchor is, a collar often sees 8 to 11 satellites for hours, so home mode never started and the
  GPS stayed on, searching all the time. Now 20 s of the anchor is enough. The anchor does not
  count while the dog is past a line or lost (that still takes fixes to end), or while the lost
  beacon is on, and a fix that puts the dog past a line still ends home mode. A fix in a band no
  longer does. The "use a closer setting, or move the anchor" note on the Home mode card is advice
  only; it never stopped home mode. Tested with the firmware's PC tests and the base's tests,
  **not on a real collar**.

## 0.19.13

- **The sidebar works again when Home Assistant is opened by a domain name** (base). 0.19.12 let
  the page answer only by a local address, but Home Assistant's sidebar passes on the address you
  opened Home Assistant with. Opened by a Nabu Casa, DuckDNS or other domain name, the sidebar got
  "This page answers only on your home network". Requests through the sidebar are now let through
  by any name, since Home Assistant's login already guards them. Other routes to the page keep the
  local-address rule.

## 0.19.12

Fixes from a review of the whole code. Base and collar firmware. Tested with the firmware's PC
tests and the base's tests, **not on a real collar**.

- **New fences no longer forget that the dog is out** (new collar firmware). Sending fences while
  the dog was past a line, or lost, started the collar afresh: it forgot the dog was lost, stopped
  its lost beacon, and corrected the dog on its way back in as soon as one fix put it in a band of
  the new lines. Now a dog that is out stays Outside or Lost, with no corrections, until it is
  clear of every band as usual, and its lost beacon carries on. The simulator does the same.
- **Fences that did not arrive are sent again** (base). Fences go in a few packets; one lost on the
  mesh, or fences saved while the base radio was not connected, left the collar on its old fences
  until someone pressed Resend. Now, when a report shows the collar holds another version, the
  base sends them again: 2 minutes after the last try, then 4, 8 and so on, up to once an hour. A
  collar that holds a newer version than the base knows (a base restored from an older backup)
  gets the same fences numbered past its own.
- **The page answers only by a local address** (base). It has no login, and its check against
  other websites trusted the Origin header, which a website can make match through DNS rebinding
  (its own name resolving, for a moment, to the base's address). It could then have sent commands,
  shock included, and read where the dogs are. Now the page answers only when opened by an IP
  address, `localhost`, a name without a dot, or a `.local`, `.lan`, `.home.arpa` or `.internal`
  name. Open it by another name (a reverse proxy's)? List it under **Other names for the page**
  (`allowed_hosts`, or `GEOCOLLAR_ALLOWED_HOSTS` in Docker). In Home Assistant, the other apps on its
  internal network are refused too: only the sidebar and Home Assistant itself get in. The phone
  API is unchanged.
- **The phone API refuses an oversized request as it arrives** (base). The size limit read only
  the Content-Length header, so a request sent in chunks, which has none, could be any size and
  fill the base's memory, from the internet when the phone port is forwarded.

## 0.19.11

Home mode checked, zone states checked, and GPS fixes need 12 satellites. Base and collar firmware.
Tested with the firmware's PC tests and the base's tests, including a collar walked through every
zone in both, **not on a real collar**.

- **Home mode is all still there** (Settings > Home mode: GPS off near the house), on the collar,
  the base and the simulator: nothing of it was lost in the GPS timing changes of 0.19.5 to 0.19.8.
  What was wrong around it is fixed:
  - With home mode **Off** (or the base radio picked), the card still showed the beacon's address
    box. It shows only for a beacon now.
  - The **Log** and the map's trail took a collar's reports from home, which repeat the last fix
    while the GPS is off, as new positions. They are marked "Home, GPS off" in the Log now, with no
    position, and add nothing to the trail.
  - A **simulated collar** stayed home when its fences changed; like a real one, it now turns its
    GPS back on and needs a clear fix before home mode can start again.
- **Zone states checked end to end.** A collar walked from home out through the attention, warning
  and danger bands, past the line, lost, the lost beacon, back in and home again, and into and out
  of a keep-out zone, both on the collar's own code (PC tests) and through the base with a
  simulated collar. Every state change came out as it should, with the GPS paced as set for each
  (home: off; deep inside: up to every 3 min; near the bands: the owner's 3 s; past a line: 5 s;
  lost: 60 s, or off while nothing can pass the position on).
- **A GPS fix needs 12 satellites or more** (new collar firmware). A fix from fewer is ignored
  entirely: no correction, no change of state, no position sent, and the base shows "no GPS fix"
  once the last good one is old, with the satellite count, so the collar's card can say why. The
  base also ignores positions from fewer satellites in reports from older collar firmware, which
  still sends them. Fixed at 12, not a setting. **12 is strict:** in Rex's log most fixes have 8 to
  11. While fixes are ignored the collar corrects nothing and cannot notice the dog leaving, and a
  lost dog's position stops moving on the map. Simulated collars have a **Satellites** box to try
  it.

## 0.19.10

The phone app sees the dogs **away from home**, over the internet. Base and phone app; no new
collar firmware. Tested with the base's and the app's own tests, the app against a running base
in a desktop browser at phone size, and the app's QR scanner on the base page's code, **not on a
real phone or collar**.

- **The app gets every collar's last report from the base.** Linked phones ask the base every 30
  seconds while the app is open, so the map, state and battery are there even when no collar is in
  Bluetooth range. Collars added on the base later show up in the app by themselves; no more
  "Add Bella" code.
- **A phone near a dog passes its position on.** When the app is connected to a collar over
  Bluetooth and the base has not heard that collar over the mesh lately (two missed reports and a
  minute), the app sends the collar's report to the base every 30 seconds, with the phone's own
  position. The map, the collar's panel and the Log say "via Ken's phone".
- **An encrypted API for phones, documented with OpenAPI** (`docs/phone-api.openapi.json`, also at
  `/api/phone/v1/openapi.json` and `/api/phone/v1/docs` on the base). Every request and answer is
  encrypted and signed with a key of that phone's own (AES-256-GCM), so plain http is safe and a
  proxy can't read it; old or replayed requests are refused. Removing a phone on the base locks it
  out at once.
- **Its own port, 8100**, which serves the phone API and nothing else, so it can be forwarded from
  the internet without exposing the page (which has no login). In Home Assistant it is on by
  default under the app's **Network** settings; in Docker, map it as in `docker-compose.yml`.
- **Base URL** in Settings, under **Phone app away from home**: the address phones use from
  outside. Left empty, the base gives phones Home Assistant's URL (external, then internal) with
  the phone port, then this machine's address on your network, and warns when none of them works
  from the internet (Home Assistant Cloud only passes on Home Assistant itself).
- **The Connect app QR code has no readable text and no lasting key.** It is good once, for 10
  minutes. The app makes a fresh key pair, proves it read the code, and the base and the phone work
  out the phone's key together (ECDH); the phone's key for the collars comes encrypted in the
  answer. A photo of a used code is worthless; if someone uses a code first, the real phone is told
  the code was used, and the phone list shows it. Each phone shows when it was last in touch, and
  **New code** relinks one (after reinstalling the app, or for a phone linked by 0.19.7 to 0.19.9,
  which stays Bluetooth-only until then) without new keys on the collars.
- **Through Home Assistant's own address, with nothing to set up.** A small GeoCollar
  integration, which this app puts in Home Assistant and announces, passes the phone API on at
  `/api/geocollar/phone` on the address you already use for Home Assistant from outside (your
  reverse proxy's HTTPS URL, or Home Assistant Cloud). Restart Home Assistant once and add
  GeoCollar where it says Discovered. The app now asks to write to Home Assistant's config folder
  for this (its own `custom_components/geocollar` only).
- **Works behind a reverse proxy** such as Nginx Proxy Manager: a Base URL like
  `https://geocollar.example.com` (a proxy host to port 8100) or `https://ha.example.com/geocollar`
  (a custom location); the base finds its API behind such a path. DOCS.md has the steps.
- The phone must reach the base when it scans the code: be on the home Wi-Fi, or have the Base URL
  working.

## 0.19.9

- **Fix: "Method Not Allowed" when pressing Show the code under Connect app.** After updating to
  0.19.7 or later, a browser could keep showing the older page, whose Connect app asks the base
  in a way it no longer answers. The page is now always checked for changes, so an update shows
  at once, and the older page's Connect app works again: it links the phone to every collar too.
  If the panel still says "talks to this collar", reload the page once.

## 0.19.8

Lost collars keep checking for the base, and nothing puts them to sleep. New collar firmware; the
base app only has a new version number. Tested with the firmware's PC tests and the firmware
build, **not on a real collar**.

- **A check for the base every 5 minutes.** While a lost collar cannot reach the base, it no
  longer sends a report every 30 seconds that nobody hears (each one a transmission plus its
  retries). It checks for the base every 5 minutes instead, together with its help message on the
  public channel, directly or through the mesh. The Bluetooth name and the help message go on as
  before.
- **When the base answers, a fresh position.** The collar wakes its GPS, takes a fix and sends it
  to the base as soon as it has one, so the map shows where the dog is now, then goes back to a
  fix every minute and a report every 30 seconds.
- **Nothing puts a collar to sleep.** Besides Meshtastic's power saving (already turned off), the
  collar now turns off **Shutdown on battery after**, which switches it off once it has been
  unplugged that long, and changes the **Router** and **Router Late** roles, which sleep on an
  ESP32, to **Client Base**, which still relays. Power saving and the shutdown are also put right
  straight away when changed over the mesh, not only at the next boot.
- Flash collars again to get it.

## 0.19.7

One **Connect app** for the whole household. Base and phone app; no new collar firmware. Tested
with the base's and the app's own tests and in a desktop browser with simulated collars, **not on
a real collar or phone**.

- **A phone linked once reaches every collar on the base.** Press **Connect app** on any collar,
  scan the code, and the app lists all of the base's collars, each ready to connect to. Each
  collar gets its own key for the phone, made from the phone's key, so a key read out of one
  collar opens no other.
- **Collars added later** trust the linked phones as soon as they are added (or, for one found
  over USB or on the mesh, with their first report). The phone list says which phones do not
  list a collar yet; **Add Bella** next to a phone shows a code with the base's collar list and
  no key, which brings the app up to date and drops collars the base no longer has.
- **Remove** takes a phone off every collar. A base takes up to 4 phones.
- Phones linked by an older base stay on their one collar, marked "Rex only", until removed.
  Linking them again makes them reach every collar.
- The app needs this version to read the new code; an older app says the code is from a newer
  GeoCollar.

## 0.19.6

How often the collar takes a GPS fix inside the fence is now yours to set. New collar firmware
and base. Tested with the firmware's PC tests, the firmware build check and the app's own tests,
**not on a real collar**.

- **GPS fix inside the fence** (Rename, next to the collar's name): from 0, the GPS always on, to
  every 30 seconds. **3 seconds by default.** It holds while the dog is inside the fence, within
  35 m of the outermost band (where the beeping starts), and away from the home mode anchor. The
  collar's details show the value and whether the collar has it yet.
- **Big yards save battery.** From 35 to 100 m from the bands the interval rises with the
  distance, up to every 2 minutes; beyond 100 m it is every 3 minutes. (It used to be at most a
  minute.) A dog that bolts from past 35 m can reach the line before its next fix.
- **Use this everywhere inside the fence** (a tick box under the slider) keeps the slider's
  interval however far the dog is from the bands. It never applies to a dog past a line or lost:
  lost mode keeps its own pace.
- This replaces the collar's own pacing near the line (every 5 s). At 10 s or less the GPS never
  switches off, so the 3 s default uses more battery near the bands than before. Above 10 s it
  sleeps between fixes, which pays off only if it gets its fix back quickly after waking.
- Just past a line the collar still fixes at least every 5 s, and home mode keeps its own pace.
- **Lost dogs: a fix only when someone can get it.** While a lost collar's reports reach the
  base, directly or through other Meshtastic nodes, or the GeoCollar app is connected, it takes a
  fix every 60 s (was every 15 s, 30 s with the lost alert on). Otherwise its GPS is off, instead
  of 0.19.5's fix every 5 minutes; Meshtastic still looks about once an hour. The help message on
  the public channel then carries the last position the collar had, which can be old.
- **A fix for the app.** When the GeoCollar app connects, the collar takes a fix for it at once,
  unless it has one from the last 10 seconds.
- The base sends it to every collar, the default included, when each next reports. Firmware
  before 0.19.6 ignores it and keeps pacing itself. Flash collars again to get it.

## 0.19.5

A lost dog's collar saves its GPS while nothing can pass its position on. New collar firmware.
Tested with the firmware's PC tests and the firmware build check, **not on a real collar**: how
quickly the base's acknowledgements come back over a real mesh, and the current saved, have not
been measured.

- **Out of reach, fewer fixes.** While the dog is lost, if the base has not answered the collar's
  last 3 reports, over at least 2 minutes, and no phone with the GeoCollar app is connected, the
  collar takes a GPS fix every 5 minutes instead of every 15 to 30 seconds. That still keeps the
  position in the lost-dog help message (also every 5 minutes) current.
- **Back in reach, back to normal.** Anything from the base, straight from its radio or relayed
  by other Meshtastic nodes, counts: the acknowledgement of a report, a command, one of its
  broadcasts. The collar takes a fix at once and goes back to the usual lost-mode rate. The app
  connecting does the same.
- **Inside the fences nothing changes.** The collar enforces its fences on its own, so it keeps
  fixing as usual even when the base is switched off or restarting. Only a dog already lost is
  slowed.
- Flash collars again to get it. The base needs nothing new.

## 0.19.4

The base picks up a home moved in Home Assistant. A base change only: collars need nothing new.
Tested with the app's own tests, which move the home with a simulated collar.

- **Saving home mode asks Home Assistant for the home again.** Earlier the base asked Home
  Assistant for its home location once and kept that answer until the app restarted, so a home
  moved in Settings > System > General never reached the base. Now, after moving the home, save
  the **Home mode** card (Settings tab) and the base station's location follows, with no restart.
  The base does not keep checking in between.
- The home mode card, its map marker and range circle, and the distance checks against each
  collar's bands follow the new home. Simulated collars listen for the anchor there too.
- If Home Assistant can't be reached when you save, the last home it gave stands. An anchor you
  placed on the map, or a **Home location** set in the app options, stays where it is.

## 0.19.3

The collar looks at the GPS a second time before it corrects. New collar firmware. Tested with
the firmware's PC tests, the firmware build check and the app's own tests, which run simulated
collars. **Not on a real collar:** how soon the GPS hands over the second reading comes from
reading Meshtastic's code, not from measuring it.

- **A second look before a correction starts.** When a fix puts the dog in a band, the collar
  waits 1 second, takes a new GPS reading, and corrects only if the dog is still in a band. One
  reading on its own, such as a GPS jump, no longer beeps, vibrates or shocks. The two readings
  do not have to be the same position, only both in a band.
- **And before a correction steps up.** Going from beep to vibrate, or from vibrate to shock, is
  checked the same way, and the correction that is already going carries on meanwhile. A shock
  therefore takes two readings in the danger band, at least a second apart. If the two readings
  are in different bands, the milder band counts. A reading in a milder band, or clear of the
  bands, counts at once.
- While the dog stays in a band, beeps and vibrations repeat as before. Past the line every
  correction still stops at once.
- Near a line the GPS is on all the time, so the second reading comes about a second after the
  first. If the GPS was asleep (the dog reached a band faster than the GPS pacing allows for,
  pacing is off, or home mode's hourly check found the dog in a band), the collar wakes it, and
  the second reading can take about 5 seconds.
- **What it costs:** every correction starts at least a second later than before. A running dog
  covers 5 m or more in that time, so wider bands give it more warning.
- Simulated collars follow the same rule, and say in their events when they are waiting for the
  second look.
- Flash collars again to get it. The base and older collar firmware keep working together.

## 0.19.2

Collars that use less battery: leaner firmware settings, and a new home mode that turns the GPS
off while the dog is near the house. Tested with the firmware's PC tests, the firmware build
check, the app's own tests and simulated collars in a browser, not on a real collar: no current
has been measured yet. Details, with what each setting costs and saves, are in
[docs/hardware.md](../docs/hardware.md#battery-life).

- **Home mode** (Settings > Home mode). Pick what the collars listen for: **the base station's
  radio** over Bluetooth, or **a Bluetooth beacon** by its address, and how close counts as home.
  While a collar hears it that strongly for 20 s, and its last fix showed the dog inside and
  clear of every band, it turns its GPS off, with a fix about once an hour to check. Once the
  anchor has faded for 7 s the GPS comes back on and fixes as often as near the line. The GPS is
  most of a collar's battery, so a dog that spends most of its day indoors should run much
  longer. The card shows, for each collar, whether a running dog would have a fix again before
  it reaches the bands, and the collar list says "home, GPS off". Off until you turn it on.
  Needs this collar firmware; older collars ignore it.

- **Wi-Fi stays off.** A collar that still has Wi-Fi on (from Wi-Fi updates before 0.17.0) turns
  it off, saves that, and restarts once so Bluetooth can start. Wi-Fi kept the CPU at 240 MHz
  instead of 80 and stopped the lost beacon's Bluetooth name.
- **The screen stays dark.** It lights for 1 second, not 30, after a boot, a button press or a
  text message. A screen timeout set in the Meshtastic app is kept, other than the 30 s earlier
  versions set.
- **No relaying.** A collar with Meshtastic's default role, Client, now runs as Client Mute: it
  sends and receives its own messages as before but no longer repeats other nodes' packets. Other
  roles are left alone.
- **Slower Bluetooth advertising** while no phone is connected: every second, not every 30 to 60
  ms. Phones still find the collar within a second or two. The lost beacon is unchanged.
- **Meshtastic's power saving is turned off** if it was on. On an ESP32 it sleeps for minutes at a
  time, with the fence unwatched.
- **GPS fixes come as often as the pacing says.** Meshtastic holds the GPS on for up to 20 s after
  each lock before reporting the fix, so deep inside the fences a fix came every 80 s instead of
  60. The collar now allows for that. This costs a little GPS time; it is a fix, not a saving.

## 0.19.0

A log of where each collar has been, and a way to clear the path on the map. Only the base app
changed; the collar firmware is the same as in 0.16.0. Tested with the app's own tests and in a
browser against simulated collars, not on a real one.

- **Log tab**, between Collars and Settings. For the collar you pick it lists every report the
  base heard: the time, the GPS position, the state, the battery and the satellites, newest
  first, for the last hour, 24 hours, 7 days or everything. Beside it is a map with a point for
  each position, joined in order and coloured by state, over the collar's fences. A row and its
  point go together: click either to find the other. New reports are added as they come in.
- The base keeps the newest 20,000 reports of each collar in `/data/log`, which Home Assistant
  backups include. The log starts with this version: earlier reports are not in it. **Clear log**
  deletes one collar's log, and removing a collar deletes its log.
- **Clear path** on the Collars tab, under the selected collar's details, takes the dotted path
  behind the collar off the map. The log keeps its reports.
- On a phone the Log tab's map stays at the top of the screen while the table scrolls under it.
- The two maps keep the same background, satellite or street.

## 0.18.0

Flashing no longer starts with getting a build. Tested with the app's own tests and in a browser
against a simulated collar, not on a real one. The collar firmware itself is unchanged.

- **Flash gets the latest firmware by itself.** *Download latest build* is gone: pressing
  **Flash firmware** (on the base) or **Connect and flash** (from the browser) downloads the newest
  build first, unless the base already has it. Without a connection to GitHub it uses the newest
  build already on the base and says so in the log.
- **Check for firmware updates** replaces the build list. It only reports: the latest build, and
  which collars run older firmware. Such a collar also says so in its panel, and the Settings tab
  gets a dot.
- **Check automatically**: daily, weekly (the default), monthly or never. When an automatic check
  finds newer firmware for one of your collars, Home Assistant shows a notification, once per new
  firmware.
- Only a change to the collar firmware counts as an update. Every commit to the repository makes
  a new build, also one that only touches the base app, so builds now carry an ID of the collar
  firmware's source and the base compares that. For a collar flashed with an older build, the
  base asks GitHub for that ID once.
- **Advanced: flash another build** keeps the list of builds on this machine and *Build from
  source here*, for flashing something other than the latest.

## 0.17.0

Updates over Wi-Fi are gone, and flashing from the browser now copes with a collar that has to be
reset by hand. Only the base app changed; the collar firmware is the same as in 0.16.0. Tested
with the app's own tests and in a browser against a simulated collar, not on a real one.

**Wi-Fi updates removed**

- Collar firmware is flashed over USB only: on the base, or from the computer you are using. The
  Wi-Fi button, the **Collar to update** picker, the saved network and the add-on option
  **Network to search for collars being updated** are gone. The app no longer asks Home Assistant
  for network details, so the add-on needs one permission fewer.
- The app no longer writes Meshtastic's update loader to a collar. A full install erases one left
  by an older version; after an update it stays, unused.
- A Wi-Fi network saved by an older version is forgotten when the app starts, in the data file
  and in its backup. Collars that were updated over Wi-Fi still hold that network's name and
  password, so **Collar firmware** offers **Remove it from the collars** once: the base asks each
  collar over the mesh and blanks the network where it is still there. Such a collar restarts
  once. A collar out of range is asked again next time.

**Flashing from the browser**

- After a flash the page no longer assumes that the collar restarted. It waits until the collar
  answers and then starts the setup by itself. A panel says what to do meanwhile: press the
  collar's RST button if it has not started, and press **Continue setup** to pick the collar
  again if the browser treats it as a new device.
- If the browser loses the collar when it restarts during the setup, a **Reconnect** button asks
  for it again and the setup carries on.
- **Set up only** checks that the collar answers first, and shows the same panel if it does not.
- Fixed: with two Meshtastic devices on the same computer, the page could reconnect to the other
  one after the collar restarted, and the rest of the setup, lock included, would have gone to
  it. The page now leaves alone every device it could already use, and the base stops when the
  device that answers has a different key. The base also refuses to set up its own radio.
- Fixed: skipping the setup and flashing again straight away could fail because the port was
  still closing.

**Flashing on the base**

- When the flashing tool could not restart the collar, the setup says to press RST and waits up
  to three minutes instead of one.
- A collar that comes back under another port name after a reset (ttyACM1 instead of ttyACM0) is
  found by its USB serial number.

## 0.16.0

A line-by-line review of the collar firmware, the base app and the page, and a new layout. Update
the collars too (over Wi-Fi or USB): most of the fixes are in the collar firmware. The base still
works with collars on 0.15. The firmware changes pass the PC tests and compile; they have not
been run on a collar yet.

**New layout**

- The page has two tabs. **Collars** is the map, the collar list, the selected collar, its
  fences and property lines. **Settings** holds the base radio, adding a collar, your contact
  details and collar firmware, side by side on a wide screen.
- Collar firmware has its own **Collar to update** picker, so you no longer select the collar on
  the map first. A radio problem shows at the top of the Collars tab, and the radio badge opens
  Settings.

**Collar firmware: fixed**

- Corrections could start up to a second late and be cut short by as much. With the default
  one-second correction that could leave a single short pulse, or none. A correction now starts
  at once and runs its full length.
- The collar took its position from Meshtastic's stored position, which can also come from a
  phone app sharing its location, a fixed position, or the last position before a restart. It now
  checks fences only against fixes from its own GPS.
- After 15 minutes without a GPS lock Meshtastic rests the GPS for 15 minutes to an hour, so a dog
  coming back out from under a roof could be unfenced for that long. With fences loaded the
  collar keeps the GPS searching.
- **No GPS fix** is now reported and shown: in the collar list, on a greyed marker at the last
  known position, and in the collar's panel. The trail only gets real fixes, and a collar that
  restarts indoors stays on the map where it last was.
- A correction the fence started stops the moment a fix puts the dog past the line, not when
  its time is up. One you send from the page plays out.
- The hardware switch now also blocks beeps, vibrations and shocks sent from the page.
- A stuck or failed transmitter no longer holds the collar up; it gives up on that correction
  and logs why.
- The collar reports about 15 seconds after it starts, not a whole report interval later.
- Your own GPS interval is put back properly when a collar has no fences. Before, a shutdown
  could save the collar's own fast interval in its place.
- At most one write to flash per message from the base (a command used to write twice), and
  none when nothing changed. Settings read back from flash are checked against the ranges the
  firmware relies on.

**Security**

- Sending a collar the fences it already has no longer restarts its shock limits or lost alert,
  so a recorded fence message cannot be replayed to reset them. An older fence chunk can no
  longer interrupt a newer set that is still arriving.
- The dog's name, your contact details and the report rate now carry a sequence number, like
  commands do, so a recording cannot put old ones back. Once a collar on 0.16 has had numbered
  messages from this base, a base on an older version can no longer change those settings on it.
- The base refuses changes that come from another website open in your browser. The page has no
  login of its own, so before this a malicious page could have sent commands to the base.
- Building firmware from source accepts only a branch or tag of the configured repository, not
  an unmerged pull request.
- The base checks node IDs, names, correction levels and durations, and malformed fences, and
  answers with a clear error.

**Battery**

- The collar's screen turns off after 30 seconds, not Meshtastic's 10 minutes after every button
  press or text message on the mesh. A timeout you set in the Meshtastic app is kept.
- Fewer writes to flash.
- Found but not changed, because each needs a decision or a test on a collar: on the Wireless
  Tracker the GPS chip is powered all the time whatever the fix interval (see "Battery" in the
  documentation for a setting that can switch it off between fixes); Meshtastic's light sleep;
  and the collar relaying other people's mesh traffic.

**Base**

- The data file is written more safely, with an hourly backup beside it. A file damaged by a
  power cut no longer stops the app from starting.

## 0.15.0

Needs the new collar firmware (update the collars over Wi-Fi or USB).

- **Report rate**: **Rename** now has a slider for how often the collar reports its position, from
  every 30 s to every hour (10 minutes by default). While lost, a collar still reports every 30 s.
  The collar's panel shows the rate, and a collar out of reach gets it with its next report.
- The collar takes the dog's name as its **Meshtastic name** (short name: initials, or the first
  four letters), so it shows as the dog in the Meshtastic app and on other nodes. Collars that
  already have the dog's name rename themselves after the firmware update. USB setup uses the
  same short name.

## 0.14.6

- Fixed: a collar added by **Set up only** got its first message before the base had given its
  radio the collar's key, so that message failed (PKI_FAILED). The key now goes first, the radio
  gets a moment to take it, and the base then talks to the collar straight away instead of at its
  next hello.
- PKI_FAILED (how Meshtastic 2.7 says it has no key for the collar) now makes the base give its
  radio the key again and ask the collar for it, and the collar's panel explains it.

## 0.14.5

- Fixed: a collar set up over USB could keep saying hello and never report. The base's radio can
  only send a collar encrypted messages once it has the collar's public key, and a collar set up
  on Meshtastic 2.8 has a new key and node ID that the radio hadn't heard yet. Setup now gives the
  radio the collar's key (marked verified, so a NodeInfo on the air can't replace it), and the
  base accepts reports only with that key. **Set up only** on a collar already locked to this base
  does this too. For a collar set up by hand, the base swaps NodeInfo with it when it says hello.
- A collar's panel says why the base's last message to it failed, such as no public key for it
  or no acknowledgement.

## 0.14.4

- Fixed: **Set up only** failed with "the collar restarted without these settings: the base's
  key, lock". The collar lost the lock when it came right after the Bluetooth change, in the same
  boot. Now Bluetooth and the lock each get their own restart, the lock is written once more if it
  still didn't stick, and the check after the restart covers Bluetooth too. Setup takes about a
  minute.

## 0.14.3

- Fixed: **Set up only** said it worked but changed nothing on the collar. Two things in
  Meshtastic 2.8 broke it. Setting the region on a fresh collar makes its key and changes its
  node ID to match, so every later setting went to the old ID and was dropped. And locking the
  collar (managed mode) blocked the final save. Setup now sets the region first and reconnects,
  saves each setting as it goes, locks last, then reconnects after the collar restarts and checks
  that everything stuck.
- A collar whose node ID changes during setup keeps its name, fences and history under the new ID.
- After an update (not a full install), the ID read from the chip no longer adds a collar: on
  Meshtastic 2.8 it isn't the node ID of a set-up collar. Setup finds the real one.
- Setting up from this computer's browser keeps going when the collar restarts during setup.

## 0.14.2

- **Set up a collar from this computer's browser**: under Collar firmware, **USB on this computer**
  now has **Set up only**, and **Connect and flash** sets the collar up afterwards when "Then set
  it up for this base" is ticked. The page relays the collar's USB serial port to the base app
  over a WebSocket, and the base runs the same setup as on its own USB. The connection is accepted
  only through Home Assistant's sidebar or from the page on the app's own address, because it
  carries the base's channel keys.

## 0.14.1

Needs the new collar firmware for the collar's name.

- Fixed: a collar set up over USB could stay silent. A collar reports only to a base that has
  talked to it, and the base's first message went out while the collar was restarting. Now the
  base answers a hello from a collar it already has, and the collar starts reporting.
- A freshly installed collar names itself "GeoCollar" plus the end of its node ID (instead of
  Meshtastic's "Meshtastic c3d4"), so you can tell it runs GeoCollar, until the base names it
  after the dog. Its hello is logged at info level.
- A collar that hasn't reported yet says why in its panel: not heard at all (not set up, or out of
  range), heard but not trusting this base, or heard and answered.

## 0.14.0

- **Change the base radio's settings from the page**: name, region, preset, hop limit and the
  primary channel (keep it, public default, or a new private key), plus a public LongFast channel
  for lost-dog messages. Under **Base radio**, choose **Change settings…**.
- Collars move with the base: each collar is checked first (nothing changes if one doesn't
  answer, unless you choose to leave it behind), gets the new settings over the mesh, and the base
  changes last. This works on collars locked to the base. Each moved collar shows as waiting until
  it reports on the new settings, and a collar left behind says how to set it up again.
- If the base fails to take the settings after the collars moved, **Finish the change** applies
  the same settings, including any new channel key.
- The base radio panel now says when a public channel is on a private channel's frequency, where
  strangers won't hear lost-dog messages.

## 0.13.0

Security review. Needs the new collar firmware, and the base and collars must be updated
together: older collars ignore the new command format's extra bytes, but the new firmware refuses
commands from an older base.

- Lock collars to their base: setting a collar up over USB now turns on Meshtastic's managed mode
  (by default), so no other base, phone or computer can change its settings without a full,
  erasing install. It also replaces Meshtastic's default Bluetooth PIN with a random one, shown
  in the collar's panel, and turns off the old shared-channel admin.
- No replays: commands carry a growing sequence number and the collar refuses old ones; it also
  refuses fence sets older than the ones it has. The base starts new fence versions after the
  one the collar reports, so a reinstalled base catches up.
- No spoofed reports: the base accepts status reports only from collars you added, only when
  PKI-encrypted, and only from the key it first saw from that collar. Before, any node could
  send a report and appear as a collar.
- Parcel names from imported files are shown as text in map tooltips (they could carry HTML).
- New-collar hellos are capped at 20 and written at most every 30 s per collar.
- Stricter checks on the "Set up only" port and on git refs for building from source.

## 0.12.1

- **Base radio** panel (click the radio badge): how the base radio is connected, its node,
  firmware, region, preset and channels, and warnings for anything that stops collars working
  (no region, firmware before 2.5, no public key, ham mode). Setup steps when no radio is set.
- Docs: how to set up the base radio, and USB versus network.

## 0.12.0

- Shock can now be turned on for real collars: **Turn shock on…** at the top of a collar's panel,
  with a level (1 to 30 of 99) and a confirmation tick box. The collar saves it and reports it
  back; the per-escape and per-hour limits still apply. **Turn shock off** needs no confirmation.
  Needs the new collar firmware. Replaces the simulator's own shock tick box.

## 0.11.0

- Address search on the map (top right): type an address or place and press Enter. Looked up
  with OpenStreetMap's Nominatim through the base.
- The map starts at your Home Assistant home location (Settings > System > General) when there
  are no collars to show, and a ⌂ button under ◎ goes back there. Outside Home Assistant, set
  `GEOCOLLAR_HOME` (or the **Home location** option) to "latitude, longitude".

## 0.10.0

- New collars find themselves. Flashing over USB (on the base or from this computer) reads the
  collar's Meshtastic node ID from its chip and adds it, named after the dog. On the base, it can
  then set the collar up too: trust this base (admin key), copy the base's LoRa settings and
  channels, keep Bluetooth on, and name the node. **Set up only** does that for a collar that
  already runs GeoCollar.
- Collars with the new firmware that no base has adopted say hello on the mesh; they show up under
  Collars as **New**, ready to add.
- The base's public key is shown under **Add a collar**, with a Copy button.
- Copy fences (and pulse settings) from another collar, then send them.

## 0.9.0

- Lost-dog beacon. Collars are named after the dog (Rename next to the name), and a new **If a
  dog gets lost** section holds your name and phone. 90 s after a dog goes past a line, its collar
  shows up on Bluetooth as "Rex is lost 5551234567" (90 s on, 90 s off), posts "Please help get
  Rex home. Call …" on the public Meshtastic channel every 5 minutes, and halves its GPS rate,
  until it is back inside or you press **Silence lost alert**. Needs the new collar firmware, with
  Bluetooth left enabled in Meshtastic.

## 0.8.1

- Metres / feet toggle at the top of the page, remembered per browser (feet by default in the
  US). Covers band widths, set-backs, side lengths, distances from the line, GPS notes and the
  simulator. The collar still works in whole metres, so band widths in feet round to the
  nearest metre.

## 0.8.0

- Property lines: click parcels to select one or more (neighbouring lots merge into one
  outline), then make a keep-in zone set back from the property line, either by the same
  distance all round or by a different distance for each side. The sides are numbered on the
  map and named by the way they face. A dotted line previews the perimeter as you change it.

## 0.7.1

- Fix importing a whole-county parcel file ("Maximum call stack size exceeded"). Large files now
  keep the 500 parcels nearest the selected collar, or the middle of the map.

## 0.7.0

- Property lines: import parcels from your county's GIS site as GeoJSON, KML or a shapefile
  (zipped, or the .shp, .dbf and .prj files together; reprojected from the .prj). They show as
  dashed outlines that zones snap to while drawing. Click one to make it a keep-in zone,
  simplified to the collar's 32-corner limit.

## 0.6.0

- Firmware panel: download the latest collar firmware built by CI, or build it from source on
  this machine, then flash a collar over USB (plugged into this machine or into the computer
  you are browsing from) or over Wi-Fi.
- Wi-Fi updates use Meshtastic's own OTA loader. The first install must be over USB, which puts
  the loader on the collar; after that the base can update it over the home Wi-Fi network.
- Shock label: when shock is off on the collar, the danger band row says it vibrates instead.

## 0.5.0

- Band colours: attention light blue, warning yellow, danger red.
- Repeat beep and vibrate every 2 to 10 seconds while the dog stays in a band.
- Past the line the collar stops all corrections, and stays quiet until the dog is back inside
  and clear of every band. Needs the matching collar firmware.

## 0.4.0

- Each zone now has three bands inside its line: danger (shock), warning (vibrate) and attention
  (beep), each with its own width. The danger band can be turned off per zone, so that zone never
  shocks. The map shades each band in its own colour.
- Needs collar firmware with protocol v2; older collars ignore the new messages. Fences saved
  before this version are converted (their warning distance becomes warning + attention).
- GPS accuracy note and checks for bands narrower than the GPS error or covering the whole zone.

## 0.3.0

- Simulated collars for trying fences without hardware: place one on the map, let it stay,
  wander or walk to a point at a chosen speed, with GPS error. It follows the collar firmware's
  fence rules and lists the beeps, vibrations, shocks and lost-mode changes it would make.

## 0.2.2

- Fix the street map showing "Access blocked" inside Home Assistant: send a referrer with
  map tile requests, which OpenStreetMap requires.

## 0.2.1

- Fix the Home Assistant build: always build on python:3.12-slim instead of Home Assistant's
  default Alpine base, which has no Python.

## 0.2.0

- Draw, edit and delete keep-in and keep-out zones on a satellite or street map, with checks
  against the collar's limits before sending.
- Every collar's last position and the selected collar's recent track on the map.
- Reconnects to the Meshtastic node automatically, and shows why it is not connected.
- Home Assistant: sidebar panel, option descriptions, watchdog, icon and documentation.

## 0.1.0

- First skeleton: collar list, basic fence drawing, manual commands.
