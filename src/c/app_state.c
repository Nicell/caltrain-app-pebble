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
  state->departure_row_height = DEPARTURE_ROW_HEIGHT;
  state->picker_row_height = PICKER_ROW_HEIGHT;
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
  state->departure_scroll_px = state->visible_start *
                               state->departure_row_height;
}

void app_state_clamp_departure_scroll(AppState *state) {
  int visible_rows = state->departure_visible_rows;
  if (visible_rows < 1 || visible_rows > 3) visible_rows = 3;
  int max_start = state->departure_count - visible_rows;
  if (max_start < 0) max_start = 0;
  int max_scroll = max_start * state->departure_row_height;
  if (state->departure_scroll_px < 0) state->departure_scroll_px = 0;
  if (state->departure_scroll_px > max_scroll)
    state->departure_scroll_px = max_scroll;
  state->visible_start = state->departure_scroll_px /
                         state->departure_row_height;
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
  if (state->touch_mode) app_state_clamp_departure_scroll(state);
  else app_state_update_visible_start(state);
}

static void insert_departure(Departure departure, Departure *departures,
                             int *count, int capacity) {
  int index;
  if (*count < capacity) {
    index = (*count)++;
  } else {
    if (departure.departure >= departures[capacity - 1].departure) return;
    index = capacity - 1;
  }
  departures[index] = departure;
  while (index > 0 &&
         departures[index].departure < departures[index - 1].departure) {
    Departure swap = departures[index - 1];
    departures[index - 1] = departures[index];
    departures[index] = swap;
    index--;
  }
}

static bool scheduled_matches_primary(const Departure *scheduled,
                                      const Departure *primary,
                                      int primary_count) {
  for (int index = 0; index < primary_count; index++) {
    if (primary[index].source == DATA_SOURCE_SCHEDULE ||
        primary[index].number != scheduled->number) continue;
    int32_t primary_scheduled = primary[index].departure -
                                primary[index].minutes_late * 60;
    int32_t difference = primary_scheduled - scheduled->departure;
    if (difference < 0) difference = -difference;
    // Exact delay reconstruction identifies the service-day occurrence even
    // when the estimate is hours late or the trip crosses midnight. A wide
    // same-occurrence guard tolerates timetable drift but keeps the same train
    // number on adjacent service days (24 hours apart) distinct.
    if (difference <= 6 * 60 * 60) return true;
  }
  return false;
}

int app_state_merge_departures(const Departure *primary, int primary_count,
                               DataSource primary_source,
                               const Departure *scheduled, int scheduled_count,
                               Departure *departures, int capacity) {
  if (!departures || capacity < 1) return 0;
  if (!primary || primary_count < 0) primary_count = 0;
  if (!scheduled || scheduled_count < 0) scheduled_count = 0;
  int count = 0;
  for (int index = 0; index < primary_count; index++) {
    if (primary[index].source == DATA_SOURCE_SCHEDULE) continue;
    Departure departure = primary[index];
    departure.source = primary_source;
    insert_departure(departure, departures, &count, capacity);
  }
  for (int index = 0; index < scheduled_count; index++) {
    if (!scheduled_matches_primary(&scheduled[index], primary, primary_count))
      insert_departure(scheduled[index], departures, &count, capacity);
  }
  return count;
}

DataSource app_state_departure_source(const Departure *departures, int count,
                                      DataSource primary_source) {
  for (int index = 0; departures && index < count; index++) {
    if (departures[index].source != DATA_SOURCE_SCHEDULE) return primary_source;
  }
  return count ? DATA_SOURCE_SCHEDULE : primary_source;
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
  state->active_data_source = state->active_departure.source ?
                              (DataSource)state->active_departure.source :
                              state->data_source;
  state->active_updated = state->active_data_source == DATA_SOURCE_SCHEDULE ?
                          0 : state->last_updated;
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
  state->route_scroll_px = app_state_route_window_start(
    state, ROUTE_VISIBLE_ROWS) * ROUTE_ROW_HEIGHT;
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

bool app_state_follow_route(AppState *state, int visible_rows, int32_t now) {
  if (!state->route_auto_follow) {
    if (!state->route_follow_resume_at || now < state->route_follow_resume_at)
      return false;
    state->route_auto_follow = true;
    state->route_follow_resume_at = 0;
  }
  if (!state->route_count) return false;
  int boarding = state->route_boarding_index;
  if (boarding < 0 || boarding >= state->route_count) return false;
  if (now < state->route_stops[boarding].estimated) return false;

  int target = state->route_count - 1;
  for (int index = boarding; index < state->route_count; index++) {
    if (state->route_stops[index].estimated >= now) {
      target = index;
      break;
    }
  }

  int start = target - 2;
  if (start < 0) start = 0;
  if (visible_rows > state->route_count) visible_rows = state->route_count;
  if (start > state->route_count - visible_rows)
    start = state->route_count - visible_rows;
  if (start < 0) start = 0;
  int scroll = start * ROUTE_ROW_HEIGHT;
  bool changed = scroll != state->route_scroll_px;
  if (!state->touch_mode && state->route_selected != target) {
    state->route_selected = target;
    changed = true;
  }
  state->route_scroll_px = scroll;
  return changed;
}

void app_state_pause_route_follow(AppState *state, int32_t now) {
  state->route_auto_follow = false;
  state->route_follow_resume_at = now + ROUTE_FOLLOW_PAUSE_SECONDS;
}
