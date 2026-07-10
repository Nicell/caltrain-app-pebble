import test from "node:test";
import assert from "node:assert/strict";
import { createRequire } from "node:module";

const require = createRequire(import.meta.url);
const { closestStation } = require("../src/pkjs/api.js");
const {
	compactDepartures,
	compactSchedule,
	compactScheduleTemplate,
	parseScheduleTime,
	scheduleVersion
} = require("../src/pkjs/schedule_codec.js");
const generatedStations = require("../src/pkjs/stations.generated.js");
const sourceStations = require("../src/common/stations.json");
const protocol = require("../src/pkjs/protocol.generated.js");
const sourceProtocol = require("../package.json").pebble.messageKeys;
const { payloadValue } = require("../src/pkjs/index.js");

function train(number, first, middle, last, departureTime, minutesLate = 0) {
	return {
		number,
		type: "Local",
		stops: [
			{ station: first, estimatedDepartureDate: new Date(departureTime - 600000).toISOString() },
			{ station: middle, estimatedDepartureDate: new Date(departureTime).toISOString(), minutesLate },
			{ station: last, estimatedDepartureDate: new Date(departureTime + 600000).toISOString() }
		]
	};
}

function decode(payload) {
	const fields = payload.split(",");
	const count = Number(fields[2]);
	const departures = [];
	for (let index = 0; index < count; index++) {
		const offset = 3 + index * 5;
		departures.push(fields.slice(offset, offset + 5).map(Number));
	}
	return { station: fields[0], updatedAt: Number(fields[1]), departures };
}

test("finds the nearest official station", () => {
	assert.equal(closestStation(37.444, -122.165), "Palo Alto");
	assert.equal(closestStation(37.7765, -122.395), "San Francisco");
});

test("generated station and protocol contracts match their sources", () => {
	assert.deepEqual(generatedStations, sourceStations);
	assert.deepEqual(protocol, sourceProtocol);
	assert.deepEqual(protocol, {
		REQUEST: 1,
		RESPONSE: 2,
		ERROR: 3,
		READY: 4,
		SCHEDULE_VERSION: 5,
		SCHEDULE_META: 6,
		SCHEDULE_CHUNK: 7,
		SCHEDULE_CHUNK_INDEX: 8
	});
});

test("reads named physical MultiJS and numeric emulator payload keys", () => {
	assert.equal(payloadValue({ REQUEST: "San Francisco" }, "REQUEST", 1),
		"San Francisco");
	assert.equal(payloadValue({ 1: "Palo Alto" }, "REQUEST", 1), "Palo Alto");
	assert.equal(payloadValue({ SCHEDULE_VERSION: 42 }, "SCHEDULE_VERSION", 5), 42);
	assert.equal(payloadValue({ 5: 7 }, "SCHEDULE_VERSION", 5), 7);
});

test("sorts and encodes ten departures in the native wire format", () => {
	const now = Date.now();
	const trains = Array.from({ length: 12 }, (_, index) =>
		train(200 + index, "San Francisco", "Palo Alto", "San Jose Diridon", now + (12 - index) * 60000, index === 4 ? 3 : 0)
	);
	const payload = compactDepartures(trains, "Palo Alto");
	const decoded = decode(payload);
	assert.equal(decoded.departures.length, 10);
	assert.deepEqual(decoded.departures.map(row => row[0]), [211, 210, 209, 208, 207, 206, 205, 204, 203, 202]);
	assert.equal(decoded.departures[7][3], 3);
	assert.equal(decoded.departures[0][4], 1);
	assert.ok(payload.length < 512);
});

test("drops terminal arrivals and stale departures", () => {
	const now = Date.now();
	const terminal = train(101, "San Jose Diridon", "San Francisco", "San Francisco", now + 300000);
	const stale = train(102, "San Francisco", "Palo Alto", "San Jose Diridon", now - 121000);
	assert.equal(decode(compactDepartures([terminal, stale], "San Francisco")).departures.length, 0);
});

function schedulePayload(trains) {
	return { data: { trains } };
}

function scheduledTrain(number, type, stops) {
	return {
		number,
		type,
		stops: stops.map(([station, time]) => ({
			station,
			scheduledDepartureTime: time
		}))
	};
}

test("parses scheduled clock times", () => {
	assert.equal(parseScheduleTime("12:05 AM"), 5);
	assert.equal(parseScheduleTime("12:05 PM"), 725);
	assert.equal(parseScheduleTime("11:59 PM"), 1439);
	assert.equal(parseScheduleTime("bad"), -1);
});

test("compacts a service day with midnight rollover", () => {
	const payload = schedulePayload([
		scheduledTrain(174, "Local", [
			["San Francisco", "11:25 PM"],
			["Palo Alto", "12:14 AM"],
			["San Jose Diridon", "12:42 AM"]
		]),
		scheduledTrain(176, "Limited", [
			["San Francisco", "12:05 AM"],
			["Palo Alto", "12:54 AM"]
		])
	]);
	const bytes = compactScheduleTemplate(payload);
	assert.equal(bytes[0] | bytes[1] << 8, 2);
	assert.ok(bytes.length < 24);
	// The second train begins after midnight, so its encoded service-day
	// minute is 24:05 rather than 00:05.
	const secondOffset = 2 + (5 + 1 + 2 * 2);
	assert.equal(bytes[secondOffset + 2] | bytes[secondOffset + 3] << 8, 1445);
});

test("deduplicates identical weekend templates and hashes deterministically", () => {
	const weekday = schedulePayload([
		scheduledTrain(101, "Local", [
			["San Jose Diridon", "5:08 AM"],
			["Palo Alto", "5:35 AM"],
			["San Francisco", "6:26 AM"]
		])
	]);
	const weekend = schedulePayload([
		scheduledTrain(201, "Local", [
			["San Jose Diridon", "7:08 AM"],
			["Palo Alto", "7:35 AM"],
			["San Francisco", "8:26 AM"]
		])
	]);
	const bytes = compactSchedule(weekday, weekend, weekend);
	assert.deepEqual(bytes.slice(0, 6), [67, 84, 83, 49, 1, 2]);
	assert.deepEqual(bytes.slice(6, 13), [0, 1, 1, 1, 1, 1, 0]);
	assert.equal(scheduleVersion(bytes), scheduleVersion(bytes.slice()));
	assert.ok(bytes.length < 64);
});
