#include "schedule_store.h"

#include <stdlib.h>
#include <string.h>

#define PERSIST_SCHEDULE_META 10
#define PERSIST_SCHEDULE_BANK_0 100
#define PERSIST_SCHEDULE_BANK_1 200
#define SCHEDULE_MAGIC 0x31535443

typedef struct {
  uint32_t magic;
  uint32_t version;
  uint16_t length;
  uint8_t chunks;
  uint8_t bank;
} ScheduleMeta;

static int bank_key(uint8_t bank, uint8_t chunk) {
  return (bank ? PERSIST_SCHEDULE_BANK_1 : PERSIST_SCHEDULE_BANK_0) + chunk;
}

static bool meta_valid(const ScheduleMeta *meta) {
  return meta && meta->magic == SCHEDULE_MAGIC && meta->length >= 15 &&
         meta->chunks >= 1 && meta->chunks <= SCHEDULE_MAX_CHUNKS &&
         meta->bank <= 1 &&
         meta->chunks == (meta->length + SCHEDULE_CHUNK_BYTES - 1) /
                         SCHEDULE_CHUNK_BYTES;
}

static uint8_t *read_bank(const ScheduleMeta *meta, ScheduleIndex *index) {
  if (!meta_valid(meta)) return NULL;
  uint8_t *bytes = malloc(meta->length);
  if (!bytes) return NULL;
  uint16_t offset = 0;
  for (uint8_t chunk = 0; chunk < meta->chunks; chunk++) {
    uint16_t length = meta->length - offset;
    if (length > SCHEDULE_CHUNK_BYTES) length = SCHEDULE_CHUNK_BYTES;
    if (persist_read_data(bank_key(meta->bank, chunk), bytes + offset, length) != length) {
      free(bytes);
      return NULL;
    }
    offset += length;
  }
  if (schedule_codec_hash(bytes, meta->length) != meta->version ||
      !schedule_codec_index(bytes, meta->length, index)) {
    free(bytes);
    return NULL;
  }
  return bytes;
}

void schedule_store_init(ScheduleStore *store) {
  memset(store, 0, sizeof(*store));
  ScheduleMeta meta;
  if (persist_read_data(PERSIST_SCHEDULE_META, &meta, sizeof(meta)) != (int)sizeof(meta))
    return;
  ScheduleIndex index;
  uint8_t *bytes = read_bank(&meta, &index);
  if (!bytes) return;
  store->data = bytes;
  store->length = meta.length;
  store->version = meta.version;
  store->index = index;
}

void schedule_store_deinit(ScheduleStore *store) {
  free(store->data);
  memset(store, 0, sizeof(*store));
}

uint32_t schedule_store_version(const ScheduleStore *store) {
  return store->version;
}

bool schedule_store_begin_sync(ScheduleStore *store, uint32_t version,
                               uint16_t length, uint8_t chunks) {
  if (!version || version == store->version || length < 15 ||
      chunks < 1 || chunks > SCHEDULE_MAX_CHUNKS ||
      chunks != (length + SCHEDULE_CHUNK_BYTES - 1) / SCHEDULE_CHUNK_BYTES)
    return false;
  size_t capacity = persist_get_max_size();
  if (capacity < (size_t)length * 2 + 1024) return false;
  ScheduleMeta active;
  bool have_active = persist_read_data(PERSIST_SCHEDULE_META, &active, sizeof(active)) ==
                     (int)sizeof(active) && meta_valid(&active);
  store->sync_version = version;
  store->sync_length = length;
  store->sync_chunks = chunks;
  store->sync_next = 0;
  store->sync_bank = have_active ? 1 - active.bank : 0;
  return true;
}

static bool install_sync(ScheduleStore *store) {
  ScheduleMeta next = {
    .magic = SCHEDULE_MAGIC,
    .version = store->sync_version,
    .length = store->sync_length,
    .chunks = store->sync_chunks,
    .bank = store->sync_bank
  };
  ScheduleIndex index;
  uint8_t *bytes = read_bank(&next, &index);
  if (!bytes) return false;
  ScheduleMeta previous;
  bool had_previous = persist_read_data(PERSIST_SCHEDULE_META, &previous,
                                        sizeof(previous)) == (int)sizeof(previous) &&
                      meta_valid(&previous);
  if (persist_write_data(PERSIST_SCHEDULE_META, &next, sizeof(next)) !=
      (int)sizeof(next)) {
    free(bytes);
    return false;
  }
  free(store->data);
  store->data = bytes;
  store->length = next.length;
  store->version = next.version;
  store->index = index;
  if (had_previous && previous.bank != next.bank) {
    for (uint8_t chunk = 0; chunk < previous.chunks; chunk++)
      persist_delete(bank_key(previous.bank, chunk));
  }
  return true;
}

ScheduleChunkResult schedule_store_receive_chunk(ScheduleStore *store,
                                                  uint8_t index,
                                                  const uint8_t *bytes,
                                                  uint16_t length) {
  if (!store->sync_chunks || !bytes || index != store->sync_next ||
      index >= store->sync_chunks) return SCHEDULE_CHUNK_REJECTED;
  uint16_t offset = index * SCHEDULE_CHUNK_BYTES;
  uint16_t expected = store->sync_length - offset;
  if (expected > SCHEDULE_CHUNK_BYTES) expected = SCHEDULE_CHUNK_BYTES;
  if (length != expected ||
      persist_write_data(bank_key(store->sync_bank, index), bytes, length) != length) {
    store->sync_chunks = 0;
    return SCHEDULE_CHUNK_REJECTED;
  }
  store->sync_next++;
  if (store->sync_next != store->sync_chunks) return SCHEDULE_CHUNK_ACCEPTED;
  bool installed = install_sync(store);
  store->sync_chunks = 0;
  return installed ? SCHEDULE_CHUNK_INSTALLED : SCHEDULE_CHUNK_REJECTED;
}

static ScheduleServiceDay service_day(int day_offset, int32_t now) {
  time_t current = now;
  struct tm local = *localtime(&current);
  local.tm_mday += day_offset;
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_isdst = -1;
  time_t midnight = mktime(&local);
  struct tm normalized = *localtime(&midnight);
  ScheduleServiceDay result = {
    .weekday = normalized.tm_wday,
    .midnight = (int32_t)midnight
  };
  return result;
}

int schedule_store_departures(const ScheduleStore *store, int station,
                              int32_t now, Departure *departures, int capacity) {
  if (!store->data) return 0;
  ScheduleServiceDay days[3] = {
    service_day(-1, now), service_day(0, now), service_day(1, now)
  };
  return schedule_codec_departures(store->data, store->length, &store->index,
                                   station, days, 3, now, departures, capacity);
}

int schedule_store_route(const ScheduleStore *store, const Departure *departure,
                         int station, int32_t now, RouteStop *stops,
                         int capacity, int *boarding_index) {
  if (!store->data || !departure) return 0;
  ScheduleServiceDay days[3] = {
    service_day(-1, now), service_day(0, now), service_day(1, now)
  };
  int32_t scheduled_departure = departure->departure -
                                departure->minutes_late * 60;
  int count = schedule_codec_route(store->data, store->length, &store->index,
                                   departure->number, station,
                                   scheduled_departure, days, 3, stops,
                                   capacity, boarding_index);
  for (int index = 0; index < count; index++)
    stops[index].estimated = stops[index].scheduled +
                             departure->minutes_late * 60;
  return count;
}
