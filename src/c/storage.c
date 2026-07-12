#include "storage.h"

#include <string.h>

#define PERSIST_PREFERRED 1
#define PERSIST_LAST_STATION 2
#define PERSIST_CACHE 3
#define CACHE_MAGIC 0x43545233
#define LIVE_CACHE_MAX_AGE_SECONDS (60 * 60)
#define CACHE_CHECKPOINT_SECONDS (15 * 60)

typedef struct {
  uint32_t magic;
  int16_t station;
  int16_t count;
  int32_t updated;
  Departure departures[MAX_DEPARTURES];
} DepartureCache;

static bool s_last_station_known;
static int s_last_station;

static bool departure_equal(const Departure *left, const Departure *right) {
  return left->number == right->number &&
         left->departure == right->departure &&
         left->destination == right->destination &&
         left->minutes_late == right->minutes_late &&
         left->type == right->type;
}

static bool cache_rows_equal(const DepartureCache *cache, int station,
                             const Departure *departures, int count) {
  if (!cache || cache->magic != CACHE_MAGIC || cache->station != station ||
      cache->count != count || (count && !departures)) return false;
  for (int index = 0; index < count; index++) {
    if (!departure_equal(&cache->departures[index], &departures[index]))
      return false;
  }
  return true;
}

int storage_load_preferred_station(void) {
  if (!persist_exists(PERSIST_PREFERRED)) return -1;
  int station = persist_read_int(PERSIST_PREFERRED);
  return station >= 0 && station < STATION_COUNT ? station : -1;
}

int storage_load_last_station(void) {
  int station = persist_exists(PERSIST_LAST_STATION) ?
                persist_read_int(PERSIST_LAST_STATION) : 15;
  s_last_station = station >= 0 && station < STATION_COUNT ? station : 15;
  s_last_station_known = true;
  return s_last_station;
}

void storage_set_nearest_mode(void) {
  persist_delete(PERSIST_PREFERRED);
}

void storage_set_preferred_station(int station) {
  if (station < 0 || station >= STATION_COUNT) return;
  persist_write_int(PERSIST_PREFERRED, station);
  if (!s_last_station_known || s_last_station != station)
    persist_write_int(PERSIST_LAST_STATION, station);
  s_last_station = station;
  s_last_station_known = true;
}

void storage_save_last_station(int station) {
  if (station < 0 || station >= STATION_COUNT ||
      (s_last_station_known && s_last_station == station)) return;
  persist_write_int(PERSIST_LAST_STATION, station);
  s_last_station = station;
  s_last_station_known = true;
}

bool storage_load_live_departures(int station, int32_t now,
                                  Departure *departures, int *count,
                                  int32_t *updated) {
  DepartureCache cache;
  if (!departures || !count || !updated ||
      persist_read_data(PERSIST_CACHE, &cache, sizeof(cache)) != (int)sizeof(cache) ||
      cache.magic != CACHE_MAGIC || cache.station != station || cache.count < 0 ||
      cache.count > MAX_DEPARTURES) return false;
  if (cache.updated > 0 && now >= cache.updated &&
      now - cache.updated >= LIVE_CACHE_MAX_AGE_SECONDS) return false;
  *count = 0;
  for (int index = 0; index < cache.count; index++) {
    if (cache.departures[index].departure >= now - 120) {
      departures[*count] = cache.departures[index];
      departures[*count].source = DATA_SOURCE_CACHED_LIVE;
      (*count)++;
    }
  }
  *updated = cache.updated;
  return true;
}

void storage_save_live_departures(int station, const Departure *departures,
                                  int count, int32_t updated) {
  if (count < 0) count = 0;
  if (count > MAX_DEPARTURES) count = MAX_DEPARTURES;
  DepartureCache previous;
  bool have_previous =
    persist_read_data(PERSIST_CACHE, &previous, sizeof(previous)) ==
    (int)sizeof(previous);
  bool checkpoint_due = !have_previous ||
    (updated > previous.updated &&
     updated - previous.updated >= CACHE_CHECKPOINT_SECONDS);
  if (have_previous && cache_rows_equal(&previous, station, departures, count) &&
      !checkpoint_due) return;
  DepartureCache cache = {
    .magic = CACHE_MAGIC,
    .station = station,
    .count = count,
    .updated = updated
  };
  if (count && departures)
    memcpy(cache.departures, departures, count * sizeof(Departure));
  persist_write_data(PERSIST_CACHE, &cache, sizeof(cache));
}
