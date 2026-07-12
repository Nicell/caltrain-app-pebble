#include "schedule_codec.h"

#include <string.h>

static uint16_t read_u16(const uint8_t *bytes) {
  return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

uint32_t schedule_codec_hash(const uint8_t *bytes, uint16_t length) {
  uint32_t hash = 2166136261u;
  for (uint16_t index = 0; index < length; index++) {
    hash ^= bytes[index];
    hash *= 16777619u;
  }
  return hash ? hash : 1;
}

static bool skip_template(const uint8_t *bytes, uint16_t length,
                          uint16_t offset, uint16_t *next) {
  if (offset > length || length - offset < 2) return false;
  uint16_t train_count = read_u16(bytes + offset);
  uint32_t cursor = offset + 2;
  for (uint16_t train = 0; train < train_count; train++) {
    if (cursor > length || length - cursor < 6) return false;
    const uint8_t *item = bytes + cursor;
    uint8_t stop_count = (item[4] & 31) + 1;
    uint16_t size = 6 + (stop_count - 1) * 2;
    if ((item[4] >> 5) > 3 || length - cursor < size ||
        item[5] >= STATION_COUNT) return false;
    for (uint8_t stop = 1; stop < stop_count; stop++) {
      if (item[6 + (stop - 1) * 2] >= STATION_COUNT) return false;
    }
    cursor += size;
  }
  if (cursor > UINT16_MAX) return false;
  *next = (uint16_t)cursor;
  return true;
}

bool schedule_codec_index(const uint8_t *bytes, uint16_t length,
                          ScheduleIndex *index) {
  if (!bytes || !index || length < 15 || bytes[0] != 'C' ||
      bytes[1] != 'T' || bytes[2] != 'S' || bytes[3] != '1' ||
      bytes[4] != 1 || bytes[5] < 1 || bytes[5] > SCHEDULE_MAX_TEMPLATES)
    return false;
  memset(index, 0, sizeof(*index));
  index->template_count = bytes[5];
  for (int day = 0; day < 7; day++) {
    if (bytes[6 + day] >= index->template_count) return false;
    index->day_template[day] = bytes[6 + day];
  }
  uint16_t cursor = 13;
  for (uint8_t template = 0; template < index->template_count; template++) {
    index->template_offsets[template] = cursor;
    if (!skip_template(bytes, length, cursor, &cursor)) return false;
  }
  return cursor == length;
}

static void insert_departure(Departure departure, int32_t cutoff,
                             Departure *departures, int *count, int capacity) {
  if (departure.departure < cutoff || capacity <= 0) return;
  int index;
  if (*count < capacity) {
    index = (*count)++;
  } else {
    if (departure.departure >= departures[capacity - 1].departure) return;
    index = capacity - 1;
  }
  departures[index] = departure;
  while (index > 0 && departures[index].departure < departures[index - 1].departure) {
    Departure swap = departures[index - 1];
    departures[index - 1] = departures[index];
    departures[index] = swap;
    index--;
  }
}

int schedule_codec_departures(const uint8_t *bytes, uint16_t length,
                              const ScheduleIndex *index, int station,
                              const ScheduleServiceDay *days, int day_count,
                              int32_t now, Departure *departures, int capacity) {
  if (!bytes || !index || !days || !departures || station < 0 ||
      station >= STATION_COUNT || capacity < 1) return 0;
  int count = 0;
  int32_t cutoff = now - 120;
  for (int day = 0; day < day_count; day++) {
    if (days[day].weekday < 0 || days[day].weekday > 6) continue;
    uint8_t template = index->day_template[days[day].weekday];
    if (template >= index->template_count) continue;
    uint16_t offset = index->template_offsets[template];
    if (offset > length || length - offset < 2) continue;
    uint16_t train_count = read_u16(bytes + offset);
    const uint8_t *item = bytes + offset + 2;
    for (uint16_t train = 0; train < train_count; train++) {
      uint8_t stop_count = (item[4] & 31) + 1;
      uint16_t minute = read_u16(item + 2);
      int departure_minute = item[5] == station ? minute : -1;
      uint8_t destination = item[5];
      for (uint8_t stop = 1; stop < stop_count; stop++) {
        const uint8_t *pair = item + 6 + (stop - 1) * 2;
        destination = pair[0];
        minute += pair[1];
        if (destination == station) departure_minute = minute;
      }
      if (departure_minute >= 0 && destination != station) {
        Departure departure = {
          .number = read_u16(item),
          .departure = days[day].midnight + departure_minute * 60,
          .destination = destination,
          .minutes_late = 0,
          .type = item[4] >> 5,
          .source = DATA_SOURCE_SCHEDULE
        };
        insert_departure(departure, cutoff, departures, &count, capacity);
      }
      item += 6 + (stop_count - 1) * 2;
    }
  }
  return count;
}

int schedule_codec_route(const uint8_t *bytes, uint16_t length,
                         const ScheduleIndex *index, int32_t train_number,
                         int station, int32_t scheduled_departure,
                         const ScheduleServiceDay *days, int day_count,
                         RouteStop *stops, int capacity, int *boarding_index) {
  if (!bytes || !index || !days || !stops || !boarding_index || capacity < 1 ||
      station < 0 || station >= STATION_COUNT) return 0;
  int best_count = 0;
  int best_boarding = 0;
  int32_t best_difference = INT32_MAX;
  RouteStop candidate[MAX_ROUTE_STOPS];
  for (int day = 0; day < day_count; day++) {
    if (days[day].weekday < 0 || days[day].weekday > 6) continue;
    uint8_t template = index->day_template[days[day].weekday];
    if (template >= index->template_count) continue;
    uint16_t offset = index->template_offsets[template];
    if (offset > length || length - offset < 2) continue;
    uint16_t train_count = read_u16(bytes + offset);
    const uint8_t *item = bytes + offset + 2;
    for (uint16_t train = 0; train < train_count; train++) {
      uint8_t stop_count = (item[4] & 31) + 1;
      if (read_u16(item) == (uint16_t)train_number) {
        uint16_t minute = read_u16(item + 2);
        int candidate_count = stop_count;
        if (candidate_count > capacity) candidate_count = capacity;
        int candidate_boarding = -1;
        for (int stop = 0; stop < candidate_count; stop++) {
          uint8_t station_id;
          if (!stop) {
            station_id = item[5];
          } else {
            const uint8_t *pair = item + 6 + (stop - 1) * 2;
            station_id = pair[0];
            minute += pair[1];
          }
          candidate[stop] = (RouteStop) {
            .scheduled = days[day].midnight + minute * 60,
            .estimated = days[day].midnight + minute * 60,
            .station = station_id
          };
          if (station_id == station) candidate_boarding = stop;
        }
        if (candidate_boarding >= 0) {
          int32_t difference = candidate[candidate_boarding].scheduled -
                               scheduled_departure;
          if (difference < 0) difference = -difference;
          if (difference < best_difference) {
            best_difference = difference;
            best_count = candidate_count;
            best_boarding = candidate_boarding;
            memcpy(stops, candidate, candidate_count * sizeof(RouteStop));
          }
        }
      }
      item += 6 + (stop_count - 1) * 2;
    }
  }
  *boarding_index = best_boarding;
  return best_count;
}
