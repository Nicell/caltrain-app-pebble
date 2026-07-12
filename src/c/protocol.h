#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_state.h"

typedef struct {
  uint32_t request_id;
  int station;
  int32_t updated;
  int count;
  Departure departures[MAX_DEPARTURES];
} LiveResponse;

typedef struct {
  uint32_t version;
  uint16_t length;
  uint8_t chunks;
} ScheduleMetaMessage;

bool protocol_parse_live_response(const char *value, LiveResponse *response);
bool protocol_parse_error_request_id(const char *value, uint32_t *request_id);
bool protocol_parse_schedule_meta(const char *value, ScheduleMetaMessage *meta);
