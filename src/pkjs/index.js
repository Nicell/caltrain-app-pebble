const api = require("./api");
const codec = require("./schedule_codec");
const KEYS = require("./protocol.generated");
const scheduleSync = require("./schedule_sync");
const transport = require("./transport");

function sendError(station, error) {
    console.log("Caltrain request failed for " + station + ": " + error);
    transport.sendValue(KEYS.ERROR, station + "|request failed");
}

function loadDepartures(station) {
    console.log("Loading compact departures for " + station);
    api.fetchActive(function (error, payload) {
        if (error) {
            sendError(station, error);
            return;
        }
        try {
            const encoded = codec.compactDepartures(payload.data || [], station);
            console.log("Sending " + encoded.length + " byte departure response");
            transport.sendValue(KEYS.RESPONSE, encoded);
        } catch (encodeError) {
            sendError(station, encodeError);
        }
    });
}

function loadRequest(station, watchVersion) {
    scheduleSync.sync(watchVersion || 0, transport);
    if (station !== "@nearest") {
        loadDepartures(station);
        return;
    }
    api.resolveNearest(function (error, nearest) {
        if (error) {
            sendError("@nearest", error);
            return;
        }
        console.log("Nearest station is " + nearest);
        loadDepartures(nearest);
    });
}

let lastRequestStation = "";
let lastRequestAt = 0;

function payloadValue(payload, name, key) {
    return payload[name] !== undefined ? payload[name] : payload[key];
}

if (typeof Pebble !== "undefined") {
    transport.init(Pebble);
    Pebble.addEventListener("ready", function () {
        console.log("Caltrain phone companion ready");
        transport.sendValue(KEYS.READY, 1);
        setTimeout(function () { transport.sendValue(KEYS.READY, 1); }, 500);
        setTimeout(function () { transport.sendValue(KEYS.READY, 1); }, 1500);
    });
    Pebble.addEventListener("appmessage", function (event) {
        const station = payloadValue(event.payload, "REQUEST", KEYS.REQUEST);
        const now = Date.now();
        if (!station)
            return;
        if (station === lastRequestStation && now - lastRequestAt < 5000)
            return;
        lastRequestStation = station;
        lastRequestAt = now;
        loadRequest(station, payloadValue(event.payload, "SCHEDULE_VERSION",
                                          KEYS.SCHEDULE_VERSION) || 0);
    });
}

module.exports = {
    closestStation: api.closestStation,
    compactDepartures: codec.compactDepartures,
    compactSchedule: codec.compactSchedule,
    compactScheduleTemplate: codec.compactScheduleTemplate,
    payloadValue,
    parseScheduleTime: codec.parseScheduleTime,
    scheduleVersion: codec.scheduleVersion
};
