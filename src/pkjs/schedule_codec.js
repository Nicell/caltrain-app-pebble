const STATIONS = require("./stations.generated");

const MAX_DEPARTURES = 10;
const DEPARTURE_GRACE_MS = 2 * 60 * 1000;

function stationIndex(name) {
    for (let index = 0; index < STATIONS.length; index++) {
        if (STATIONS[index][0] === name)
            return index;
    }
    return -1;
}

function stopAt(stops, station) {
    for (let index = 0; index < stops.length; index++) {
        if (stops[index].station === station)
            return stops[index];
    }
}

function trainTypeCode(type) {
    const normalized = String(type || "").toLowerCase();
    if (normalized.indexOf("limited") >= 0)
        return 2;
    if (normalized.indexOf("express") >= 0 || normalized.indexOf("bullet") >= 0)
        return 3;
    if (normalized.indexOf("local") >= 0)
        return 1;
    return 0;
}

function compactDepartures(trains, station, nowMs) {
    const now = nowMs === undefined ? Date.now() : nowMs;
    const departures = [];
    for (let index = 0; index < trains.length; index++) {
        const train = trains[index];
        const stops = train.stops || [];
        const stop = stopAt(stops, station);
        if (!stop || !stop.estimatedDepartureDate || !stops.length)
            continue;
        const departureTime = Date.parse(stop.estimatedDepartureDate);
        if (!isFinite(departureTime) || departureTime < now - DEPARTURE_GRACE_MS)
            continue;
        const destination = stops[stops.length - 1].station;
        if (!destination || destination === station)
            continue;
        const destinationIndex = stationIndex(destination);
        if (destinationIndex < 0)
            continue;
        departures.push([
            Number(train.number),
            destinationIndex,
            Math.floor(departureTime / 1000),
            Math.max(0, Math.min(99, stop.minutesLate || 0)),
            trainTypeCode(train.type)
        ]);
    }
    departures.sort(function (left, right) { return left[2] - right[2]; });
    departures.splice(MAX_DEPARTURES);
    const fields = [station, Math.floor(now / 1000), departures.length];
    for (let index = 0; index < departures.length; index++)
        Array.prototype.push.apply(fields, departures[index]);
    return fields.join(",");
}

function parseScheduleTime(value) {
    const match = /^(\d{1,2}):(\d{2})\s*([AP]M)$/i.exec(String(value || "").trim());
    if (!match)
        return -1;
    let hour = Number(match[1]) % 12;
    if (match[3].toUpperCase() === "PM")
        hour += 12;
    const minute = Number(match[2]);
    return minute < 60 ? hour * 60 + minute : -1;
}

function writeU16(bytes, value) {
    bytes.push(value & 255, (value >>> 8) & 255);
}

function compactScheduleTemplate(payload) {
    const trains = payload && payload.data && payload.data.trains || [];
    const bytes = [0, 0];
    let count = 0;
    for (let trainIndex = 0; trainIndex < trains.length; trainIndex++) {
        const train = trains[trainIndex];
        const rawStops = train.stops || [];
        if (!rawStops.length || rawStops.length > 32)
            continue;
        const stations = [];
        const times = [];
        let valid = true;
        for (let stopIndex = 0; stopIndex < rawStops.length; stopIndex++) {
            const stop = rawStops[stopIndex];
            const index = stationIndex(stop.station);
            const minute = parseScheduleTime(stop.scheduledDepartureTime ||
                                             stop.scheduledArrivalTime);
            if (index < 0 || minute < 0) {
                valid = false;
                break;
            }
            stations.push(index);
            times.push(minute);
        }
        if (!valid)
            continue;
        if (times[0] < 3 * 60)
            times[0] += 24 * 60;
        for (let stopIndex = 1; stopIndex < times.length; stopIndex++) {
            while (times[stopIndex] < times[stopIndex - 1])
                times[stopIndex] += 24 * 60;
            if (times[stopIndex] - times[stopIndex - 1] > 255) {
                valid = false;
                break;
            }
        }
        if (!valid || times[0] > 65535)
            continue;
        writeU16(bytes, Number(train.number) || 0);
        writeU16(bytes, times[0]);
        bytes.push((trainTypeCode(train.type) << 5) | (stations.length - 1));
        bytes.push(stations[0]);
        for (let stopIndex = 1; stopIndex < stations.length; stopIndex++) {
            bytes.push(stations[stopIndex]);
            bytes.push(times[stopIndex] - times[stopIndex - 1]);
        }
        count++;
    }
    bytes[0] = count & 255;
    bytes[1] = (count >>> 8) & 255;
    return bytes;
}

function bytesToHex(bytes) {
    let value = "";
    for (let index = 0; index < bytes.length; index++)
        value += (bytes[index] + 256).toString(16).slice(-2);
    return value;
}

function hexToBytes(hex) {
    const bytes = [];
    for (let index = 0; index + 1 < hex.length; index += 2)
        bytes.push(parseInt(hex.slice(index, index + 2), 16));
    return bytes;
}

function compactSchedule(weekdayPayload, saturdayPayload, sundayPayload) {
    const source = [sundayPayload, weekdayPayload, weekdayPayload, weekdayPayload,
        weekdayPayload, weekdayPayload, saturdayPayload];
    const templates = [];
    const templateHex = [];
    const dayMap = [];
    for (let day = 0; day < source.length; day++) {
        const template = compactScheduleTemplate(source[day]);
        const hex = bytesToHex(template);
        let index = templateHex.indexOf(hex);
        if (index < 0) {
            index = templates.length;
            templates.push(template);
            templateHex.push(hex);
        }
        dayMap.push(index);
    }
    const bytes = [67, 84, 83, 49, 1, templates.length];
    Array.prototype.push.apply(bytes, dayMap);
    for (let index = 0; index < templates.length; index++)
        Array.prototype.push.apply(bytes, templates[index]);
    return bytes;
}

function scheduleVersion(bytes) {
    let hash = 2166136261;
    for (let index = 0; index < bytes.length; index++) {
        hash ^= bytes[index];
        hash = Math.imul(hash, 16777619) >>> 0;
    }
    return hash || 1;
}

module.exports = {
    STATIONS,
    bytesToHex,
    compactDepartures,
    compactSchedule,
    compactScheduleTemplate,
    hexToBytes,
    parseScheduleTime,
    scheduleVersion,
    stationIndex
};
