#include "screens.h"

static int picker_visible_rows(void) {
  return PICKER_VISIBLE_ROWS;
}

static int route_visible_rows(void) {
  return PBL_IF_ROUND_ELSE(ROUTE_VISIBLE_ROWS, ROUTE_VISIBLE_ROWS - 1);
}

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
    state->picker_scroll_px = app_state_picker_window_start(
      state, picker_visible_rows()) * state->picker_row_height;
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
  int hit = ui_departure_hit(layout, state, point);
  if (hit == -1) {
    state->selected = -1;
    return departures_activate(state);
  }
  if (hit >= 0) {
    if (hit < state->departure_count) {
      state->selected = hit;
      return departures_activate(state);
    }
  }
  return SCREEN_ACTION_NONE;
}

static ScreenAction picker_move(AppState *state, int delta) {
  app_state_move_picker(state, delta);
  state->picker_scroll_px = app_state_picker_window_start(
    state, picker_visible_rows()) * state->picker_row_height;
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
  int index = ui_picker_hit(layout, state, point);
  if (index < 0) return SCREEN_ACTION_NONE;
  state->picker_selected = index;
  return SCREEN_ACTION_APPLY_STATION;
}

static ScreenAction detail_back(AppState *state) {
  state->screen = SCREEN_DEPARTURES;
  return SCREEN_ACTION_NONE;
}

static ScreenAction detail_activate(AppState *state) {
  if (state->route_count) {
    state->route_auto_follow = true;
    state->route_follow_resume_at = 0;
    state->route_scroll_px = app_state_route_window_start(
      state, route_visible_rows()) * ROUTE_ROW_HEIGHT;
    app_state_follow_route(state, route_visible_rows(), (int32_t)time(NULL));
    state->screen = SCREEN_ROUTE;
  }
  return SCREEN_ACTION_NONE;
}

static ScreenAction detail_tap(AppState *state, const UiLayout *layout,
                               GPoint point) {
  (void)layout;
  (void)point;
  return detail_activate(state);
}

static ScreenAction route_move(AppState *state, int delta) {
  app_state_pause_route_follow(state, (int32_t)time(NULL));
  app_state_move_route(state, delta);
  state->route_scroll_px = app_state_route_window_start(
    state, route_visible_rows()) * ROUTE_ROW_HEIGHT;
  return SCREEN_ACTION_NONE;
}

static ScreenAction route_back(AppState *state) {
  state->screen = SCREEN_DETAIL;
  return SCREEN_ACTION_NONE;
}

static ScreenAction route_tap(AppState *state, const UiLayout *layout,
                              GPoint point) {
  int index = ui_route_hit(layout, state, point);
  if (index >= 0 && index < state->route_count) {
    app_state_pause_route_follow(state, (int32_t)time(NULL));
    state->route_selected = index;
  }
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

static int clamp_scroll(int value, int count, int visible_rows,
                        int row_height) {
  int max_rows = count - visible_rows;
  if (max_rows < 0) max_rows = 0;
  int maximum = max_rows * row_height;
  if (value < 0) return 0;
  if (value > maximum) return maximum;
  return value;
}

int screens_scroll_position(const AppState *state) {
  if (state->screen == SCREEN_DEPARTURES) return state->departure_scroll_px;
  if (state->screen == SCREEN_STATIONS) return state->picker_scroll_px;
  if (state->screen == SCREEN_ROUTE) return state->route_scroll_px;
  return 0;
}

int screens_scroll_limit(const AppState *state, const UiLayout *layout) {
  int count = 0;
  int visible_rows = 1;
  int row_height = 1;
  if (state->screen == SCREEN_DEPARTURES) {
    count = state->departure_count;
    visible_rows = layout->departure_visible_rows;
    row_height = layout->departure_row_height;
  } else if (state->screen == SCREEN_STATIONS) {
    count = PICKER_COUNT;
    visible_rows = layout->picker_visible_rows;
    row_height = layout->picker_row_height;
  } else if (state->screen == SCREEN_ROUTE) {
    count = state->route_count;
    visible_rows = layout->route_visible_rows;
    row_height = ROUTE_ROW_HEIGHT;
  }
  int rows = count - visible_rows;
  return rows > 0 ? rows * row_height : 0;
}

int screens_scroll_row_height(const AppState *state) {
  if (state->screen == SCREEN_DEPARTURES) return state->departure_row_height;
  if (state->screen == SCREEN_STATIONS) return state->picker_row_height;
  if (state->screen == SCREEN_ROUTE) return ROUTE_ROW_HEIGHT;
  return 0;
}

void screens_enter_touch_mode(AppState *state) {
  state->touch_mode = true;
}

void screens_enter_button_mode(AppState *state) {
  if (!state->touch_mode) return;
  state->touch_mode = false;
  if (state->screen == SCREEN_DEPARTURES) {
    state->selected = state->departure_scroll_px == 0 ? -1 :
                      state->departure_scroll_px /
                      state->departure_row_height;
  } else if (state->screen == SCREEN_STATIONS) {
    state->picker_selected = state->picker_scroll_px /
                             state->picker_row_height + 2;
    if (state->picker_selected >= PICKER_COUNT)
      state->picker_selected = PICKER_COUNT - 1;
  } else if (state->screen == SCREEN_ROUTE) {
    state->route_selected = state->route_scroll_px / ROUTE_ROW_HEIGHT + 2;
    if (state->route_selected >= state->route_count)
      state->route_selected = state->route_count - 1;
  }
}

bool screens_scroll_by(AppState *state, const UiLayout *layout, int delta_px) {
  int previous;
  screens_enter_touch_mode(state);
  if (state->screen == SCREEN_DEPARTURES) {
    previous = state->departure_scroll_px;
    state->departure_scroll_px = clamp_scroll(
      previous + delta_px, state->departure_count,
      layout->departure_visible_rows, layout->departure_row_height);
    state->visible_start = state->departure_scroll_px /
                           layout->departure_row_height;
    state->selected = state->departure_scroll_px == 0 ? -1 :
                      state->visible_start;
    return previous != state->departure_scroll_px;
  }
  if (state->screen == SCREEN_STATIONS) {
    previous = state->picker_scroll_px;
    state->picker_scroll_px = clamp_scroll(
      previous + delta_px, PICKER_COUNT,
      layout->picker_visible_rows, layout->picker_row_height);
    state->picker_selected = state->picker_scroll_px /
                             layout->picker_row_height;
    return previous != state->picker_scroll_px;
  }
  if (state->screen == SCREEN_ROUTE) {
    previous = state->route_scroll_px;
    state->route_scroll_px = clamp_scroll(
      previous + delta_px, state->route_count,
      layout->route_visible_rows, ROUTE_ROW_HEIGHT);
    state->route_selected = state->route_scroll_px / ROUTE_ROW_HEIGHT;
    return previous != state->route_scroll_px;
  }
  return false;
}

bool screens_set_scroll(AppState *state, const UiLayout *layout, int position) {
  return screens_scroll_by(
    state, layout, position - screens_scroll_position(state));
}

static int snap_to_row(int value, int row_height) {
  return ((value + row_height / 2) / row_height) * row_height;
}

void screens_snap_scroll(AppState *state, const UiLayout *layout) {
  if (state->screen == SCREEN_DEPARTURES) {
    state->departure_scroll_px = snap_to_row(
      state->departure_scroll_px, layout->departure_row_height);
  } else if (state->screen == SCREEN_STATIONS) {
    state->picker_scroll_px = snap_to_row(
      state->picker_scroll_px, layout->picker_row_height);
  } else if (state->screen == SCREEN_ROUTE) {
    state->route_scroll_px = snap_to_row(
      state->route_scroll_px, ROUTE_ROW_HEIGHT);
  }
  screens_scroll_by(state, layout, 0);
}
