#include "screens.h"

static ScreenAction no_move(AppState *state, int delta) {
  (void)state;
  (void)delta;
  return SCREEN_ACTION_NONE;
}

static ScreenAction no_activate(AppState *state) {
  (void)state;
  return SCREEN_ACTION_NONE;
}

static ScreenAction departures_move(AppState *state, int delta) {
  app_state_move_departure(state, delta);
  return SCREEN_ACTION_NONE;
}

static ScreenAction departures_activate(AppState *state) {
  if (state->selected < 0) {
    state->screen = SCREEN_STATIONS;
    state->picker_selected = state->station_mode == STATION_MODE_PREFERRED ?
                             state->station + 1 : 0;
  } else {
    return SCREEN_ACTION_OPEN_DETAIL;
  }
  return SCREEN_ACTION_NONE;
}

static ScreenAction departures_back(AppState *state) {
  (void)state;
  return SCREEN_ACTION_EXIT;
}

static ScreenAction departures_tap(AppState *state, const UiLayout *layout,
                                   GPoint point) {
  int hit = ui_departure_hit(layout, point);
  if (hit == -1) {
    state->selected = -1;
    return departures_activate(state);
  }
  if (hit >= 0) {
    int index = state->visible_start + hit;
    if (index < state->departure_count) {
      state->selected = index;
      return departures_activate(state);
    }
  }
  return SCREEN_ACTION_NONE;
}

static ScreenAction picker_move(AppState *state, int delta) {
  app_state_move_picker(state, delta);
  return SCREEN_ACTION_NONE;
}

static ScreenAction picker_activate(AppState *state) {
  return SCREEN_ACTION_APPLY_STATION;
}

static ScreenAction picker_back(AppState *state) {
  state->screen = SCREEN_DEPARTURES;
  return SCREEN_ACTION_NONE;
}

static ScreenAction picker_tap(AppState *state, const UiLayout *layout,
                               GPoint point) {
  int row = ui_picker_hit(layout, point);
  if (row < 0) return SCREEN_ACTION_NONE;
  state->picker_selected = app_state_picker_window_start(
    state, layout->picker_visible_rows) + row;
  return SCREEN_ACTION_APPLY_STATION;
}

static ScreenAction detail_back(AppState *state) {
  state->screen = SCREEN_DEPARTURES;
  return SCREEN_ACTION_NONE;
}

static ScreenAction detail_activate(AppState *state) {
  if (state->route_count) state->screen = SCREEN_ROUTE;
  return SCREEN_ACTION_NONE;
}

static ScreenAction detail_tap(AppState *state, const UiLayout *layout,
                               GPoint point) {
  (void)layout;
  (void)point;
  return detail_activate(state);
}

static ScreenAction route_move(AppState *state, int delta) {
  app_state_move_route(state, delta);
  return SCREEN_ACTION_NONE;
}

static ScreenAction route_back(AppState *state) {
  state->screen = SCREEN_DETAIL;
  return SCREEN_ACTION_NONE;
}

static ScreenAction route_tap(AppState *state, const UiLayout *layout,
                              GPoint point) {
  int row = ui_route_hit(layout, point);
  if (row < 0) return SCREEN_ACTION_NONE;
  int index = app_state_route_window_start(
    state, layout->route_visible_rows) + row;
  if (index < state->route_count) state->route_selected = index;
  return SCREEN_ACTION_NONE;
}

static const Screen DEPARTURES_SCREEN = {
  .draw = ui_draw_departures,
  .move = departures_move,
  .activate = departures_activate,
  .back = departures_back,
  .tap = departures_tap
};

static const Screen STATIONS_SCREEN = {
  .draw = ui_draw_station_picker,
  .move = picker_move,
  .activate = picker_activate,
  .back = picker_back,
  .tap = picker_tap
};

static const Screen DETAIL_SCREEN = {
  .draw = ui_draw_detail,
  .move = no_move,
  .activate = detail_activate,
  .back = detail_back,
  .tap = detail_tap
};

static const Screen ROUTE_SCREEN = {
  .draw = ui_draw_route,
  .move = route_move,
  .activate = no_activate,
  .back = route_back,
  .tap = route_tap
};

const Screen *screens_get(ScreenId screen) {
  if (screen == SCREEN_STATIONS) return &STATIONS_SCREEN;
  if (screen == SCREEN_DETAIL) return &DETAIL_SCREEN;
  if (screen == SCREEN_ROUTE) return &ROUTE_SCREEN;
  return &DEPARTURES_SCREEN;
}

const Screen *screens_current(const AppState *state) {
  return screens_get(state->screen);
}
