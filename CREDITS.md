# Credits

Mesh_GeoCollar stands on the work of two open-source projects. Thank you to both communities.

## Meshtastic

[Meshtastic](https://meshtastic.org) ([firmware source](https://github.com/meshtastic/firmware)) is the
off-grid LoRa mesh this project runs on. The collar firmware *is* Meshtastic: GeoCollar is an
optional module dropped into an unmodified Meshtastic release (the latest patch of the series in
`firmware/MESHTASTIC_VERSION`),
and it relies on Meshtastic for the mesh, GPS, encryption (including PKI direct messages), remote
administration and its own over-the-air firmware updates (the base station updates collars over USB).
The one exception is the AIO collar build, which adds a small battery hook to Meshtastic's `src/Power.cpp`
(see section 3 of `firmware/aio_collar/README.md`). The base station uses the official
[Meshtastic Python library](https://github.com/meshtastic/python).

- Meshtastic firmware is licensed under the GNU General Public License v3.0.
- A copy is in `reference/meshtastic-firmware` (git submodule, pinned to the release
  the module was last checked against) for reading. Its `LICENSE` file is unchanged.
- Meshtastic® is a registered trademark of Meshtastic LLC. This project is not affiliated with
  or endorsed by Meshtastic LLC.

## OpenShock

[OpenShock](https://openshock.org) ([firmware source](https://github.com/OpenShock/Firmware))
reverse engineered and documented the 433 MHz protocol of CaiXianLin-type training collars
([protocol notes](https://wiki.openshock.org/hardware/shockers/caixianlin)). GeoCollar's
`firmware/GeoCollar/CaiXianLin.*` is an independent implementation written from that
documentation and checked against the frame layout of OpenShock's `CaiXianlinEncoder`
(sync pulse, 16-bit ID, 4-bit channel, 4-bit mode, 8-bit intensity, Sum8 checksum, 3-bit
postamble, and the "vibrate at 0" stop frame). No OpenShock source code is copied.

- OpenShock firmware is licensed under the GNU Affero General Public License v3.0.
- A copy is in `reference/openshock-firmware` (git submodule) for reading only. It is not built
  or linked into GeoCollar. Its `LICENSE` file is unchanged.

## Also used

- [Leaflet](https://leafletjs.com) 1.9.4 (BSD-2-Clause) and
  [Leaflet-Geoman](https://github.com/geoman-io/leaflet-geoman) 2.17.0 (MIT) for the fence map,
  and [polygon-clipping](https://github.com/mfogel/polygon-clipping) 0.15.7 (MIT) for drawing the
  correction bands, vendored with their licences in `base/geocollar_base/static/vendor/`. Map tiles from
  [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors and satellite imagery
  from Esri World Imagery.
- [@tmcw/togeojson](https://github.com/placemark/togeojson) 7.1.3 (BSD-2-Clause) and
  [shpjs](https://github.com/calvinmetcalf/shapefile-js) 6.2.0 (MIT, bundling proj4js) for
  importing property lines from KML and shapefiles, vendored with their licences.
- [esptool](https://github.com/espressif/esptool) (GPL-2.0-or-later) for flashing collars over USB
  from the base, and [esptool-js](https://github.com/espressif/esptool-js) 0.5.7 (Apache-2.0,
  bundling pako, MIT and Zlib) for flashing from the browser, vendored with its licence in
  `base/geocollar_base/static/vendor/esptool-js/`.
- Meshtastic's [ESP32 unified OTA loader](https://github.com/meshtastic/esp32-unified-ota)
  v1.0.1 (GPL-3.0), which Meshtastic boots into for its own over-the-air updates. `firmware/package.py`
  downloads its release image and ships it unchanged next to the GeoCollar firmware; the base itself
  has no Wi-Fi updates.
- [qrcode-generator](https://github.com/kazuhikoarase/qrcode-generator) 2.0.4 (MIT), by Kazuhiko
  Arase, for the base's **Connect app** QR code, vendored with its licence in
  `base/geocollar_base/static/vendor/qrcode-generator/`. "QR Code" is a registered trademark of
  DENSO WAVE INCORPORATED.
- [FastAPI](https://fastapi.tiangolo.com) and [Uvicorn](https://www.uvicorn.org) for the base app.
- [esptool](https://github.com/espressif/esptool) (GPL-2.0-or-later), by Espressif,
  [websockets](https://github.com/python-websockets/websockets) (BSD-3-Clause) and
  [cryptography](https://github.com/pyca/cryptography) (Apache-2.0 / BSD-3-Clause), also used by the base app.

## The phone app

`app/` is built with these, fetched by npm (`app/package.json` pins the versions) and not copied
into this repository. Each build writes their licences into the app as `licenses.txt`.

- [Capacitor](https://capacitorjs.com) 8 (MIT), by the Ionic team, wraps the app for Android and
  iOS, with its [App](https://github.com/ionic-team/capacitor-plugins), Filesystem, Preferences
  and Share plugins.
  The Android and iOS projects in `app/android` and `app/ios` started as Capacitor's templates.
- [@capacitor-community/bluetooth-le](https://github.com/capacitor-community/bluetooth-le) 8.3.0
  (MIT), by pwespi and contributors, for Bluetooth.
- [jsQR](https://github.com/cozmo/jsQR) 1.4.0 (Apache-2.0), by Cosmo Wolfe, reads the QR code.
- [Leaflet](https://leafletjs.com) 1.9.4 (BSD-2-Clause) for the map, with tiles from
  [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors and satellite imagery
  from Esri World Imagery.
- [esbuild](https://esbuild.github.io) (MIT) bundles it.
- The app speaks Meshtastic's phone API to the collar. The few message fields it needs are
  written out by hand from Meshtastic's
  [protobuf definitions](https://github.com/meshtastic/protobufs) (GPL-3.0).
