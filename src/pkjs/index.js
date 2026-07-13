const api = require("./api");
const codec = require("./schedule_codec");
const KEYS = require("./protocol.generated");
const scheduleSync = require("./schedule_sync");
const transport = require("./transport");

function sendError(station, requestId, error) {
    console.log("Caltrain request failed for " + station + ": " + error);
    transport.sendValue(KEYS.ERROR, (requestId >>> 0) + "|" + station +
                        "|request failed");
}

function loadDepartures(station, requestId) {
    console.log("Loading compact departures for " + station);
    api.fetchActive(function (error, payload, fetchedAt) {
        if (error) {
            sendError(station, requestId, error);
            return;
        }
        try {
            const encoded = codec.compactDepartures(
                payload.data || [], station, fetchedAt, requestId);
            console.log("Sending " + encoded.length + " byte departure response");
            transport.sendValue(KEYS.RESPONSE, encoded);
        } catch (encodeError) {
            sendError(station, requestId, encodeError);
        }
    });
}

function loadTrainDetail(trainNumber, requestId) {
    console.log("Loading compact detail for train " + trainNumber);
    api.fetchTrain(trainNumber, function (error, train, fetchedAt) {
        if (error) {
            sendError("train " + trainNumber, requestId, error);
            return;
        }
        try {
            const encoded = codec.compactTrainDetail(
                train, fetchedAt, requestId);
            console.log("Sending " + encoded.length + " byte detail response");
            transport.sendValue(KEYS.DETAIL_RESPONSE, encoded);
        } catch (encodeError) {
            sendError("train " + trainNumber, requestId, encodeError);
        }
    });
}

function loadRequest(station, watchVersion, requestId) {
    scheduleSync.sync(watchVersion || 0, transport);
    if (station !== "@nearest") {
        loadDepartures(station, requestId);
        return;
    }
    api.resolveNearest(function (error, nearest) {
        if (error) {
            sendError("@nearest", requestId, error);
            return;
        }
        console.log("Nearest station is " + nearest);
        loadDepartures(nearest, requestId);
    });
}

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
        const scheduleStatus = payloadValue(
            event.payload, "SCHEDULE_STATUS", KEYS.SCHEDULE_STATUS);
        if (scheduleStatus !== undefined)
            transport.handleScheduleStatus(scheduleStatus);
        const requestId = payloadValue(
            event.payload, "REQUEST_ID", KEYS.REQUEST_ID) >>> 0;
        const trainNumber = payloadValue(
            event.payload, "DETAIL_REQUEST", KEYS.DETAIL_REQUEST);
        if (trainNumber !== undefined && requestId) {
            loadTrainDetail(Number(trainNumber), requestId);
            return;
        }
        const station = payloadValue(event.payload, "REQUEST", KEYS.REQUEST);
        if (!station)
            return;
        if (!requestId)
            return;
        loadRequest(station, payloadValue(event.payload, "SCHEDULE_VERSION",
                                          KEYS.SCHEDULE_VERSION) || 0,
                    requestId);
    });
}

module.exports = {
    closestStation: api.closestStation,
    compactDepartures: codec.compactDepartures,
    compactTrainDetail: codec.compactTrainDetail,
    compactSchedule: codec.compactSchedule,
    compactScheduleTemplate: codec.compactScheduleTemplate,
    payloadValue,
    parseScheduleTime: codec.parseScheduleTime,
    scheduleVersion: codec.scheduleVersion
};
