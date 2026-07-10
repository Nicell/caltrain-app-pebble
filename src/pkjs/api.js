const STATIONS = require("./stations.generated");

const API_ACTIVE_TRAINS = "https://api.caltrain.app/v1/caltrain/trains/active";
const API_SCHEDULE = "https://api.caltrain.app/v1/caltrain/schedule?date=";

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
    fetchJson(API_ACTIVE_TRAINS, 10000, callback);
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
    closestStation,
    fetchActive,
    fetchSchedule,
    resolveNearest,
    scheduleDate
};
