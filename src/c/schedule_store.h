#pragma once

#include <pebble.h>

#include "schedule_codec.h"

#define SCHEDULE_CHUNK_BYTES 240
#define SCHEDULE_MAX_CHUNKS 64

typedef enum {
  SCHEDULE_CHUNK_REJECTED,
  SCHEDULE_CHUNK_ACCEPTED,
  SCHEDULE_CHUNK_INSTALLED
} ScheduleChunkResult;

typedef struct {
  uint8_t *data;
  uint16_t length;
  uint32_t version;
  ScheduleIndex index;
  uint32_t sync_version;
  uint16_t sync_length;
  uint8_t sync_chunks;
  uint8_t sync_next;
  uint8_t sync_bank;
} ScheduleStore;

void schedule_store_init(ScheduleStore *store);
void schedule_store_deinit(ScheduleStore *store);
uint32_t schedule_store_version(const ScheduleStore *store);
bool schedule_store_begin_sync(ScheduleStore *store, uint32_t version,
                               uint16_t length, uint8_t chunks);
ScheduleChunkResult schedule_store_receive_chunk(ScheduleStore *store,
                                                  uint8_t index,
                                                  const uint8_t *bytes,
                                                  uint16_t length);
int schedule_store_departures(const ScheduleStore *store, int station,
                              int32_t now, Departure *departures, int capacity);
int schedule_store_route(const ScheduleStore *store, const Departure *departure,
                         int station, int32_t now, RouteStop *stops,
                         int capacity, int *boarding_index);
