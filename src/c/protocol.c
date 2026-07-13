#include "protocol.h"

#include <stdio.h>
#include <string.h>

#include "stations.generated.h"

#define PROTOCOL_SCHEDULE_CHUNK_BYTES 240
#define PROTOCOL_SCHEDULE_MAX_CHUNKS 64

static char *next_token(char **cursor) {
  if (!cursor || !*cursor) return NULL;
  char *token = *cursor;
  char *comma = strchr(token, ',');
  if (comma) {
    *comma = '\0';
    *cursor = comma + 1;
  } else {
    *cursor = NULL;
  }
  return token;
}

static bool parse_uint(const char *text, uint32_t *value) {
  if (!text || !*text || !value) return false;
  uint32_t parsed = 0;
  while (*text) {
    if (*text < '0' || *text > '9') return false;
    uint32_t digit = *text - '0';
    if (parsed > (UINT32_MAX - digit) / 10) return false;
    parsed = parsed * 10 + digit;
    text++;
  }
  *value = parsed;
  return true;
}

bool protocol_parse_schedule_meta(const char *value, ScheduleMetaMessage *meta) {
  if (!value || !meta) return false;
  char buffer[48];
  if (strlen(value) >= sizeof(buffer)) return false;
  snprintf(buffer, sizeof(buffer), "%s", value);
  char *cursor = buffer;
  char *version_text = next_token(&cursor);
  char *length_text = next_token(&cursor);
  char *chunks_text = next_token(&cursor);
  uint32_t version, length, chunks;
  if (!parse_uint(version_text, &version) || !parse_uint(length_text, &length) ||
      !parse_uint(chunks_text, &chunks) || cursor || !version || length < 15 ||
      length > UINT16_MAX || chunks < 1 ||
      chunks > PROTOCOL_SCHEDULE_MAX_CHUNKS ||
      chunks != (length + PROTOCOL_SCHEDULE_CHUNK_BYTES - 1) /
                PROTOCOL_SCHEDULE_CHUNK_BYTES)
    return false;
  meta->version = version;
  meta->length = (uint16_t)length;
  meta->chunks = (uint8_t)chunks;
  return true;
}

bool protocol_parse_live_response(const char *value, LiveResponse *response) {
  if (!value || !response) return false;
  char buffer[512];
  if (strlen(value) >= sizeof(buffer)) return false;
  snprintf(buffer, sizeof(buffer), "%s", value);
  char *cursor = buffer;
  char *request_id_text = next_token(&cursor);
  char *station = next_token(&cursor);
  char *updated_text = next_token(&cursor);
  char *count_text = next_token(&cursor);
  uint32_t request_id, updated, count;
  int station_id = station ? station_index(station) : -1;
  if (!parse_uint(request_id_text, &request_id) || !request_id ||
      station_id < 0 || !parse_uint(updated_text, &updated) || !updated ||
      updated > INT32_MAX ||
      !parse_uint(count_text, &count) || count > MAX_DEPARTURES)
    return false;
  response->request_id = request_id;
  response->station = station_id;
  response->updated = (int32_t)updated;
  response->count = (int)count;
  for (uint32_t index = 0; index < count; index++) {
    char *number_text = next_token(&cursor);
    char *destination_text = next_token(&cursor);
    char *departure_text = next_token(&cursor);
    char *late_text = next_token(&cursor);
    char *type_text = next_token(&cursor);
    uint32_t number, destination, departure, late, type;
    if (!parse_uint(number_text, &number) ||
        !parse_uint(destination_text, &destination) ||
        !parse_uint(departure_text, &departure) ||
        !parse_uint(late_text, &late) || !parse_uint(type_text, &type) ||
        number > UINT16_MAX || destination >= STATION_COUNT ||
        late > UINT8_MAX || type > 3)
      return false;
    response->departures[index] = (Departure) {
      .number = (int32_t)number,
      .departure = (int32_t)departure,
      .destination = (uint8_t)destination,
      .minutes_late = (uint8_t)late,
      .type = (uint8_t)type,
      .source = DATA_SOURCE_LIVE
    };
  }
  return cursor == NULL;
}

bool protocol_parse_detail_response(const char *value,
                                    DetailResponse *response) {
  if (!value || !response) return false;
  char buffer[512];
  if (strlen(value) >= sizeof(buffer)) return false;
  snprintf(buffer, sizeof(buffer), "%s", value);
  char *cursor = buffer;
  char *request_id_text = next_token(&cursor);
  char *train_text = next_token(&cursor);
  char *updated_text = next_token(&cursor);
  char *count_text = next_token(&cursor);
  uint32_t request_id, train, updated, count;
  if (!parse_uint(request_id_text, &request_id) || !request_id ||
      !parse_uint(train_text, &train) || !train || train > UINT16_MAX ||
      !parse_uint(updated_text, &updated) || !updated || updated > INT32_MAX ||
      !parse_uint(count_text, &count) || !count || count > MAX_ROUTE_STOPS)
    return false;
  bool seen[STATION_COUNT] = { false };
  response->request_id = request_id;
  response->train_number = (int32_t)train;
  response->updated = (int32_t)updated;
  response->count = (int)count;
  for (uint32_t index = 0; index < count; index++) {
    char *station_text = next_token(&cursor);
    char *late_text = next_token(&cursor);
    uint32_t station, late;
    if (!parse_uint(station_text, &station) || station >= STATION_COUNT ||
        seen[station] || !parse_uint(late_text, &late) || late > UINT8_MAX)
      return false;
    seen[station] = true;
    response->stops[index] = (DetailStop) {
      .station = (uint8_t)station,
      .minutes_late = (uint8_t)late
    };
  }
  return cursor == NULL;
}

bool protocol_parse_error_request_id(const char *value, uint32_t *request_id) {
  if (!value || !request_id) return false;
  const char *separator = strchr(value, '|');
  if (!separator || separator == value || separator - value >= 16) return false;
  char buffer[16];
  size_t length = (size_t)(separator - value);
  memcpy(buffer, value, length);
  buffer[length] = '\0';
  return parse_uint(buffer, request_id) && *request_id != 0;
}
