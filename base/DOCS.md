# GeoCollar base

Draw geofences for your Meshtastic dog collars, send them over the mesh, and watch where each
dog is. The page opens from the **GeoCollar** entry in the Home Assistant sidebar.

The page has three tabs. **Collars** is the everyday view: the map, the list of collars, the
selected collar with its commands, its fences, and property lines. **Log** is where a collar has
been: its reports with the time and the GPS position, and a map of them. **Settings** holds what
you set up once and seldom touch: the base radio, adding a collar, your contact details for a
lost dog, and collar firmware.

## What you need

- A Meshtastic node for the base station (any board running stock Meshtastic), either plugged
  into the Home Assistant machine by USB or on your network over Wi-Fi or Ethernet.
- One or more collars running the GeoCollar firmware, on the same Meshtastic channel settings
  as the base node. The base flashes Heltec Wireless Trackers itself. An AIO collar is flashed by
  hand from its CI build (see [firmware/aio_collar/README.md](https://github.com/deathvenom-qvp/Mesh_GeoCollar/tree/main/firmware/aio_collar)) and then set up from the
  base with **Set up only** (board v0.13; the same firmware runs on v0.12). Fit its LoRa and 2.4 GHz antennas to the
  RAK3112 module's own sockets before you power it.

## Setting up the base radio

The base radio is an ordinary Meshtastic node running stock Meshtastic 2.5 or later (2.8 is
best): a Heltec V3, a LilyGO T-Beam, a RAK WisBlock, a Station G2 and so on. It does not run
GeoCollar firmware. Before connecting it to this app:

1. Flash stock Meshtastic with the [Meshtastic web flasher](https://flasher.meshtastic.org).
2. In the Meshtastic phone app (or [client.meshtastic.org](https://client.meshtastic.org)), set the
   **LoRa region** for your country. Leave the preset at the default (LongFast) unless you have a
   reason to change it; collars get the same settings.
3. Leave the channels at the default. You can change them later from this app (see below), which
   also moves the collars.
4. Put the antenna as high as you can. The base's range is the yard you can cover.

**USB or network?** USB is the better choice: plug the radio into the Home Assistant machine with
a data cable. It is powered, needs no Wi-Fi setup, and keeps working if Wi-Fi drops. Use the
network instead when the Home Assistant machine sits somewhere with poor radio range (a basement or
a rack): put the radio by a window or in the attic on Wi-Fi or Ethernet (port 4403, Meshtastic's
network API, which is on whenever Wi-Fi or Ethernet is enabled). On ESP32 boards, turning on Wi-Fi
turns off Bluetooth, so you configure the node over the network from then on. Meshtastic also
turns Bluetooth off on ESP32 boards while a program is connected by USB, as the base is, so collars
can use an ESP32 base radio as their home anchor in neither case: use an nRF52 radio (such as a
RAK4631 or T-Echo) as the base, or a beacon.

Once connected, click the radio badge at the top of the page (or open the **Settings** tab) to
see, under **Base radio**, the radio's node, firmware, region, preset and channel, and any problem
that would stop collars working, such as no region set or firmware too old. A problem with the
radio also shows at the top of the Collars tab.

### Changing the base radio's settings

On the **Settings** tab, under **Base radio**, choose **Change settings…** to change the radio's name, region, preset,
hop limit or primary channel. The base and every collar must share the region, preset and
channels, or they stop hearing each other, and a collar locked to this base can only be changed by
the base over the mesh. So when one of those changes, the app:

1. asks every collar for a reply, and changes nothing if one doesn't answer (bring it in range, or
   tick **Change anyway** to leave it behind);
2. sends each collar the new settings over the mesh, and it restarts on them;
3. changes the base radio last. It restarts too, and the app reconnects within a minute.

Each moved collar shows "Waiting for its first report" until it is heard on the new settings. A
collar left behind can't hear the base: plug it into the base or this computer and use **Set up
only** under Collar firmware
(after a full install, if it is locked to this base). The name and hop limit only affect the base.

If the base radio fails to take the settings after the collars have moved, the panel shows
**Finish the change**, which applies the same settings (including any new key) to the base.

**Channels.** The primary channel can stay as it is, go back to the public default (anyone nearby
can read it), or get a new private key. Tick **Keep a public LongFast channel** so lost-dog
messages still reach strangers' radios. Leave a private channel's name empty: radios pick their
frequency from the primary channel's name, and a blank name keeps the default LongFast frequency,
which is the one strangers listen on. With a named channel, lost-dog messages reach only radios
set up like yours.

## Configuration

Set **one** of these on the **Configuration** tab, then restart the app:

| Option | Use it when | Example |
| --- | --- | --- |
| Meshtastic node (USB) | the node is plugged into this machine | `/dev/serial/by-id/usb-Silicon_Labs_CP2102_...` |
| Meshtastic node (network) | the node is on Wi-Fi or Ethernet | `192.168.1.50` |

Pick the USB device from the list rather than typing `/dev/ttyUSB0`: the `/dev/serial/by-id/`
names stay the same after a reboot. A network node must have Meshtastic's network API on
(port 4403, the default when Wi-Fi is enabled).

Only one program can use a node at a time, so don't point another Meshtastic tool or
integration (including Home Assistant's own Meshtastic integration) at the same node while this
app runs. Over the network, a Meshtastic node also serves only one client at a time. If the node is unplugged or rebooted, the
app keeps retrying every 30 seconds; the badge at the top of the page shows whether the radio is
connected, and hovering it shows the last error.

## Pairing a collar

The easy way: plug the new collar into the base machine, open the **Settings** tab and, under
**Collar firmware**, pick **USB on base**, type the dog's name, leave **Then set it up for this base** ticked and press **Flash firmware** (or
**Set up only** if it already runs GeoCollar). The base learns the collar's node ID from it,
adds it, puts the base's public key in the collar's admin keys, and copies the base's LoRa
settings and channels to it.

**From the computer you're using** (Chrome or Edge, with the page opened over HTTPS): plug the
collar into this computer, pick **USB on this computer**, and press **Connect and flash** (with
**Then set it up for this base** ticked) or **Set up only**. The setup is the same as on the
base's USB: the page passes the collar's serial port through to the base app, which does the
work.

**After flashing from the browser, the collar has to restart**, and often it does not do so by
itself: a collar that was put into download mode with its buttons stays there until someone
presses **RST**. The page does not assume either way. It shows a panel and waits until the collar
really answers, then starts the setup by itself. If nothing happens within about 10 seconds,
press the collar's RST button once (or unplug it and plug it back in). Some browsers then treat
the restarted collar as a new device that the page may not use: press **Continue setup** and
pick the collar in the browser's list. The same can happen when the collar restarts during the
setup; the page then shows a **Reconnect** button. **Skip the setup** leaves the collar flashed
but not set up; press **Set up only** later.

On the base's own USB the app waits for the collar the same way and, if the flashing tool could
not restart it, asks you to press RST. A collar that comes back under another port name is
followed there.

Plug in one collar at a time. The page leaves alone every other device it was allowed to use
before, and the base stops the setup if a different device answers after a restart, but with two
blank collars on one computer neither can tell which is which.

A collar running GeoCollar that no base has adopted says hello on the mesh every minute for 15
minutes after it starts, then every 15 minutes. If the base hears it (same LoRa settings and
primary channel), it shows on the Collars tab as **New**, with an **Add** button. A collar on the base
that says hello hasn't heard from the base yet; the base answers it, and it starts reporting.

**How to tell it runs GeoCollar.** A freshly installed collar names itself **GeoCollar** and the
last four hex digits of its MAC address (for example "GeoCollar c3d4"; on a fresh install that is
also the end of its node ID, which Meshtastic 2.8 changes during setup, as below) until the base
names it after the dog; otherwise it looks like stock Meshtastic (same version number) in the Meshtastic app. Its
serial log says "GeoCollar: ready" at start. A fresh install has no LoRa region, so it can't
transmit anything until it is set up: use **Set up only** (or set the region and the base's key by
hand). Until a collar reports, its panel says what it is waiting for.

Setting the region on a fresh collar makes its key, and Meshtastic 2.8 then changes its node ID to
match; the setup follows it and keeps the collar's name and fences. The collar restarts twice
during setup (once for Bluetooth, once for the base's key and the lock), so it takes about a
minute. The setup ends by reconnecting and checking that its settings stuck.

Setup also gives the base's radio the collar's public key. The radio can only send the collar
encrypted messages once it has that key, and it is marked as verified, so a NodeInfo from another
node can't replace it; the base also accepts reports only when they carry that key. **Set up only**
on a collar that is already locked to this base does just this part. A collar set up by hand gets
its key to the base over the air: when it says hello and the base's radio doesn't know its key, the
base swaps NodeInfo with it. If the base's messages to a collar fail, its panel says why.

By hand, collars only obey messages from base nodes they trust:

1. In the Meshtastic app, open the base node and copy its **public key** (Settings > Security).
2. On each collar, paste that key into **Admin key** (Settings > Security) and save.
3. In GeoCollar, on the **Settings** tab under **Add a collar**, enter the collar's node ID (for
   example `!a1b2c3d4`, shown in the Meshtastic app's node list).

## Name and report rate

**Rename** next to a collar's name sets the dog's name and how often the collar reports its
position, from every 30 seconds to every hour (10 minutes unless you change it). More often uses
more battery and airtime. While a dog is lost, its collar reports every 30 seconds whatever the
setting (every 5 minutes while it cannot reach the base, see [If a dog gets lost](#if-a-dog-gets-lost)). The collar also takes the dog's name as its Meshtastic name ("Rex", short name "REX"), so
it shows as the dog in the Meshtastic app and on other nodes. If the collar is out of reach, it
gets the change when it next reports. Both need collar firmware from 0.15.0 on; older collars keep
reporting every 10 minutes and keep their Meshtastic name.

The same form sets **GPS fix inside the fence**: how often the collar takes a fix while the dog is
inside the fence, within 35 m of the outermost band, and away from the home mode anchor, from 0
(the GPS always on, a fix every second) to every 30 seconds. 3 seconds unless you change it. A dog
running at 6 m/s covers up to 18 m between fixes at 3 s and 180 m at 30 s: keep it short unless
the bands are wide. Further from the bands, in a big yard, the collar waits longer to save
battery: from 35 to 100 m in step with the distance, up to every 2 minutes, and every 3 minutes
beyond 100 m. That is a choice for battery over coverage: a dog that bolts from 40 m out can
reach the line before its next fix, and gets no correction on the way. Tick **Use this everywhere
inside the fence** to keep the slider's interval however far the dog is from the bands (more
battery in a big yard); it never applies once the dog is past a line or lost. At 10 seconds or less the GPS
never switches off, which uses the most battery; above 10 s it sleeps between fixes, which saves
something only if it gets its fix back quickly after waking (see
[Battery life](../docs/hardware.md#battery-life)). Past a line the collar fixes at least every
5 seconds whatever this says; lost mode and home mode keep their own pace. Needs collar firmware
0.19.6 or later. Collars on older firmware ignore it and pace their GPS themselves (every 5
seconds near the line, up to a minute deep inside); with 0.19.6 a collar the base has not sent
it yet uses 5 seconds within 35 m and the same slower steps further in.

**A GPS fix needs 12 satellites or more.** A fix from fewer is ignored entirely, as if there were
none: no position, no beep, vibration or shock, no change of state, and after a while the collar's
card says the fix was ignored and the map shows the last good position. 12 is strict: under trees,
next to the house or with the collar upside down a fix often has 8 to 11 satellites, and **while
fixes are ignored the collar cannot tell that the dog has left**, and a lost dog's position stops
moving. The Sats column on the Log tab shows what each collar gets. Needs collar firmware 0.19.11
or later; older collars use 5, and the base ignores the positions they send from fewer than 12.
Home mode needs no fix at all: a collar that hears its home anchor turns the GPS off whatever the
satellites (collar firmware 0.19.14 or later). A collar that hears its home anchor at that strength
shows as **In Bluetooth Range** on the Map and Log tabs and in the phone app, from the first reading
(collar firmware 0.19.16 or later; older collars only once home mode has turned the GPS off). Its
card has a **Home anchor** row with the latest signal strength the collar heard, against the
threshold you set, so you can see how close "home" is.

## When a collar has no GPS fix

Indoors, under a metal roof or in a car a collar can lose its GPS fix. It then cannot tell where
the dog is, so it cannot correct. From collar firmware 0.16.0 on it says so: the collar shows
**no GPS fix** in the list, its marker turns grey and stays at the last position it had, and its
panel says "No fix now". The trail on the map only gets points from real fixes. The collar tells
the base when the fix goes and when it comes back (at most one such report in 5 minutes), and
reports within about 15 seconds of being switched on.

While a collar with fences has no fix it keeps its GPS searching all the time, so the fence works
again within about a minute of the dog coming back under open sky. Stock Meshtastic would give up
after 15 minutes and then look again only every 15 minutes to an hour. On the Heltec Wireless
Tracker this costs no extra battery, because that board's GPS is powered whenever the collar is on
(see Battery below).

The collar only ever uses fixes from its own GPS. A position shared with it by a phone running
the Meshtastic app, or a fixed position set in its Meshtastic settings, is ignored.

## Where a collar has been

On the **Collars** tab the selected collar has a dotted path behind it on the map: its last 120
positions. **Clear path**, under the collar's details, takes that path off the map. A new one
starts with the collar's next position. Clearing the path leaves the log alone.

The **Log** tab lists every report the base has heard from a collar: the time, the GPS position
(latitude and longitude), whether the dog was inside, near the line or outside, the battery and
the number of satellites. Pick the collar and how far back to look: the last hour, 24 hours,
7 days, or everything. The newest report is at the top, and new ones are added as they come in.
A report made without a GPS fix says **No GPS fix** and has no position, one whose fix had fewer
than 12 satellites says **Fix ignored (N satellites)**, and one from a collar at home with its GPS
off says **GPS off** (its position would only repeat the last fix). **See the log**, next to
Clear path, opens the Log tab on the selected collar.

The map beside the table has a point for each position, joined in the order they came and
coloured by state, over the collar's fences. The largest point is the newest. Click a row to see
its point, which gets a ring and a card with the details, or click a point to find its row. With
the table focused, the up and down arrow keys step through the positions. On a phone the map
stays at the top of the screen while the table scrolls under it, and the table shows the time,
the position and the state; the battery and the satellites are on the card.

The base keeps the newest 20,000 reports of each collar, which is more than four months at one
report every 10 minutes. The page shows up to 2,000 at a time, the newest of the time you picked.
**Clear log** deletes that collar's log for good, after asking. Removing a collar deletes its log
too. The log starts with version 0.19.0: reports from before it are not in it.

## Battery

What uses the collar's battery: the processor and Bluetooth, the GPS, the radio listening for the
mesh, and the screen's backlight while it is lit.

- **Screen.** The collar's screen turns off 30 seconds after it starts or its button is pressed.
  Meshtastic's own default is 10 minutes, and every text message on the mesh lights it again, so
  on a busy public channel the backlight could be on most of the time. A timeout you set yourself
  in the Meshtastic app is kept.
- **Reports.** Each report is a radio transmission. Every 10 minutes is a good default; every 30
  seconds costs noticeably more.
- **Lost alert.** While a dog is lost the collar reports every 30 seconds (every 5 minutes while
  the base is out of reach) and advertises on
  Bluetooth, which drains it faster. Silence the alert once you have the dog.
- **GPS.** Deep inside its fences a collar takes a fix every 2 to 3 minutes; within 35 m of the
  bands it checks every 3 seconds (or as set). On the Heltec Wireless Tracker that saves little: the board has one power switch
  for the GPS and the screen together, Meshtastic leaves it on, and so the GPS chip runs whenever
  the collar is on. Meshtastic can be told to switch it (the Position setting **GPS EN GPIO**, 3 on the
  Tracker V1.1), which turns the GPS off between fixes while the dog is deep inside, and the
  screen with it. That is untested with GeoCollar: the GPS may need most of a minute to find
  itself again each time, so try it with the dog on a lead and watch how often fixes arrive
  before relying on it.
  The AIO collar's GPS has a power switch of its own (on its hat), so there the GPS is off between
  fixes without any setting.

## If a dog gets lost

Give each collar the dog's name (**Rename** next to the collar's name) and, on the **Settings**
tab, fill in **If a dog gets lost** with your name and phone number. The base sends both to every collar.

When a dog has been outside its fences for 90 seconds, its collar starts asking for help:

- It shows up on Bluetooth as "Rex is lost 5551234567" for 90 seconds, then goes quiet for 90
  seconds, and repeats. Anyone scanning with a phone (a Bluetooth scanner app, or the Meshtastic
  app's device list) sees the name.
- Every 5 minutes it posts a plain text message on the public Meshtastic channel: "Please help get
  Rex home. Call Ken 555-123-4567. Last seen 40.12345,-75.12345".
**GPS while lost.** A lost dog's position is only useful if something can pass it on. While the
base answers the collar, directly or through other Meshtastic nodes, or a phone with the
GeoCollar app is connected to it, the collar takes a GPS fix every minute. Once the base has not
answered its reports for 2 minutes and no app is connected, the GPS goes off (Meshtastic still
looks about once an hour), and the collar stops sending a report every 30 seconds that nobody
hears. Instead, every 5 minutes, together with the help message, it checks whether it can reach
the base, directly or through the mesh. The moment the base answers (that check, or anything else
from the base getting through), the collar takes a fix and sends it to the base straight away, so
the map shows where the dog is, and goes back to a fix every minute and a report every 30 seconds.
It takes a fix at once when the app connects, too. The cost: the help message on the public channel carries the
last position the collar had, which can be old, and the collar notices the dog has come home
only once it is back in reach of the base. This applies only once the dog is outside its fences:
inside, the collar keeps fixing as usual whether or not it can reach the base, because it
enforces the fences on its own.

When the GeoCollar app connects, the collar takes a fix for it straight away, whatever state it is
in, unless it has one from the last 10 seconds.

It stops when the dog is back inside, or when you press **Silence lost alert**. Silenced, it
stays quiet until the dog has been home and gets out again.

For this to work, keep **Bluetooth enabled** in the collar's Meshtastic settings (the collar
borrows Meshtastic's Bluetooth; with it disabled, nothing is advertised), and keep the default
public channel (LongFast with the default key) on the collar, at least as a secondary channel.
Without a public channel, the message goes on your primary channel and only your own nodes can
read it. Your phone number goes out in the clear to anyone nearby, which is the point.

When the base hears that a collar has gone into lost mode, Home Assistant shows a notification,
once each time the dog gets lost. In Docker there is nowhere to show it: the base only writes a
warning to its log.

## The phone app

The GeoCollar phone app (Android and iOS) shows where each dog is in two ways: from this base,
over your home network or the internet (see [Seeing the dogs away from home](#seeing-the-dogs-away-from-home)),
and straight from a collar over Bluetooth, from a few dozen metres, with no mesh and no internet.
It is for the walk to fetch a dog that got out: it shows the collar on a map next to you, with the
distance and direction, and it can mute the lost alert once you have the dog. Installing it is
described in the repository's [app/README.md](https://github.com/deathvenom-qvp/Mesh_GeoCollar/tree/main/app#install).

To link a phone:

1. Select any collar and press **Connect app** in its **Phone app** panel. Say whose phone it is.
2. A QR code appears. Have the phone on your home Wi-Fi (or able to reach the Base URL), and in
   the app tap **Add a collar** and point the phone at the code. If the camera cannot be used,
   **Copy the code as text** and paste it into the app. The phone fetches its keys from the base
   with the code, and the app lists every collar on the base.
3. The base sends each collar its key for the phone with the collar's next report. A collar's
   panel says "Waiting for Rex to confirm" until that collar has it, then "Rex has this list".
   The app says so too if it reaches the collar first.
4. The first time the phone connects to a collar, it asks for that collar's Bluetooth PIN. For a
   collar set up from the base that is the PIN in the collar's panel, and the app shows it.
   On a collar set up by hand it is the code on the collar's screen, or 123456 on a collar without one.

A collar you add to the base later trusts every linked phone at once, and the app lists it the
next time it reaches the base. (A phone linked by base 0.19.7 to 0.19.9 is listed as "Bluetooth
only": press **Add Bella** next to it to show it a code with the collar list, or **Link for the
internet** to give it a one-time code that brings it onto the network, keeping its Bluetooth key.)

Phones that an older version of the base linked to one collar are still listed under that collar
as "Rex only" and keep working there. To reach every collar, remove such a phone and connect it
again. Each collar holds at most four phones, those included.

The code works once, within 10 minutes, and has no readable text in it: no address, no name, no
key. The phone gets its keys from the base with it, encrypted, and the code is then spent, so a
photo of it taken afterwards is worthless. Someone who scanned it before your phone could link
theirs instead: your app would then say the code was used already. If that happens and it was not
you, remove the phone from the list. Each phone shows when it was last in touch with the base.
**New code** next to a phone links it again (after reinstalling the app, or on a new phone): the
old one is shut out once the new code is used, and the collars need nothing new. Removing a phone
shuts it out of the base at once and takes it off every collar. A base takes up to 4 phones.

What a linked phone can do: see the collar's position, state, battery and GPS fix, mute the lost
alert, make the collar beep or vibrate, and pause and resume its corrections. It cannot shock,
turn shock on, change fences, or change any setting. What it does to the collar reaches the base
with the collar's next report, like a change made anywhere else.

**Remove** next to a phone takes its key off the collar, again with the collar's next report.
Until the collar confirms, the panel says it is waiting. Removing a collar from the base also
tells it to forget every phone.

While a collar is lost and has a linked phone, it no longer goes silent on Bluetooth between the
90-second bursts of "Rex is lost": in those gaps it shows its ordinary name every 2 seconds, so
the app can find it at any moment. That costs a little battery. A collar with no linked phone
behaves as before.

The app needs collar firmware 0.20 or later for Bluetooth. A simulated collar has no Bluetooth,
so the app shows its built-in demo collar for one.

### Seeing the dogs away from home

While the app is open it asks the base every 30 seconds for each collar's last report, so it
shows where the dogs are wherever the phone can reach the base. And when the app is connected to
a collar over Bluetooth while the base has not heard that collar over the mesh for two of its
reports and a minute (the collar is out of the mesh's reach), the app passes the collar's report
on to the base every 30 seconds, with the phone's own position. The page then says "via Ken's
phone" next to that report, on the map, in the collar's panel and in the Log.

**In Home Assistant, there is nothing to forward or proxy.** Phones reach the base through Home
Assistant's own address, the one you already reach Home Assistant at from outside (your reverse
proxy's HTTPS URL, or Home Assistant Cloud), at the path `/api/geocollar/phone`. A small
integration in Home Assistant passes that path, and nothing else, on to this app's phone API. This
app puts it in place by itself (in `custom_components/geocollar` in Home Assistant's config folder,
which is why it asks to write there) and tells Home Assistant about itself, so:

1. After installing or updating this app, restart Home Assistant once.
2. Under **Settings > Devices & services**, GeoCollar shows as **Discovered**: press **Add**.

That's all: the integration tells the base Home Assistant's addresses every hour, and phones are
given them (shown under **Settings > Phone app away from home**). The path needs no Home Assistant
login, because the phone app has none; it doesn't need one either, as every request on it is
encrypted and signed with a phone's own key, which only the base can check, and the integration
passes on the phone API only, never the page. It can't read what passes through. If this app
can't write to the config folder, copy `base/geocollar_base/ha_integration/geocollar` from the
repository into `custom_components/` yourself. A base in Docker can use the integration too: add
GeoCollar by hand under Devices & services and give it the base's phone port, like
`http://192.168.1.5:8100`.

Without the integration (or in Docker), phones talk to the base on **port 8100**, which serves nothing but the phone API. Every request and
answer on it is encrypted and signed with that phone's own key, and old or repeated requests are
refused, so plain http is safe there and so is a reverse proxy in between. The API is documented
in OpenAPI 3.1, at `/api/phone/v1/openapi.json` (and `/api/phone/v1/docs`) on that port.

- **At home** it works as it is: phones are given this machine's address on your network.
- **Away from home** the port has to be reachable from the internet: forward port 8100 on your
  router to this machine, or put a reverse proxy in front of it. Then enter its address under
  **Settings > Phone app away from home > Base URL** (for example `https://geocollar.example.com`
  or `http://203.0.113.5:8100`). Linked phones pick up a new address the next time they reach the
  base. Left empty, the base gives phones Home Assistant's own URL (its external, then internal
  URL from Settings > System > Network) with the phone port, then this machine's address, and says
  under the setting when none of them will work from outside. Home Assistant Cloud (Nabu Casa)
  passes on Home Assistant itself only, not this port.
- In Home Assistant the port is on by default, on the app's **Network** tab; if you change the
  host port there, the base gives phones that one. In Docker, map it as in `docker-compose.yml`
  (or set `GEOCOLLAR_PHONE_PORT`); `GEOCOLLAR_PHONE_URL` sets the Base URL.
- Don't forward port 8099, the page: it has no login.

**Behind a reverse proxy of its own** (only without the integration) such as Nginx Proxy Manager, with everything coming in over HTTPS on
port 443, point the proxy at port 8100 and give phones the proxy's address. No port number is
needed in the Base URL, and nothing has to be forwarded on the router but 443.

1. In Nginx Proxy Manager, **Add Proxy Host**: a domain of its own, for example
   `geocollar.example.com` (add the DNS name as you did for Home Assistant); scheme `http`;
   forward host the Home Assistant machine's address (for example `192.168.1.5`), forward port
   `8100`. Websockets support is not needed, nor any custom header.
2. On its **SSL** tab, request a Let's Encrypt certificate and tick **Force SSL**.
3. On the base, **Settings > Phone app away from home > Base URL**: `https://geocollar.example.com`.

Rather than a domain of its own, a path on an existing one works too: in Home Assistant's proxy
host, add a **Custom location** `/geocollar` forwarding to `http`, the same address, port `8100`,
and set the Base URL to `https://ha.example.com/geocollar`. The base finds its API behind the
path whether the proxy strips it or not. Either way the proxy sees only encrypted requests; the
phone and the base check each other with the phone's key, not with the certificate.

## Finding your place on the map

Type an address in the search box at the top right of the map and press Enter. The map starts
at Home Assistant's home location (Settings > System > General) and the ⌂ button returns there;
the **Home location** option overrides it. If you move the home in Home Assistant, save the
**Home mode** card on the Settings tab again: the base asks Home Assistant for the home then, and
a home mode anchor at the home location (the base station's radio, unless you placed it on the
map) moves to it, with no restart. Searches go to OpenStreetMap's Nominatim service, so
the base needs internet access for them.

## Drawing fences

To give a dog the same fences as another, pick the other collar in **Copy fences from another
collar** (in the Fences section), then **Send to collar**.


1. Select the collar. Switch the map to **Satellite** (top right) if it isn't already.
2. Press **+ Keep-in zone** and click each corner of the yard, then click the first corner or
   press **Finish**. Use **Rectangle** for a quick box.
3. Add **+ Keep-out zone** shapes inside it for places to avoid, such as a pond or a road edge.
4. Click a zone to drag its corners; drag a midpoint to add a corner, right-click a corner to
   remove it. Rename zones and switch their type in the side panel.
5. Set each zone's bands. The line you draw is the outer edge; going in from it:
   - **Danger** (red, optional): shock, if shock is enabled on the collar. Untick it and the line
     starts the warning band instead, so that zone never shocks.
   - **Warning** (yellow): vibrate.
   - **Attention** (light blue): beep.
   **Repeat beep** and **Repeat vibrate** set how often the collar repeats them while the dog stays
   in that band (every 2 to 10 s, or once per GPS fix). Once the dog is past the line the collar
   goes quiet, and stays quiet until the dog is back inside and clear of every band.
   A correction never starts on a single GPS reading: the collar waits 1 second, reads the GPS
   again, and corrects only if the dog is still in a band. Each step up, from beep to vibrate and
   from vibrate to shock, is checked the same way.
   The map shades each band so you can see exactly where it starts and ends. For a keep-out zone
   the bands lie outside its line.
6. Press **Send to collar**. The page shows when the collar reports the new fence version.

**GPS accuracy.** The collar's GPS (the Heltec Tracker's UC6580 is rated 1.5 m RMS) does best in open sky. On a dog,
near buildings and under trees, expect 2 to 5 m, and the occasional jump of 10 m or more. Make
each band at least 3 m wide, and draw the line a few metres inside anything that really matters,
such as a road. The collar ignores fixes with poor satellite geometry, and a single jump into a
band does not correct the dog, because the reading a second later has to agree. A running dog
covers 5 m or more in that second, so wider bands give it more warning.

Each collar holds up to 4 zones of up to 32 corners. The dog must be inside **every** keep-in
zone, so use one keep-in zone, not several side by side.

## Property lines

Most US counties publish parcel (tax map) lines on their GIS or property search site, and many let
you download a parcel as GeoJSON, KML or a shapefile. Under **Property lines**, press
**Import file…** and pick the file. For a shapefile, pick the `.zip`, or the `.shp`, `.dbf` and
`.prj` files together; the `.prj` tells the page how to convert the coordinates. Parcels show as
dashed orange outlines, saved on the base so every device sees them, and a zone you draw snaps
to their corners.

Click parcels on the map to select them; neighbouring lots you own merge into one outline. Then
set how far the perimeter sits back from the property line: **Same all round**, or **Each side**,
where the sides are numbered on the map and listed with the way they face and their length. A
negative set-back puts the perimeter outside the line. A dotted green line previews the
perimeter, and **Make keep-in zone** turns it into a zone for the selected collar; the zone's
danger, warning and attention bands sit inside it. Outlines with more than 32 corners are
simplified, and the page says by how much the line moved. Tax-map lines are often 1 to 5 m off,
so compare the zone with the satellite view before sending it, and keep the danger band well
inside anything that matters, such as a road. A whole-county file is cut down to the 500 parcels nearest the selected collar, or the middle of
the map if it has no position yet, so centre the map on your property before importing one.

## Trying it without a collar

Press **+ Simulated collar** (on the **Settings** tab, under Add a collar) to add a pretend
collar in the middle of the map; the page switches to the Collars tab and selects it. Draw and send fences to it as usual, then use the **Simulation** panel: **Place on map**
moves it, **Wander** lets it roam, **Walk to point** sends it to a spot you click, and the speed,
report rate and GPS error are adjustable. It applies the same fence rules as the collar
firmware, and **What the collar did** lists each beep, vibration, shock and switch to lost mode.
Commands such as Lost mode work on it too. Remove it like any other collar.

## Updating collar firmware

Open the **Settings** tab; **Collar firmware** is its last section.

There is nothing to download first. **Pressing the flash button gets the latest firmware by
itself** (the newest build of the main branch, which GitHub Actions publishes as the
`firmware-latest` release) and then flashes it. If the base can't reach GitHub, it uses the
newest build it already has and says so in the job's log.

**Check for firmware updates** only tells you whether there is newer firmware; it downloads and
flashes nothing. It shows the latest build and names the collars that run something older. A
collar that can be updated also says so in its panel, and the Settings tab gets a dot. The base
compares the collar firmware's source, not the commit, so a change to the base app alone does not
count as a collar update. It knows what a collar runs only if the collar was flashed from this
app.

**Check automatically** repeats the check daily, weekly (the default) or monthly, or never. When
an automatic check finds newer firmware for one of your collars, Home Assistant shows a
notification, once per new firmware.

**Flash a collar** over USB, one of two ways. The flash buttons are for Heltec Wireless Trackers
only, and refuse a collar with another size of flash memory. An AIO collar is flashed by hand from
its CI build (see [firmware/aio_collar/README.md](https://github.com/deathvenom-qvp/Mesh_GeoCollar/tree/main/firmware/aio_collar)); then use **Set up only** here.

- **USB on base**: plug the collar into the Home Assistant machine, pick its port and press
  **Flash firmware**. The base station's own radio port is greyed out. If the collar's port is
  missing, restart the app after plugging it in.
- **USB on this computer**: plug the collar into the computer you are browsing from and press
  **Connect and flash**. Needs Chrome or Edge, and Home Assistant opened over `https://`. See
  [Pairing a collar](#pairing-a-collar) for what happens when the collar has to be reset by hand.

The first install on a new collar is a **Full install**. *Update, keep settings* keeps the
collar's keys and fences; a full install erases them, so pair the collar again afterwards.

**Advanced: flash another build** lists the last three builds kept on this machine. Pick one to
flash it instead of the latest. *Build from source here* compiles the firmware on this machine:
the first build downloads about 1.5 GB of tools and can take 30 minutes or more on a Raspberry Pi.

**There are no updates over Wi-Fi.** Versions before 0.17.0 had them, and kept your Wi-Fi
password on every collar updated that way.
The app no longer writes Meshtastic's update loader to a collar: a full install erases one left
by an older version, and after an update it stays on the collar but nothing starts it. If an
older version had saved your Wi-Fi network, the app forgets it when it starts (data file and
backup), and **Collar firmware** offers **Remove it from the collars** once: the base asks each
collar over the mesh and blanks the network on those that still hold it. Such a collar restarts
once. A collar that was out of range is asked again the next time you press the button. A collar
that an older version left in update mode says so in its panel; flash it over USB.

## Security: who can control a collar

- A collar obeys GeoCollar messages only when they are PKI-encrypted direct messages from a
  public key in its admin keys, which is your base's key after setup. Another base, even one set
  up exactly like yours, has a different key and is ignored. Meshtastic's own remote settings
  follow the same rule.
- **Lock it to this base** (on by default when you set a collar up over USB) turns on Meshtastic's
  managed mode. The collar then refuses settings changes from Bluetooth, USB and the network
  too, so only your base can change it. The only way round it is a full install over USB, which
  erases the collar, keys and all. Pick your base's channels before setting collars up; a locked
  collar keeps the ones it was given until it is reinstalled.
- Setup from the base gives every collar a random Bluetooth PIN, shown in its panel, whether or
  not you lock it.
- Every command carries a sequence number and every fence set a version, and the collar refuses
  old ones, so recorded radio packets cannot be played back to it. From collar firmware 0.16.0
  the dog's name, your contact details and the report rate are numbered the same way, and sending
  the fences a collar already has no longer restarts its shock limits or its lost alert.
- A phone linked with **Connect app** gets a key of its own, and each collar gets a different
  key made from it, so a key read out of one collar's memory opens no other collar. The collar's
  Bluetooth PIN gets a phone as far as Meshtastic's own Bluetooth service; the key is what the
  collar's GeoCollar part asks for, on every request, and it only opens the short list of things
  a phone may do (no shock, no fences, no settings). Keys are random, differ per phone, are sent
  to the collar encrypted, and can be taken back one phone at a time. The base sends a phone its
  key once, encrypted, when the phone uses its one-time code; the code itself holds no key.
- A linked phone reaches the base only through the phone API on its own port, with a key of its
  own that is never sent anywhere: the phone and the base each work it out (ECDH on P-256, with a
  fresh key pair on both sides, mixed with the code's secret), so even someone who recorded the
  traffic and later found the code could not. Every request is AES-256-GCM encrypted and signed,
  bound to the operation and to the phone, dated, and refused if seen before. A phone can read the
  collars' names and last reports and pass on a report from a collar it is connected to; it cannot
  change anything on the base. Removing the phone deletes its key.
- The base radio speaks for the base: anything that can send through it can command the collars,
  shock included. If its Bluetooth is on with no PIN or Meshtastic's default PIN 123456, anyone
  nearby who pairs a phone with it can, and the **Base radio** card says so. In the Meshtastic app
  (Settings > Bluetooth) set a fixed PIN of your own, or turn Bluetooth off if no home anchor uses
  the base radio. The base does not change this for you. A base radio on the network has
  Meshtastic's network API on port 4403 with no password: anything that reaches that port can
  drive the collars, so keep it on a network you trust, or use USB.
- The collar's hardware switch (if you fitted one) turns off every correction, including a beep
  or vibration you send from the page, and a shock sent through the base's API (the page has no
  shock button, only the switch that turns shock on or off).
- The page has no login of its own. So that another website open in your browser cannot send
  commands to the base behind your back, the base refuses any change that comes from a page other
  than its own, and it answers only when opened by a local address: an IP address, `localhost`, a
  name without a dot, or a `.local`, `.lan`, `.home.arpa` or `.internal` name. A website can't reach
  it through a trick with its own name (DNS rebinding). To open the page by another name, such as
  a reverse proxy's, add that name to **Other names for the page** (`allowed_hosts`; in Docker,
  `GEOCOLLAR_ALLOWED_HOSTS`).
- In Home Assistant the page answers only through the sidebar and to Home Assistant itself, not to
  the other apps on Home Assistant's internal network. The sidebar works by whatever address you
  open Home Assistant with (Nabu Casa, DuckDNS or your own domain included), because it is behind
  Home Assistant's login; you don't need to list that name.
- The base accepts reports only from collars you added, only PKI-encrypted, and only from the
  public key it first saw from that collar. A report signed with another key is ignored and
  flagged in the collar's panel. After a full install of a collar, set it up again (or remove and
  re-add it) so the base learns its new key.
- Collar firmware can only be changed over USB, with the collar in your hand. The app has no
  over-the-air update and no longer needs to know your Wi-Fi password.
- When a collar is set up from the browser, the base refuses its own radio, and stops if a
  different device answers after the collar restarts, so the lock never lands on the wrong one.

## Data and access

Collars, fences and recent positions are kept in the app's `/data` folder (`geocollar.json`) and
included in Home Assistant backups. The app keeps an hourly copy beside it, `geocollar.json.bak`.
Each collar's log is a file of its own in `/data/log`, also in the backups.
If a power cut damages the data file, the app starts from that copy, keeps the damaged file under
a `.damaged-` name, and says so in its log. Through the sidebar the page is behind your Home Assistant login. The
optional port 8099 on the **Network** tab opens the page without any login, so leave it empty unless
you need it and trust your network. Port 8100 serves only the phone app's encrypted API (see
[Seeing the dogs away from home](#seeing-the-dogs-away-from-home)); clear it on the Network tab
if you use the app over Bluetooth only.
