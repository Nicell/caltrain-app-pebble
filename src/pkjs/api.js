const STATIONS = require("./stations.generated");

const API_ACTIVE_TRAINS = "https://api.caltrain.app/v1/caltrain/trains/active";
const API_TRAIN = "https://api.caltrain.app/v1/caltrain/trains/";
const API_SCHEDULE = "https://api.caltrain.app/v1/caltrain/schedule?date=";
const ACTIVE_CACHE_MAX_AGE_MS = 2 * 60 * 1000;

let activeCache = null;
let activeCallbacks = null;

function closestStation(latitude, longitude) {
    const latitudeRadians = latitude * Math.PI / 180;
    let closest = STATIONS[0];
    let closestDistance = Infinity;
    for (let index = 0; index < STATIONS.length; index++) {
        const station = STATIONS[index];
        const dy = station[1] - latitude;
        const dx = (station[2] - longitude) * Math.cos(latitudeRadians);
        const distance = dx * dx + dy * dy;
        if (distance < closestDistance) {
            closest = station;
            closestDistance = distance;
        }
    }
    return closest[0];
}

function fetchJson(url, timeout, callback) {
    const request = new XMLHttpRequest();
    request.open("GET", url, true);
    request.timeout = timeout;
    request.onload = function () {
        if (request.status < 200 || request.status >= 300) {
            callback(new Error("HTTP " + request.status));
            return;
        }
        try {
            callback(null, JSON.parse(request.responseText));
        } catch (error) {
            callback(error);
        }
    };
    request.onerror = function () { callback(new Error("network error")); };
    request.ontimeout = function () { callback(new Error("timeout")); };
    request.send();
}

function fetchActive(callback) {
    const now = Date.now();
    if (activeCache && now >= activeCache.fetchedAt &&
        now - activeCache.fetchedAt < ACTIVE_CACHE_MAX_AGE_MS) {
        callback(null, activeCache.payload, activeCache.fetchedAt);
        return;
    }
    if (activeCallbacks) {
        activeCallbacks.push(callback);
        return;
    }
    activeCallbacks = [callback];
    fetchJson(API_ACTIVE_TRAINS, 10000, function (error, payload) {
        const callbacks = activeCallbacks;
        activeCallbacks = null;
        let fetchedAt = Date.now();
        if (!error && (!payload || !Array.isArray(payload.data)))
            error = new Error("invalid active response");
        if (!error) {
            activeCache = { payload: payload, fetchedAt: fetchedAt };
        } else {
            fetchedAt = 0;
        }
        for (let index = 0; index < callbacks.length; index++)
            callbacks[index](error, payload, fetchedAt);
    });
}

function activeTrain(payload, trainNumber) {
    const trains = payload && payload.data || [];
    for (let index = 0; index < trains.length; index++) {
        if (Number(trains[index].number) === Number(trainNumber))
            return trains[index];
    }
    return null;
}

function fetchTrain(trainNumber, callback) {
    fetchActive(function (activeError, payload, fetchedAt) {
        if (!activeError) {
            const cached = activeTrain(payload, trainNumber);
            if (cached) {
                callback(null, cached, fetchedAt);
                return;
            }
        }
        fetchJson(API_TRAIN + encodeURIComponent(trainNumber), 10000,
                  function (error, detailPayload) {
            if (!error && (!detailPayload || !detailPayload.data))
                error = new Error("train not active");
            if (!error && Number(detailPayload.data.number) !==
                          Number(trainNumber))
                error = new Error("invalid train response");
            callback(error, detailPayload && detailPayload.data,
                     error ? 0 : Date.now());
        });
    });
}

function resetActiveCacheForTests() {
    activeCache = null;
    activeCallbacks = null;
}

function fetchSchedule(date, callback) {
    fetchJson(API_SCHEDULE + date, 15000, function (error, payload) {
        if (!error && (!payload.data || !payload.data.trains))
            error = new Error("invalid schedule response");
        callback(error, payload);
    });
}

function scheduleDate(dayOfWeek, now) {
    const date = now ? new Date(now) : new Date();
    let delta = (dayOfWeek - date.getDay() + 7) % 7;
    if (!delta)
        delta = 7;
    date.setDate(date.getDate() + delta);
    return date.getFullYear() + "-" + (date.getMonth() + 1) + "-" + date.getDate();
}

function resolveNearest(callback) {
    navigator.geolocation.getCurrentPosition(function (position) {
        callback(null, closestStation(position.coords.latitude,
                                      position.coords.longitude));
    }, function (error) {
        callback(new Error("location " + error.code));
    }, {
        enableHighAccuracy: false,
        timeout: 7000,
        maximumAge: 15 * 60 * 1000
    });
}

module.exports = {
    ACTIVE_CACHE_MAX_AGE_MS,
    closestStation,
    fetchActive,
    fetchTrain,
    fetchSchedule,
    resetActiveCacheForTests,
    resolveNearest,
    scheduleDate
};
