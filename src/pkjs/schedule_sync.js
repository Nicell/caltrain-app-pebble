const api = require("./api");
const codec = require("./schedule_codec");

const SCHEDULE_CACHE_MS = 7 * 24 * 60 * 60 * 1000;
const SCHEDULE_STORAGE_KEY = "caltrain.schedule.v1";
let loading = false;
let sendingVersion = 0;
const waiters = [];

function readStored() {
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

function refresh(callback) {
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
                finish(null, store(codec.compactSchedule(
                    payloads.weekday, payloads.saturday, payloads.sunday)));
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
        sendingVersion === (value.version >>> 0)) return;
    sendingVersion = value.version >>> 0;
    transport.sendSchedule(value, watchVersion, function () {
        sendingVersion = 0;
    });
}

function sync(watchVersion, transport) {
    const stored = readStored();
    if (stored)
        send(stored, watchVersion, transport);
    if (stored && Date.now() - stored.fetchedAt < SCHEDULE_CACHE_MS)
        return;
    refresh(function (error, value) {
        if (error) {
            console.log("Schedule refresh failed: " + error);
            return;
        }
        send(value, watchVersion, transport);
    });
}

module.exports = { sync };
