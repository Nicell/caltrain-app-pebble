# `caltrain.app` API notes

Discovered from the public `caltrain.app` production bundle and validated against the live API on 2026-07-09. The site's owner has given permission to use it for this Pebble app.

Base URL: `https://api.caltrain.app`

The API currently requires no token. The observed server advertises `GET,OPTIONS`. Successful responses use a top-level `{ "data": ... }` envelope.

## `GET /v1/caltrain/stations`

Returns the ordered station list.

```json
{
  "data": [
    { "name": "San Francisco" },
    { "name": "22nd Street" }
  ]
}
```

Observed: 31 stations, ending with Gilroy. The response does not include coordinates, so this app pairs these exact names with coordinates from Caltrain's official GTFS `stops.txt`.

## `GET /v1/caltrain/schedule?date=YYYY-M-D`

Returns the full scheduled service for a local calendar date.

```json
{
  "data": {
    "type": "Weekday",
    "trains": [
      {
        "number": 101,
        "type": "Local",
        "stops": [
          {
            "station": "Tamien",
            "scheduledArrivalTime": "4:37 AM",
            "scheduledDepartureTime": "4:37 AM"
          }
        ]
      }
    ]
  }
}
```

Observed service types include `Weekday`; train types include `Local`, `Limited`, and `Bullet`. The web client caches schedules by date. Validate the date before requesting it: an invalid date produced a Cloudflare Worker 500 HTML response rather than JSON during discovery.

On 2026-07-10, the weekday response was about 608 KB (112 trains and 2,142 stops), while the shared weekend response was about 150 KB (66 trains and 1,552 stops). The watch does not store this JSON. PebbleKit JS encodes each train as its number, type, first service-day minute, then one-byte station IDs and one-byte travel-time deltas. Identical Saturday/Sunday templates are deduplicated; the resulting full-network timetable was 8,117 bytes.

## `GET /v1/caltrain/trains/active`

Returns trains that are currently underway, enriched with real-time estimates. A train does not appear until it has departed its origin and disappears after completing its trip; this is not the complete set of upcoming trains for the current day. Consequently, origin stations such as San Francisco and San Jose—and nearby stops—need scheduled data to show service that has not started yet.

```json
{
  "data": [
    {
      "number": 141,
      "type": "Local",
      "stops": [
        {
          "station": "Palo Alto",
          "scheduledArrivalTime": "3:25 PM",
          "scheduledDepartureTime": "3:25 PM",
          "minutesLate": 0,
          "estimatedDepartureTime": "3:25 PM",
          "estimatedArrivalTime": "3:25 PM",
          "estimatedDepartureDate": "2026-07-09T22:25:00.000Z",
          "estimatedArrivalDate": "2026-07-09T22:25:00.000Z"
        }
      ]
    }
  ]
}
```

The ISO date fields should be used for sorting and expiration. The formatted time fields are suitable for display.

## `GET /v1/caltrain/trains/:trainNumber`

Returns one active train in the same enriched shape as an item from `/trains/active`.

```json
{ "data": { "number": 141, "type": "Local", "stops": [] } }
```

An unknown train number returned HTTP 200 with `{ "data": null }` during discovery.

## Operational constraints

- The production web client refreshes real-time data every 15 seconds. That cadence is unnecessarily aggressive for a battery-first watch app. This app refreshes on launch/station change and no more than once every two minutes while open.
- PebbleKit JS performs the XHR and parsing on the paired phone, then sends at most ten compact active departures to the watch over AppMessage. The native wire row contains train number, destination station index, estimated departure epoch, minutes late, and service-type code. The watch merges those rows with its local timetable, preferring live rows that match by train number and nearby scheduled time, and fills a chronological list of at most 16 departures. The API currently returns `Access-Control-Allow-Origin: https://caltrain.app`; validate XHR behavior on both iOS and Android because their PKJS implementations may differ.
- Live rows refresh at most every two minutes. Standard Monday, Saturday, and Sunday schedules refresh at most every seven days; weekdays share the Monday template, while Saturday and Sunday remain independently representable and are deduplicated when identical.
- The phone offers schedule metadata and waits for watch acceptance before sending serialized 240-byte AppMessage chunks. It waits for installation confirmation after the final chunk and backs off rejected/timed-out versions. The watch writes an inactive persistence bank, validates the complete format and FNV-1a version, then atomically switches metadata to the new bank.
- Schedule refreshes are rejected before transfer when service payloads are unexpectedly small, too many trains/stops cannot be encoded, the compact result is implausibly small, or it shrinks by more than 30% relative to the last good phone cache.
- Cache compact live departures and the binary recurring timetable on the watch. Do not persist location coordinates or send them to `caltrain.app`.
- Treat fields and error bodies as an undocumented, versionless contract. Parse defensively and retain the last useful cache.

## Sources

- [caltrain.app](https://caltrain.app/)
- [Caltrain developer resources and GTFS terms](https://www.caltrain.com/developer-resources)
- [Official GTFS download](https://data.trilliumtransit.com/gtfs/caltrain-ca-us/caltrain-ca-us.zip)
