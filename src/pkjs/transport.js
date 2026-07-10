const KEYS = require("./protocol.generated");

const SCHEDULE_CHUNK_BYTES = 240;
const SCHEDULE_CHUNK_DELAY_MS = 75;
const highPriority = [];
const lowPriority = [];
let pebble = null;
let sending = false;
let nextGroup = 1;
const groupCallbacks = {};

function init(instance) {
    pebble = instance;
}

function removeGroup(group) {
    for (let index = highPriority.length - 1; index >= 0; index--) {
        if (highPriority[index].group === group) highPriority.splice(index, 1);
    }
    for (let index = lowPriority.length - 1; index >= 0; index--) {
        if (lowPriority[index].group === group) lowPriority.splice(index, 1);
    }
}

function finishGroup(group, success) {
    const callback = groupCallbacks[group];
    delete groupCallbacks[group];
    if (callback) callback(success);
}

function pump() {
    if (sending || !pebble)
        return;
    const item = highPriority.shift() || lowPriority.shift();
    if (!item)
        return;
    sending = true;
    pebble.sendAppMessage(item.message, function () {
        sending = false;
        if (item.complete) item.complete(true);
        if (item.low)
            setTimeout(pump, SCHEDULE_CHUNK_DELAY_MS);
        else
            pump();
    }, function (error) {
        console.log("AppMessage failed: " + JSON.stringify(error));
        sending = false;
        if (item.group) {
            removeGroup(item.group);
            finishGroup(item.group, false);
        }
        if (item.complete) item.complete(false);
        if (item.low)
            setTimeout(pump, SCHEDULE_CHUNK_DELAY_MS);
        else
            pump();
    });
}

function enqueue(message, low, group, complete) {
    (low ? lowPriority : highPriority).push({
        message: message,
        low: low,
        group: group || 0,
        complete: complete
    });
    pump();
}

function sendValue(key, value) {
    const message = {};
    message[key] = value;
    enqueue(message, false);
}

function sendSchedule(value, watchVersion, complete) {
    if (!value || (value.version >>> 0) === (watchVersion >>> 0)) {
        if (complete) complete(true);
        return;
    }
    const bytes = value.bytes;
    const chunks = Math.ceil(bytes.length / SCHEDULE_CHUNK_BYTES);
    const group = nextGroup++;
    groupCallbacks[group] = complete;
    const meta = {};
    meta[KEYS.SCHEDULE_META] = value.version + "," + bytes.length + "," + chunks;
    enqueue(meta, true, group);
    for (let index = 0; index < chunks; index++) {
        const message = {};
        message[KEYS.SCHEDULE_CHUNK_INDEX] = index;
        message[KEYS.SCHEDULE_CHUNK] = bytes.slice(index * SCHEDULE_CHUNK_BYTES,
            (index + 1) * SCHEDULE_CHUNK_BYTES);
        enqueue(message, true, group, index === chunks - 1 ? function () {
            finishGroup(group, true);
        } : null);
    }
    console.log("Queued " + bytes.length + " byte offline schedule in " +
                chunks + " chunks");
}

module.exports = { init, sendSchedule, sendValue };
