import test from "node:test";
import assert from "node:assert/strict";
import { createRequire } from "node:module";

const require = createRequire(import.meta.url);
const api = require("../src/pkjs/api.js");
const { closestStation } = api;
const {
	compactDepartures,
	compactSchedule,
	compactScheduleTemplate,
	compactTrainDetail,
	parseScheduleTime,
	scheduleVersion
} = require("../src/pkjs/schedule_codec.js");
const generatedStations = require("../src/pkjs/stations.generated.js");
const sourceStations = require("../src/common/stations.json");
const protocol = require("../src/pkjs/protocol.generated.js");
const sourceProtocol = require("../package.json").pebble.messageKeys;
const { payloadValue } = require("../src/pkjs/index.js");
const transport = require("../src/pkjs/transport.js");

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
	const count = Number(fields[3]);
	const departures = [];
	for (let index = 0; index < count; index++) {
		const offset = 4 + index * 5;
		departures.push(fields.slice(offset, offset + 5).map(Number));
	}
	return {
		requestId: Number(fields[0]),
		station: fields[1],
		updatedAt: Number(fields[2]),
		departures
	};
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
		SCHEDULE_CHUNK_INDEX: 8,
		REQUEST_ID: 9,
		SCHEDULE_STATUS: 10,
		DETAIL_REQUEST: 11,
		DETAIL_RESPONSE: 12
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
	const payload = compactDepartures(trains, "Palo Alto", undefined, 42);
	const decoded = decode(payload);
	assert.equal(decoded.requestId, 42);
	assert.equal(decoded.station, "Palo Alto");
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
	assert.equal(decode(compactDepartures(
		[terminal, stale], "San Francisco", now, 7)).departures.length, 0);
});

test("preserves original fetch time and full-byte severe delays", () => {
	const fetchedAt = Date.now() - 90000;
	const now = Date.now();
	const delayed = train(777, "San Francisco", "Palo Alto",
		"San Jose Diridon", now + 180000, 180);
	const decoded = decode(compactDepartures(
		[delayed], "Palo Alto", fetchedAt, 12, now));
	assert.equal(decoded.updatedAt, Math.floor(fetchedAt / 1000));
	assert.equal(decoded.departures[0][3], 180);
	delayed.stops[1].minutesLate = 999;
	assert.equal(decode(compactDepartures(
		[delayed], "Palo Alto", fetchedAt, 13, now)).departures[0][3], 255);
});

test("validates and compacts every train-detail stop", () => {
	const now = Date.now();
	const value = compactTrainDetail({
		number: 141,
		stops: [
			{ station: "San Francisco", minutesLate: 0 },
			{ station: "Palo Alto", minutesLate: 125 },
			{ station: "San Jose Diridon", minutesLate: 130 }
		]
	}, now, 44);
	assert.deepEqual(value.split(",").map(Number), [
		44, 141, Math.floor(now / 1000), 3, 0, 0, 15, 125, 24, 130
	]);
	assert.throws(() => compactTrainDetail({
		number: 141,
		stops: [
			{ station: "Palo Alto", minutesLate: 0 },
			{ station: "Palo Alto", minutesLate: 1 }
		]
	}, now, 1), /invalid/);
});

test("coalesces active fetches and reuses the original timestamp", async () => {
	api.resetActiveCacheForTests();
	const requests = [];
	const realXhr = globalThis.XMLHttpRequest;
	const realNow = Date.now;
	let now = 1000000;
	Date.now = () => now;
	globalThis.XMLHttpRequest = class {
		open(method, url) { this.url = url; }
		send() { requests.push(this); }
	};
	try {
		const first = new Promise(resolve => api.fetchActive(
			(error, payload, fetchedAt) => resolve({ error, payload, fetchedAt })));
		const second = new Promise(resolve => api.fetchActive(
			(error, payload, fetchedAt) => resolve({ error, payload, fetchedAt })));
		assert.equal(requests.length, 1);
		requests[0].status = 200;
		requests[0].responseText = JSON.stringify({ data: [{ number: 141 }] });
		requests[0].onload();
		assert.equal((await first).fetchedAt, 1000000);
		assert.equal((await second).fetchedAt, 1000000);

		now += 90000;
		const reused = await new Promise(resolve => api.fetchActive(
			(error, payload, fetchedAt) => resolve({ error, payload, fetchedAt })));
		assert.equal(requests.length, 1);
		assert.equal(reused.fetchedAt, 1000000);
		const detail = await new Promise(resolve => api.fetchTrain(
			141, (error, trainValue, fetchedAt) =>
				resolve({ error, trainValue, fetchedAt })));
		assert.equal(requests.length, 1);
		assert.equal(detail.trainValue.number, 141);
		assert.equal(detail.fetchedAt, 1000000);
	} finally {
		Date.now = realNow;
		globalThis.XMLHttpRequest = realXhr;
		api.resetActiveCacheForTests();
	}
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

test("rejects an empty or substantially invalid schedule template", () => {
	assert.throws(() => compactScheduleTemplate(schedulePayload([])), /empty/);
	const trains = Array.from({ length: 20 }, (_, index) =>
		scheduledTrain(300 + index, "Local", [
			[index < 3 ? "Unknown Station" : "Palo Alto", "1:00 PM"],
			["San Jose Diridon", "1:30 PM"]
		])
	);
	assert.throws(() => compactScheduleTemplate(schedulePayload(trains)),
		/rejected/);
});

test("waits for watch acceptance and installation during schedule transfer", async () => {
	const messages = [];
	transport.init({
		sendAppMessage(message, success) {
			messages.push(message);
			success();
		}
	});
	const completed = new Promise(resolve => {
		transport.sendSchedule({
			version: 123,
			bytes: Array.from({ length: 241 }, (_, index) => index & 255)
		}, 0, resolve);
	});
	await new Promise(resolve => setTimeout(resolve, 10));
	assert.equal(messages.length, 1);
	assert.ok(messages[0][protocol.SCHEDULE_META]);

	transport.handleScheduleStatus("accepted,123");
	for (let attempt = 0; attempt < 20 && messages.length < 3; attempt++)
		await new Promise(resolve => setTimeout(resolve, 20));
	assert.equal(messages.length, 3);
	assert.equal(messages[1][protocol.SCHEDULE_CHUNK_INDEX], 0);
	assert.equal(messages[2][protocol.SCHEDULE_CHUNK_INDEX], 1);

	transport.handleScheduleStatus("installed,123");
	assert.equal(await completed, true);
});
