#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_state.h"

#define SCHEDULE_MAX_TEMPLATES 7

typedef struct {
  uint8_t template_count;
  uint8_t day_template[7];
  uint16_t template_offsets[SCHEDULE_MAX_TEMPLATES];
} ScheduleIndex;

typedef struct {
  int weekday;
  int32_t midnight;
} ScheduleServiceDay;

uint32_t schedule_codec_hash(const uint8_t *bytes, uint16_t length);
bool schedule_codec_index(const uint8_t *bytes, uint16_t length,
                          ScheduleIndex *index);
int schedule_codec_departures(const uint8_t *bytes, uint16_t length,
                              const ScheduleIndex *index, int station,
                              const ScheduleServiceDay *days, int day_count,
                              int32_t now, Departure *departures, int capacity);
int schedule_codec_route(const uint8_t *bytes, uint16_t length,
                         const ScheduleIndex *index, int32_t train_number,
                         int station, int32_t scheduled_departure,
                         const ScheduleServiceDay *days, int day_count,
                         RouteStop *stops, int capacity, int *boarding_index);
