# RePebble store listing

## Suggested metadata

- **Name:** Caltrain.app
- **Category:** Daily
- **Website:** https://caltrain.app/pebble
- **Source:** https://github.com/Nicell/caltrain-app-pebble
- **Version:** 1.2.0

## Description

Catch the right Caltrain from your wrist.

Caltrain.app shows the next departures from your station in one fast, glanceable list. Choose a train to see its service type, destination, departure status, and a scrollable timeline of stops. Every touch gesture has an equivalent hardware-button action.

When connected to your phone, the app can use a one-shot location lookup to select the nearest station and retrieve live departures, estimates, and delay information from Caltrain.app. Live estimates are combined with future scheduled trains, so service remains visible before it departs San Francisco or San Jose and you can scroll farther ahead. Prefer a fixed station? Choose one once and the app remembers it.

The app is also designed to remain useful when your phone or internet is unavailable. It remembers your last station, retains still-upcoming live results, and stores a compact Caltrain timetable directly on the watch. Offline departures are clearly labeled as scheduled rather than real-time.

Designed first for Pebble Round 2, with a tailored three-row layout for Pebble Time 2. Refreshes are intentionally conservative for battery life.

No accounts, ads, analytics, or background location tracking. Raw location is not stored or sent to Caltrain.app.

Unofficial community app. Not affiliated with or endorsed by Caltrain. Data provided by Caltrain.app with permission; verify important trips against official service information.

## Release notes

Live estimates now merge with the on-watch schedule to show future trains before they leave their origin. Touch scrolling follows your finger, provides natural boundary feedback, and settles based on swipe velocity, while hardware-button navigation remains fully supported. This release also improves stale-response handling, offline reliability, timetable transfer, flash-write frequency, and route tracking.

## Asset checklist

- Large app icon: 144×144 PNG.
- Small app icon: 80×80 PNG.
- Marketing banner: 720×320 PNG.
- Round 2 screenshots: native 260×260 PNG, unframed, up to five.
- Time 2 screenshots: native 200×228 PNG, unframed, up to five.
- Optional header images: up to three per platform; confirm dimensions in the current dashboard before producing them.

The store icons are independent of the 25×25 watch launcher icon in `resources/menu-icon.png`. The 144×144 and 80×80 store icons are direct high-quality resizes of Caltrain.app's canonical `mobile_logo192.png` artwork.

For the banner, use a simple high-contrast background, the Caltrain.app name and short value proposition, and one or two framed watch screenshots. Listing screenshots themselves must remain unframed.

The checked-in assets are generated with:

```sh
python3 scripts/generate_store_assets.py
```

The script requires Pillow, downloads the canonical Caltrain.app logo and RePebble Gabbro frame, then writes the two store icons and 720×320 banner to `store-assets/`.
