const api = require("./api");
const codec = require("./schedule_codec");

const SCHEDULE_CACHE_MS = 7 * 24 * 60 * 60 * 1000;
const SCHEDULE_RETRY_MS = 30 * 60 * 1000;
const SCHEDULE_STORAGE_KEY = "caltrain.schedule.v1";
const MIN_SCHEDULE_TRAINS = 20;
const MIN_COMPACT_SCHEDULE_BYTES = 1000;
let loading = false;
let sendingVersion = 0;
let failedVersion = 0;
let retryAfter = 0;
let memoryStored = null;
const waiters = [];

function readStored() {
    if (memoryStored)
        return memoryStored;
    if (typeof localStorage === "undefined")
        return null;
    try {
        const value = JSON.parse(localStorage.getItem(SCHEDULE_STORAGE_KEY));
        if (!value || !value.hex || !value.version || !value.fetchedAt)
            return null;
        const bytes = codec.hexToBytes(value.hex);
        if (codec.scheduleVersion(bytes) !== (value.version >>> 0))
            return null;
        value.bytes = bytes;
        memoryStored = value;
        return value;
    } catch (error) {
        return null;
    }
}

function store(bytes) {
    const value = {
        version: codec.scheduleVersion(bytes),
        fetchedAt: Date.now(),
        hex: codec.bytesToHex(bytes),
        bytes: bytes
    };
    memoryStored = value;
    if (typeof localStorage !== "undefined") {
        try {
            const persisted = {
                version: value.version,
                fetchedAt: value.fetchedAt,
                hex: value.hex
            };
            localStorage.setItem(SCHEDULE_STORAGE_KEY, JSON.stringify(persisted));
        } catch (error) {
            console.log("Could not persist phone schedule cache: " + error);
        }
    }
    return value;
}

function refresh(previous, callback) {
    waiters.push(callback);
    if (loading)
        return;
    loading = true;
    const payloads = {};
    const requests = [[1, "weekday"], [6, "saturday"], [0, "sunday"]];
    function finish(error, value) {
        loading = false;
        while (waiters.length)
            waiters.shift()(error, value);
    }
    function next(index) {
        if (index >= requests.length) {
            try {
                const names = ["weekday", "saturday", "sunday"];
                for (let payloadIndex = 0; payloadIndex < names.length;
                     payloadIndex++) {
                    const trains = payloads[names[payloadIndex]].data.trains;
                    if (trains.length < MIN_SCHEDULE_TRAINS)
                        throw new Error(names[payloadIndex] +
                                        " schedule unexpectedly small");
                }
                const bytes = codec.compactSchedule(
                    payloads.weekday, payloads.saturday, payloads.sunday);
                if (bytes.length < MIN_COMPACT_SCHEDULE_BYTES)
                    throw new Error("compact schedule unexpectedly small");
                if (previous && bytes.length * 10 < previous.bytes.length * 7)
                    throw new Error("compact schedule shrank by more than 30%");
                finish(null, store(bytes));
            } catch (error) {
                finish(error);
            }
            return;
        }
        const item = requests[index];
        api.fetchSchedule(api.scheduleDate(item[0]), function (error, payload) {
            if (error) {
                finish(error);
                return;
            }
            payloads[item[1]] = payload;
            next(index + 1);
        });
    }
    next(0);
}

function send(value, watchVersion, transport) {
    if (!value || (value.version >>> 0) === (watchVersion >>> 0) ||
        sendingVersion) return;
    if (failedVersion === (value.version >>> 0) && Date.now() < retryAfter)
        return;
    sendingVersion = value.version >>> 0;
    transport.sendSchedule(value, watchVersion, function (success) {
        if (success) {
            failedVersion = 0;
            retryAfter = 0;
        } else {
            failedVersion = value.version >>> 0;
            retryAfter = Date.now() + SCHEDULE_RETRY_MS;
            console.log("Schedule transfer failed; retrying after backoff");
        }
        sendingVersion = 0;
    });
}

function sync(watchVersion, transport) {
    const stored = readStored();
    if (stored)
        send(stored, watchVersion, transport);
    if (stored && Date.now() - stored.fetchedAt < SCHEDULE_CACHE_MS)
        return;
    refresh(stored, function (error, value) {
        if (error) {
            console.log("Schedule refresh failed: " + error);
            return;
        }
        send(value, watchVersion, transport);
    });
}

module.exports = { sync };
