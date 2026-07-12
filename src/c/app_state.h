#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "stations.generated.h"

#define MAX_DEPARTURES 16
#define MAX_ROUTE_STOPS 31
#define PICKER_COUNT (STATION_COUNT + 1)
#define PICKER_VISIBLE_ROWS 5
#define ROUTE_VISIBLE_ROWS 4
#define DEPARTURE_ROW_HEIGHT 50
#define PICKER_ROW_HEIGHT 36
#define ROUTE_ROW_HEIGHT 32
#define ROUTE_FOLLOW_PAUSE_SECONDS 60

typedef enum {
  SCREEN_DEPARTURES,
  SCREEN_STATIONS,
  SCREEN_DETAIL,
  SCREEN_ROUTE,
  SCREEN_COUNT
} ScreenId;

typedef enum {
  STATION_MODE_NEAREST,
  STATION_MODE_PREFERRED
} StationMode;

typedef enum {
  DATA_SOURCE_NONE,
  DATA_SOURCE_LIVE,
  DATA_SOURCE_CACHED_LIVE,
  DATA_SOURCE_SCHEDULE
} DataSource;

typedef enum {
  SYNC_IDLE,
  SYNC_REQUESTING,
  SYNC_FAILED
} SyncState;

typedef struct {
  int32_t number;
  int32_t departure;
  uint8_t destination;
  uint8_t minutes_late;
  uint8_t type;
  uint8_t source;
} Departure;

typedef struct {
  int32_t scheduled;
  int32_t estimated;
  uint8_t station;
} RouteStop;

typedef struct {
  ScreenId screen;
  StationMode station_mode;
  DataSource data_source;
  SyncState sync_state;
  Departure departures[MAX_DEPARTURES];
  int departure_count;
  int station;
  int selected;
  int visible_start;
  int departure_visible_rows;
  int departure_row_height;
  int departure_scroll_px;
  int picker_selected;
  int picker_row_height;
  int picker_scroll_px;
  Departure active_departure;
  int active_station;
  DataSource active_data_source;
  int32_t active_updated;
  bool has_active_departure;
  RouteStop route_stops[MAX_ROUTE_STOPS];
  int route_count;
  int route_boarding_index;
  int route_selected;
  int route_scroll_px;
  bool route_auto_follow;
  int32_t route_follow_resume_at;
  bool touch_mode;
  bool nearest_resolved;
  bool phone_connected;
  int32_t last_updated;
  char status[32];
} AppState;

void app_state_init(AppState *state, int station, StationMode station_mode);
void app_state_set_status(AppState *state, const char *status);
void app_state_set_departures(AppState *state, const Departure *departures,
                              int count, DataSource source, int32_t updated);
int app_state_merge_departures(const Departure *primary, int primary_count,
                               DataSource primary_source,
                               const Departure *scheduled, int scheduled_count,
                               Departure *departures, int capacity);
DataSource app_state_departure_source(const Departure *departures, int count,
                                      DataSource primary_source);
void app_state_move_departure(AppState *state, int delta);
void app_state_move_picker(AppState *state, int delta);
void app_state_update_visible_start(AppState *state);
int app_state_picker_window_start(const AppState *state, int visible_rows);
bool app_state_open_selected_departure(AppState *state);
void app_state_set_route(AppState *state, const RouteStop *stops, int count,
                         int boarding_index);
void app_state_move_route(AppState *state, int delta);
int app_state_route_window_start(const AppState *state, int visible_rows);
void app_state_clamp_departure_scroll(AppState *state);
bool app_state_follow_route(AppState *state, int visible_rows, int32_t now);
void app_state_pause_route_follow(AppState *state, int32_t now);
