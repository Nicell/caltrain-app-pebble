#include "app_state.h"

#include <stdio.h>
#include <string.h>

void app_state_init(AppState *state, int station, StationMode station_mode) {
  memset(state, 0, sizeof(*state));
  state->screen = SCREEN_DEPARTURES;
  state->station_mode = station_mode;
  state->data_source = DATA_SOURCE_NONE;
  state->sync_state = SYNC_IDLE;
  state->station = station >= 0 && station < STATION_COUNT ? station : 15;
  state->selected = -1;
  state->departure_visible_rows = 3;
  state->nearest_resolved = station_mode == STATION_MODE_PREFERRED;
  app_state_set_status(state, "Waiting for phone");
}

void app_state_set_status(AppState *state, const char *status) {
  snprintf(state->status, sizeof(state->status), "%s", status ? status : "");
}

void app_state_update_visible_start(AppState *state) {
  int visible_rows = state->departure_visible_rows;
  if (visible_rows < 1 || visible_rows > 3) visible_rows = 3;
  if (state->selected < 0) state->visible_start = 0;
  else if (state->selected < state->visible_start)
    state->visible_start = state->selected;
  else if (state->selected >= state->visible_start + visible_rows)
    state->visible_start = state->selected - visible_rows + 1;
}

void app_state_set_departures(AppState *state, const Departure *departures,
                              int count, DataSource source, int32_t updated) {
  if (count < 0) count = 0;
  if (count > MAX_DEPARTURES) count = MAX_DEPARTURES;
  if (count && departures)
    memcpy(state->departures, departures, count * sizeof(Departure));
  state->departure_count = count;
  state->data_source = source;
  state->last_updated = updated;
  if (state->selected >= count) state->selected = count - 1;
  app_state_update_visible_start(state);
}

void app_state_move_departure(AppState *state, int delta) {
  state->selected += delta;
  if (state->selected < -1) state->selected = -1;
  if (state->selected >= state->departure_count)
    state->selected = state->departure_count - 1;
  app_state_update_visible_start(state);
}

void app_state_move_picker(AppState *state, int delta) {
  state->picker_selected += delta;
  if (state->picker_selected < 0) state->picker_selected = 0;
  if (state->picker_selected >= PICKER_COUNT)
    state->picker_selected = PICKER_COUNT - 1;
}

int app_state_picker_window_start(const AppState *state, int visible_rows) {
  if (visible_rows < 1) visible_rows = 1;
  if (visible_rows > PICKER_COUNT) visible_rows = PICKER_COUNT;
  int start = state->picker_selected - 2;
  if (start < 0) start = 0;
  if (start > PICKER_COUNT - visible_rows)
    start = PICKER_COUNT - visible_rows;
  return start;
}

bool app_state_open_selected_departure(AppState *state) {
  if (state->selected < 0 || state->selected >= state->departure_count)
    return false;
  state->active_departure = state->departures[state->selected];
  state->active_station = state->station;
  state->active_data_source = state->data_source;
  state->active_updated = state->last_updated;
  state->route_count = 0;
  state->route_boarding_index = 0;
  state->route_selected = 0;
  state->has_active_departure = true;
  state->screen = SCREEN_DETAIL;
  return true;
}

void app_state_set_route(AppState *state, const RouteStop *stops, int count,
                         int boarding_index) {
  if (count < 0) count = 0;
  if (count > MAX_ROUTE_STOPS) count = MAX_ROUTE_STOPS;
  if (count && stops)
    memcpy(state->route_stops, stops, count * sizeof(RouteStop));
  state->route_count = count;
  if (boarding_index < 0) boarding_index = 0;
  if (boarding_index >= count) boarding_index = count ? count - 1 : 0;
  state->route_boarding_index = boarding_index;
  state->route_selected = boarding_index;
}

void app_state_move_route(AppState *state, int delta) {
  if (!state->route_count) return;
  state->route_selected += delta;
  if (state->route_selected < 0) state->route_selected = 0;
  if (state->route_selected >= state->route_count)
    state->route_selected = state->route_count - 1;
}

int app_state_route_window_start(const AppState *state, int visible_rows) {
  if (visible_rows < 1) visible_rows = 1;
  if (visible_rows > state->route_count) visible_rows = state->route_count;
  int start = state->route_selected - 2;
  if (start < 0) start = 0;
  if (start > state->route_count - visible_rows)
    start = state->route_count - visible_rows;
  if (start < 0) start = 0;
  return start;
}
