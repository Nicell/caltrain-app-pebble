# UX and architecture

## Information architecture

```text
Departures
├── Station header → Station picker
│   ├── Use nearest station
│   └── Preferred station (31 choices)
└── Upcoming departure → Train overview → Route timeline
```

The launch screen answers the most time-sensitive question first: “What can I board next from where I am?” Northbound and southbound services share one chronological list; each row carries an NB/SB badge and destination, avoiding a direction choice before the user has useful information.

The station header is part of the focus order. This keeps settings on-watch and discoverable without spending permanent screen space on a gear icon. Selecting “Use nearest station” clears the override.

The current time is centered above the content and follows the watch's 12/24-hour preference. On the departure list, the footer reports when live data was updated or explicitly says `OFFLINE SCHEDULE`; detail and picker screens use the same area for contextual status or position. Scheduled data never claims a train is on time.

## Interaction model

- Swipe down / Up button: previous item.
- Swipe up / Down button: next item.
- Tap or swipe left / Select button: open or choose.
- Swipe right / Back button: return; from the launch screen, exit.

This maps four swipe directions directly to Pebble's four hardware actions. Tap intentionally shares Select, so a row can also be opened by direct manipulation. Holding Up or Down repeats, making the full station list practical with buttons.

On train overview, Select/right-swipe opens the route timeline. Up/Down scrolls long routes five stops at a time around the focused stop; Back/left-swipe returns to overview. The timeline is built from the on-watch timetable, with the selected train's current delay applied to scheduled stop times when live per-stop estimates are unavailable.

## Round 2 first

Round 2 (Gabbro) is the primary layout:

- 24 px list inset and a 36 px inset for the high station card;
- one 48 px station card;
- three 44 px departure cards;
- critical information centered away from the circular edge.

Time 2 (Emery) uses the same hierarchy with 10 px insets, slightly tighter vertical spacing, and two departure rows instead of three. The station picker and route timeline also show one fewer row to retain comfortable touch targets and prevent crowding.

## Battery and privacy

- Phone-side location is one-shot, low-accuracy, and accepts a fix cached for 15 minutes.
- A preferred station bypasses location entirely.
- Network refresh happens on launch, station change, reconnection, and at most every two minutes while the app remains open. Failed requests back off to 30/60/120 seconds, and no refresh timer runs while the phone app is disconnected.
- The phone filters the full API response and sends no more than ten compact departures over Bluetooth.
- The phone checks the recurring schedule no more than once every seven days and sends it only when the watch's version differs.
- The full network timetable is deduplicated to about 8.1 KB, transferred in 240-byte chunks, and committed transactionally on-watch.
- The app redraws only on input, data, connection, or minute changes; page transitions use PebbleOS's native window-stack animation rather than an app-owned animation loop.
- Raw location is never stored or sent to the train API. The last resolved station is retained as the automatic-mode fallback.

## Offline fallback

```text
Live response
  ↓ unavailable
Persisted live rows that are still upcoming
  ↓ exhausted
On-watch scheduled timetable
```

The timetable covers every station, so changing the preferred station remains functional with no phone. The watch evaluates the prior, current, and next service day locally to handle post-midnight trains and day-boundary transitions. When automatic nearest-station mode cannot reach the phone, the last resolved station remains selected and is labeled `LAST STATION`; this preserves the rider's useful fallback without silently disabling automatic location for the next connected launch.

## Final visual system

The three-destination structure keeps departures as the home screen, station choice in a focused picker, and train detail one level deep. A separate settings screen or an up-front direction choice would slow the primary “what can I catch?” task.

The final native visual system uses:

- current time is always visible at the top;
- station header, picker row, and departure row share one red focus treatment;
- rows are flat with quiet separators, while destination is the strong second-line label;
- terminal arrivals are removed before transport;
- countdown stays neutral and delay is explicit as `+3` rather than implied by color;
- a status footer that reports live freshness or offline schedule use;
- detail now adds a large countdown, service type, route, scheduled time, and on-time/delay state.

The round layout uses three departure rows; the square layout uses two. Both retain large station-picker touch targets, repeating button input, and platform-specific route density. Palette-native red, black, white, gray, green, and amber keep contrast predictable on the watch display.
