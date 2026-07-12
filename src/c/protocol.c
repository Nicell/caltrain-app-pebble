#include "protocol.h"

#include <stdio.h>
#include <string.h>

#include "schedule_store.h"
#include "stations.generated.h"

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
  snprintf(buffer, sizeof(buffer), "%s", value);
  char *cursor = buffer;
  char *version_text = next_token(&cursor);
  char *length_text = next_token(&cursor);
  char *chunks_text = next_token(&cursor);
  uint32_t version, length, chunks;
  if (!parse_uint(version_text, &version) || !parse_uint(length_text, &length) ||
      !parse_uint(chunks_text, &chunks) || cursor || !version || length < 15 ||
      length > UINT16_MAX || chunks < 1 || chunks > SCHEDULE_MAX_CHUNKS ||
      chunks != (length + SCHEDULE_CHUNK_BYTES - 1) / SCHEDULE_CHUNK_BYTES)
    return false;
  meta->version = version;
  meta->length = (uint16_t)length;
  meta->chunks = (uint8_t)chunks;
  return true;
}

bool protocol_parse_live_response(const char *value, LiveResponse *response) {
  if (!value || !response) return false;
  char buffer[512];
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
        destination >= STATION_COUNT || late > UINT8_MAX || type > 3)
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
