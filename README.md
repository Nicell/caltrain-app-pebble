# Caltrain.app for Pebble

<p align="center">
  <a href="https://caltrain.app/pebble">
    <img src="store-assets/marketing-banner.png" alt="Caltrain.app for Pebble" width="720">
  </a>
</p>

A fast Caltrain departures app for Pebble Round 2 and Pebble Time 2. It pairs a native C watch UI with a bundled PebbleKit JS phone component for location and live train data.

[Download on the Pebble App Store](https://caltrain.app/pebble)

<p align="center">
  <img src="screenshots/store/round2/01-departures.png" alt="Upcoming departures on Pebble Round 2" width="260">
  <img src="screenshots/store/round2/03-overview.png" alt="Train overview on Pebble Round 2" width="260">
</p>

## Features

- Picks the nearest station using a one-shot, low-accuracy phone location lookup.
- Lets you override automatic location with a preferred station.
- Shows up to 16 chronological departures, combining live estimates with scheduled future trains.
- Opens each train into a refreshable overview and per-stop live route timeline.
- Falls back to cached live departures, then an on-watch network timetable, when the phone or internet is unavailable.
- Remembers the last resolved station so the app remains useful while disconnected.
- Supports touch gestures and equivalent hardware-button controls.
- Refreshes conservatively and keeps the current time visible throughout the app.

## Online and offline behavior

With a phone connection, the bundled PebbleKit JS component can resolve the nearest station and retrieve current train information. Raw coordinates are used only to choose the nearest station: they are not stored and are not sent to Caltrain.app.

The watch also stores a compact network-wide weekday/weekend timetable. While connected, it merges that timetable with live results so upcoming trains remain visible before they leave their origin; live estimates replace matching scheduled rows as soon as they become active. The list retains the same service-type and train-number presentation regardless of where each row came from.

When live data is unavailable, the watch first uses cached predictions fetched within the last hour and fills remaining space from the local timetable. A schedule-only disconnected list is labeled `OFFLINE SCHEDULE`, so scheduled times are never presented as real-time predictions.

The watch requests live data on launch, station change, and reconnection, then at most every two minutes while open. While an overview or route is visible, it pauses station-list refreshes and requests correlated per-stop estimates for that train instead. Failed requests use an increasing retry delay. The recurring timetable is checked no more than once every seven days and transferred only when its version changes.

## Controls

| Action | Touch | Button |
| --- | --- | --- |
| Scroll earlier | Drag down | Up |
| Scroll later | Drag up | Down |
| Open / choose | Tap or swipe left on an item | Select |
| Back / exit | Swipe right | Back |

Touch scroll follows the finger, provides resisted boundary feedback, and snaps cleanly to rows at PebbleOS's 30 Hz animation cadence. Up and Down retarget the same spring animation while moving focus immediately, including a short resisted bounce at either list boundary. Touch input hides the button-focus highlight; pressing Up, Down, or Select restores it automatically. On the departures screen, tap the fixed station header to choose a preferred station or return to automatic nearest-station selection.

## Build and test

Prerequisites:

- `pebble-tool` 5.0.32 or newer
- A current SDK with Emery and Gabbro support; this project is built with SDK 4.17
- Node.js and npm
- A C11 compiler for native unit tests

```sh
npm install
npm test
pebble build
```

Run the Round 2 emulator:

```sh
pebble install --emulator gabbro
```

Run the Time 2 emulator:

```sh
pebble install --emulator emery
```

Networking and location require the paired phone's PebbleKit JS bridge. The watch retains its last resolved station, labels it `LAST STATION` until nearest-station lookup succeeds, and uses Palo Alto only as the first-install fallback.

## Implementation

The production watch code is native C. It uses one Pebble `Window` per screen so PebbleOS owns transitions and input routing. The current build has a total RAM footprint of about 25 KB on both platforms.

The watch sends a request ID, station request, and timetable version over AppMessage. PebbleKit JS performs the one-shot phone location lookup, fetches the Caltrain.app live payload, filters it to at most ten upcoming active departures, and returns a correlated compact response. It retains that payload in volatile memory for up to two minutes, coalesces concurrent fetches, and preserves its original fetch time in reused responses. Train-detail requests reuse the same payload when possible and otherwise call the individual-train endpoint. Delayed responses for superseded stations or different trains are ignored. The phone separately compacts the full standard schedule into a deduplicated network-wide binary timetable of roughly 8 KB. The watch merges matching live and scheduled train occurrences by train number and reconstructed service day, preferring the live estimate, then fills the list to at most 16 rows with future scheduled service.

Timetable transfer uses 240-byte chunks and two persistence banks. The phone waits for explicit watch acceptance before sending chunks and for installation confirmation before declaring success. The watch validates a complete FNV-versioned transfer before switching banks, so a phone disconnect or malformed refresh cannot replace the last good schedule.

- [`docs/API.md`](docs/API.md) documents the discovered Caltrain.app endpoints and payloads.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) describes native/phone module boundaries.
- [`docs/UX.md`](docs/UX.md) records the information architecture and battery decisions.
- [`docs/SCREENSHOTS.md`](docs/SCREENSHOTS.md) documents the release screenshot set.
- [`docs/STORE_LISTING.md`](docs/STORE_LISTING.md) contains the draft RePebble listing.

Station coordinates come from Caltrain's official GTFS feed. Live and schedule data come from Caltrain.app with the owner's permission. Station and protocol representations are generated from `src/common/stations.json` and `package.json`; run `npm run generate` after changing either contract.

## Privacy and support

Caltrain.app for Pebble has no accounts, analytics, advertising, or background location tracking. Location is requested on the paired phone only when needed to choose the nearest station. The chosen station, compact train results, and schedule data are sent to the watch; raw coordinates are not persisted or sent to the train-data service.

For bugs and feature requests, use [GitHub Issues](https://github.com/Nicell/caltrain-app-pebble/issues). More information is available at [caltrain.app/pebble](https://caltrain.app/pebble).

This is an unofficial, community-built app and is not affiliated with or endorsed by Caltrain. Train information is provided by Caltrain.app with permission and may be delayed or inaccurate; verify important trips against official service information.

## License

The source code is available under the [MIT License](LICENSE). The launcher icon is original, grid-aligned artwork created for this app.
