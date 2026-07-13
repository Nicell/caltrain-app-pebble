# Changelog

All notable changes to Caltrain.app for Pebble will be documented here.

## 1.3.0 — 2026-07-13

- Added correlated, two-minute train-detail polling with live per-stop route estimates and schedule fallback when detail data becomes stale.
- Reused and coalesced recent active-train fetches on the phone while preserving the payload's original freshness timestamp.
- Corrected live/scheduled merging for delays through 255 minutes, midnight crossings, and adjacent service days that reuse train numbers.
- Animated Up and Down navigation with faster retargetable spring scrolling, continuous held-button movement, and coalesced boundary bounces on departures, stations, and route stops.
- Stabilized touch and button scrolling across variable or delayed animation frames so movement settles without overshoot or jitter.
- Added compact hour formatting for long overview countdowns and delay labels.

## 1.2.1 — 2026-07-11

- Fixed hardware-button focus resetting to the first visible row before every Up, Down, or Select action.
- Preserved scroll snapping when switching from touch input to hardware buttons without disturbing an existing button selection.

## 1.2.0 — 2026-07-11

- Merged live estimates with future scheduled service in a chronological list of up to 16 departures, covering the active-feed gap at terminal and nearby stations.
- Added correlated live-data requests so delayed responses cannot overwrite a newer station choice.
- Reduced flash writes, expired cached predictions after one hour, and avoided full offline timetable scans every minute.
- Added acknowledged, backoff-aware timetable transfer and defensive schedule completeness validation.
- Tuned touch scrolling to PebbleOS's 30 Hz cadence, added resisted boundary feedback, and reduced repeated time-formatting work.

## 1.1.0 — 2026-07-11

- Added direct, finger-following touch scrolling with velocity-aware spring snapping while preserving complete hardware-button navigation.
- Added passive route tracking that follows the train's next stop, pauses for one minute after manual interaction, and then resumes automatically.
- Refined route markers, boarding-now timing, scroll progress, row clipping, tap targets, and backlight-aware touch handling.
- Expanded the Pebble Time 2 departures screen to three rows and station picker to five rows, with platform-specific spacing throughout.

## 1.0.0 — 2026-07-10

- Native touch and hardware-button interface for Pebble Round 2 and Time 2.
- Automatic nearest-station selection and persistent preferred-station override.
- Live Caltrain.app departures, train overview, and route timeline.
- Cached departures and compact on-watch schedule fallback when disconnected.
- Battery-conscious refresh, schedule synchronization, and persistent state.
