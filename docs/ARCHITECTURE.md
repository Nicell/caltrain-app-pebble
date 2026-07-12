# Architecture

The watch uses one native Pebble `Window` and drawing layer per page. Forward
navigation pushes a window and return navigation pops it, so PebbleOS owns the
side-to-side transitions and input routing. All pages share one compact
`AppState` and theme:

- `main.c`: Pebble lifecycle, timers, AppMessage, connection events, and orchestration;
- `app_state.[ch]`: explicit navigation, station, data-source, sync, and selection state;
- `screens.[ch]`: per-screen input/navigation callbacks and screen registry;
- `ui.[ch]`: shared theme, layout rectangles, hit-testing, and rendering;
- `schedule_codec.[ch]`: platform-independent timetable validation, indexing, and departure queries;
- `schedule_store.[ch]`: Pebble persistence banks and chunk installation;
- `storage.[ch]`: preferences and compact live cache;
- `protocol.[ch]`: defensive watch-side wire parsing.

The phone companion is similarly divided:

- `index.js`: Pebble event wiring and orchestration;
- `api.js`: XHR, geolocation, and date selection;
- `schedule_codec.js`: compact live/schedule encoders;
- `schedule_sync.js`: seven-day phone cache and refresh policy;
- `transport.js`: serialized high/low-priority AppMessage delivery.

## State model

`AppState` makes previously coupled flags explicit:

- `StationMode`: automatic nearest or explicit preferred;
- `DataSource`: none, live, cached live, or scheduled; each `Departure` also records its own source so one list can contain both estimates and scheduled rows;
- `SyncState`: idle, requesting, or failed;
- `ScreenId`: departures, station picker, train overview, or route timeline.

Train detail owns a snapshot of the opened departure, station, data source, and update time. An asynchronous live update can replace the list without changing either the train currently being viewed or its live/scheduled labeling.

## Adding a screen

1. Add a `ScreenId` value in `app_state.h`.
2. Add its drawing function to `ui.[ch]`.
3. Define its `Screen` callbacks in `screens.c` and return it from `screens_get()`.
4. Add any screen-specific rectangles to `UiLayout`; use those same rectangles for drawing and hit-testing.

`SCREEN_COUNT` sizes the window/layer registries. Each layer stores its fixed
`ScreenId`, allowing both the outgoing and incoming windows to draw correctly
during a native stack animation. No changes to touch translation or button
wiring should normally be necessary.

## Generated contracts

`src/common/stations.json` is the canonical station order and coordinate list. `package.json` owns AppMessage key numbers. `scripts/generate_shared.js` produces the C and JavaScript representations before tests and Pebble builds, writing files only when content changes.

Station ordering is part of both compact wire formats, so generated outputs should be committed with their sources.

## Refresh behavior

The watch requests live data on launch, station change, and reconnection. Every request carries a monotonically increasing in-process ID that the phone echoes in its response or error. Changing stations invalidates the active request; responses with superseded IDs are ignored. Successful requests schedule the normal two-minute refresh. Failures use a 30/60/120-second backoff while connected. No refresh timer runs while the Pebble mobile app is disconnected. A 15-second response watchdog recovers when an AppMessage is accepted before PKJS is ready.

Cached live rows are persisted only when their contents change or a 15-minute checkpoint is due. Predictions older than one hour are not restored or retained as live data. After receiving or restoring live rows, the watch queries its local timetable and merges the two sources into at most 16 chronological departures. A scheduled row matching a live train number within 30 minutes is replaced by the live estimate; unmatched scheduled rows expose future service that `/trains/active` cannot yet return. Scheduled rows are refreshed on station/timetable changes and when the first scheduled departure expires rather than rescanning the full timetable every minute.

Schedule transfer is application-acknowledged. The phone offers metadata, waits for `accepted`, sends serialized chunks, and waits for `installed`; rejection or timeout aborts the group and backs that version off for 30 minutes. The encoder rejects unexpectedly small payloads, excessive skipped trains/stops, and refreshes that shrink by more than 30%. The watch continues to validate the complete hash and binary index before atomically switching banks.
