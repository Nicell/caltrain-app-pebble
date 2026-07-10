#pragma once

#include <pebble.h>

#include "app_state.h"

int storage_load_preferred_station(void);
int storage_load_last_station(void);
void storage_set_nearest_mode(void);
void storage_set_preferred_station(int station);
void storage_save_last_station(int station);
bool storage_load_live_departures(int station, int32_t now,
                                  Departure *departures, int *count,
                                  int32_t *updated);
void storage_save_live_departures(int station, const Departure *departures,
                                  int count, int32_t updated);
