#include <pebble.h>
#include <stdlib.h>

#include "app_state.h"
#include "protocol.h"
#include "protocol.generated.h"
#include "schedule_store.h"
#include "screens.h"
#include "storage.h"
#include "ui.h"

#define REFRESH_MS (2 * 60 * 1000)
#define RETRY_INITIAL_MS (30 * 1000)
#define REQUEST_TIMEOUT_MS (15 * 1000)
#define SWIPE_MIN_PX 18

static Window *s_windows[SCREEN_COUNT];
static Layer *s_layers[SCREEN_COUNT];
static AppTimer *s_refresh_timer;
static AppTimer *s_request_timeout;
static AppState s_state;
static ScheduleStore s_schedule;
static UiLayout s_layout;
static GPoint s_touch_down;
static bool s_touch_active;
static uint32_t s_touch_down_at;
static uint32_t s_backlight_on_at;
static bool s_companion_ready;
static uint32_t s_retry_ms = RETRY_INITIAL_MS;

typedef struct {
  ScreenId screen;
} ScreenLayerData;

static void mark_dirty(void) {
  if ((unsigned)s_state.screen < SCREEN_COUNT &&
      s_layers[s_state.screen])
    layer_mark_dirty(s_layers[s_state.screen]);
}

static void mark_screen_dirty(ScreenId screen) {
  if ((unsigned)screen < SCREEN_COUNT && s_layers[screen])
    layer_mark_dirty(s_layers[screen]);
}

static void cancel_refresh_timer(void) {
  if (!s_refresh_timer) return;
  app_timer_cancel(s_refresh_timer);
  s_refresh_timer = NULL;
}

static void cancel_request_timeout(void) {
  if (!s_request_timeout) return;
  app_timer_cancel(s_request_timeout);
  s_request_timeout = NULL;
}

static void request_departures(void);

static void refresh_timer_callback(void *context) {
  (void)context;
  s_refresh_timer = NULL;
  request_departures();
}

static void schedule_refresh(uint32_t delay) {
  cancel_refresh_timer();
  if (s_state.phone_connected)
    s_refresh_timer = app_timer_register(delay, refresh_timer_callback, NULL);
}

static void schedule_retry(void) {
  schedule_refresh(s_retry_ms);
  if (s_retry_ms < REFRESH_MS) {
    s_retry_ms *= 2;
    if (s_retry_ms > REFRESH_MS) s_retry_ms = REFRESH_MS;
  }
}

static void request_timeout_callback(void *context) {
  (void)context;
  s_request_timeout = NULL;
  if (s_state.sync_state != SYNC_REQUESTING) return;
  s_state.sync_state = SYNC_FAILED;
  app_state_set_status(&s_state,
    s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
    s_state.departure_count ? "Cached - update failed" : "Update failed");
  schedule_retry();
  mark_dirty();
}

static bool apply_schedule(void) {
  Departure departures[MAX_DEPARTURES];
  int count = schedule_store_departures(&s_schedule, s_state.station,
                                        (int32_t)time(NULL), departures,
                                        MAX_DEPARTURES);
  if (!s_schedule.data) return false;
  app_state_set_departures(&s_state, departures, count, DATA_SOURCE_SCHEDULE, 0);
  app_state_set_status(&s_state, count ? "Offline schedule" :
                       "No scheduled trains");
  return true;
}

static void load_best_departures(void) {
  Departure departures[MAX_DEPARTURES];
  int count = 0;
  int32_t updated = 0;
  if (storage_load_live_departures(s_state.station, (int32_t)time(NULL),
                                   departures, &count, &updated) && count) {
    app_state_set_departures(&s_state, departures, count,
                             DATA_SOURCE_CACHED_LIVE, updated);
    app_state_set_status(&s_state, "Cached");
  } else if (!apply_schedule()) {
    app_state_set_departures(&s_state, NULL, 0, DATA_SOURCE_NONE, 0);
    app_state_set_status(&s_state, "Waiting for phone");
  }
}

static void prepare_active_route(void) {
  if (!s_state.has_active_departure) return;
  RouteStop stops[MAX_ROUTE_STOPS];
  int boarding_index = 0;
  int count = schedule_store_route(&s_schedule, &s_state.active_departure,
                                   s_state.active_station, (int32_t)time(NULL),
                                   stops, MAX_ROUTE_STOPS, &boarding_index);
  if (!count) {
    stops[0] = (RouteStop) {
      .scheduled = s_state.active_departure.departure -
                   s_state.active_departure.minutes_late * 60,
      .estimated = s_state.active_departure.departure,
      .station = s_state.active_station
    };
    count = 1;
  }
  app_state_set_route(&s_state, stops, count, boarding_index);
}

static void request_departures(void) {
  if (s_state.sync_state == SYNC_REQUESTING) return;
  if (!s_state.phone_connected) {
    s_state.sync_state = SYNC_IDLE;
    app_state_set_status(&s_state,
      s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
      s_state.departure_count ? "Cached - waiting" : "Waiting for phone");
    mark_dirty();
    return;
  }
  DictionaryIterator *iterator;
  AppMessageResult result = app_message_outbox_begin(&iterator);
  if (result != APP_MSG_OK || !iterator) {
    s_state.sync_state = SYNC_FAILED;
    app_state_set_status(&s_state, "Phone unavailable");
    schedule_retry();
    mark_dirty();
    return;
  }
  const char *station = s_state.station_mode == STATION_MODE_NEAREST &&
                        !s_state.nearest_resolved ? "@nearest" :
                        STATION_NAMES[s_state.station];
  dict_write_cstring(iterator, PROTOCOL_REQUEST, station);
  dict_write_int32(iterator, PROTOCOL_SCHEDULE_VERSION,
                   (int32_t)schedule_store_version(&s_schedule));
  dict_write_end(iterator);
  s_state.sync_state = SYNC_REQUESTING;
  app_state_set_status(&s_state, "Updating");
  mark_dirty();
  app_message_outbox_send();
  cancel_request_timeout();
  s_request_timeout = app_timer_register(REQUEST_TIMEOUT_MS,
                                         request_timeout_callback, NULL);
}

static void live_response_received(const char *value) {
  LiveResponse response;
  if (!protocol_parse_live_response(value, &response)) return;
  cancel_request_timeout();
  s_state.station = response.station;
  s_state.nearest_resolved = true;
  storage_save_last_station(response.station);
  storage_save_live_departures(response.station, response.departures,
                               response.count, response.updated);
  if (response.count) {
    app_state_set_departures(&s_state, response.departures, response.count,
                             DATA_SOURCE_LIVE, response.updated);
    app_state_set_status(&s_state, "Updated now");
  } else if (!apply_schedule()) {
    app_state_set_departures(&s_state, NULL, 0, DATA_SOURCE_LIVE,
                             response.updated);
    app_state_set_status(&s_state, "No upcoming trains");
  }
  s_state.sync_state = SYNC_IDLE;
  s_retry_ms = RETRY_INITIAL_MS;
  schedule_refresh(REFRESH_MS);
  mark_dirty();
}

static void request_failed(void) {
  cancel_request_timeout();
  s_state.sync_state = SYNC_FAILED;
  app_state_set_status(&s_state,
    s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
    s_state.departure_count ? "Cached - update failed" : "Update failed");
  schedule_retry();
  mark_dirty();
}

static void inbox_received(DictionaryIterator *iterator, void *context) {
  (void)context;
  Tuple *response = dict_find(iterator, PROTOCOL_RESPONSE);
  Tuple *error = dict_find(iterator, PROTOCOL_ERROR);
  Tuple *ready = dict_find(iterator, PROTOCOL_READY);
  Tuple *meta_tuple = dict_find(iterator, PROTOCOL_SCHEDULE_META);
  Tuple *chunk = dict_find(iterator, PROTOCOL_SCHEDULE_CHUNK);
  Tuple *chunk_index = dict_find(iterator, PROTOCOL_SCHEDULE_CHUNK_INDEX);

  if (response && response->type == TUPLE_CSTRING)
    live_response_received(response->value->cstring);
  if (error) request_failed();
  if (meta_tuple && meta_tuple->type == TUPLE_CSTRING) {
    ScheduleMetaMessage meta;
    if (protocol_parse_schedule_meta(meta_tuple->value->cstring, &meta))
      schedule_store_begin_sync(&s_schedule, meta.version, meta.length, meta.chunks);
  }
  if (chunk && chunk_index && chunk->type == TUPLE_BYTE_ARRAY) {
    ScheduleChunkResult result = schedule_store_receive_chunk(
      &s_schedule, (uint8_t)chunk_index->value->int32,
      chunk->value->data, chunk->length);
    if (result == SCHEDULE_CHUNK_INSTALLED &&
        (s_state.data_source == DATA_SOURCE_SCHEDULE || !s_state.departure_count)) {
      apply_schedule();
      mark_dirty();
    }
    if (result == SCHEDULE_CHUNK_INSTALLED && s_state.has_active_departure)
      prepare_active_route();
  }
  if (ready && !s_companion_ready) {
    s_companion_ready = true;
    s_state.phone_connected = true;
    cancel_request_timeout();
    s_state.sync_state = SYNC_IDLE;
    request_departures();
  }
}

static void outbox_failed(DictionaryIterator *iterator, AppMessageResult reason,
                          void *context) {
  (void)iterator;
  (void)reason;
  (void)context;
  request_failed();
}

static void connection_changed(bool connected) {
  s_state.phone_connected = connected;
  if (!connected) {
    s_companion_ready = false;
    cancel_refresh_timer();
    cancel_request_timeout();
    s_state.sync_state = SYNC_IDLE;
    app_state_set_status(&s_state,
      s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
      s_state.departure_count ? "Cached - waiting" : "Waiting for phone");
    mark_dirty();
    return;
  }
  s_retry_ms = RETRY_INITIAL_MS;
  request_departures();
}

static void apply_station_choice(void) {
  if (s_state.picker_selected == 0) {
    s_state.station_mode = STATION_MODE_NEAREST;
    s_state.nearest_resolved = false;
    storage_set_nearest_mode();
  } else {
    s_state.station_mode = STATION_MODE_PREFERRED;
    s_state.station = s_state.picker_selected - 1;
    s_state.nearest_resolved = true;
    storage_set_preferred_station(s_state.station);
  }
  s_state.screen = SCREEN_DEPARTURES;
  s_state.selected = -1;
  s_state.visible_start = 0;
  load_best_departures();
  request_departures();
  mark_dirty();
}

static int screen_depth(ScreenId screen) {
  if (screen == SCREEN_ROUTE) return 2;
  if (screen == SCREEN_STATIONS || screen == SCREEN_DETAIL) return 1;
  return 0;
}

static void handle_action(ScreenId previous, ScreenAction action) {
  if (action == SCREEN_ACTION_OPEN_DETAIL) {
    if (app_state_open_selected_departure(&s_state)) prepare_active_route();
  } else if (action == SCREEN_ACTION_APPLY_STATION) apply_station_choice();
  else if (action == SCREEN_ACTION_EXIT) {
    window_stack_pop(true);
    return;
  }
  ScreenId next = s_state.screen;
  if (next == previous) return;
  mark_screen_dirty(previous);
  mark_screen_dirty(next);
  if (screen_depth(next) > screen_depth(previous))
    window_stack_push(s_windows[next], true);
  else
    window_stack_pop(true);
}

static void move_selection(int delta) {
  ScreenId previous = s_state.screen;
  const Screen *screen = screens_current(&s_state);
  handle_action(previous, screen->move(&s_state, delta));
  mark_dirty();
}

static void activate(void) {
  ScreenId previous = s_state.screen;
  const Screen *screen = screens_current(&s_state);
  handle_action(previous, screen->activate(&s_state));
  mark_dirty();
}

static void go_back(void) {
  ScreenId previous = s_state.screen;
  const Screen *screen = screens_current(&s_state);
  handle_action(previous, screen->back(&s_state));
  mark_dirty();
}

static void tap_at(int x, int y) {
  ScreenId previous = s_state.screen;
  const Screen *screen = screens_current(&s_state);
  handle_action(previous,
                screen->tap(&s_state, &s_layout, GPoint(x, y)));
  mark_dirty();
}

static uint32_t clock_ms(void) {
  time_t seconds;
  uint16_t milliseconds;
  time_ms(&seconds, &milliseconds);
  return (uint32_t)seconds * 1000 + milliseconds;
}

static void backlight_handler(bool on) {
  if (on) s_backlight_on_at = clock_ms();
}

static bool touch_woke_backlight(uint32_t liftoff_at) {
  int32_t transition_from_touch =
    (int32_t)(s_backlight_on_at - s_touch_down_at);
  uint32_t touch_duration = liftoff_at - s_touch_down_at;
  return transition_from_touch >= -150 &&
         transition_from_touch <= (int32_t)touch_duration;
}

static void touch_handler(const TouchEvent *event, void *context) {
  (void)context;
  if (event->type == TouchEvent_Touchdown) {
    s_touch_down = GPoint(event->x, event->y);
    s_touch_down_at = clock_ms();
    s_touch_active = true;
  } else if (event->type == TouchEvent_Liftoff && s_touch_active) {
    uint32_t liftoff_at = clock_ms();
    int dx = event->x - s_touch_down.x;
    int dy = event->y - s_touch_down.y;
    s_touch_active = false;
    if (touch_woke_backlight(liftoff_at)) return;
    if (abs(dx) < SWIPE_MIN_PX && abs(dy) < SWIPE_MIN_PX)
      tap_at(event->x, event->y);
    else if (abs(dx) > abs(dy)) {
      if (dx < 0) activate(); else go_back();
    } else {
      move_selection(dy < 0 ? 1 : -1);
    }
  }
}

static void up_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  move_selection(-1);
}

static void down_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  move_selection(1);
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  activate();
}

static void back_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  go_back();
}

static void click_config_provider(void *context) {
  (void)context;
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 250, up_click);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 250, down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_single_click_subscribe(BUTTON_ID_BACK, back_click);
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  (void)tick_time;
  (void)units_changed;
  if (s_state.screen == SCREEN_DEPARTURES) {
    if (s_state.data_source == DATA_SOURCE_SCHEDULE) {
      apply_schedule();
    } else if (s_state.data_source == DATA_SOURCE_LIVE ||
               s_state.data_source == DATA_SOURCE_CACHED_LIVE) {
      Departure upcoming[MAX_DEPARTURES];
      int count = 0;
      int32_t cutoff = (int32_t)time(NULL) - 120;
      for (int index = 0; index < s_state.departure_count; index++) {
        if (s_state.departures[index].departure >= cutoff)
          upcoming[count++] = s_state.departures[index];
      }
      DataSource source = s_state.data_source;
      int32_t updated = s_state.last_updated;
      app_state_set_departures(&s_state, upcoming, count, source, updated);
      if (!count) apply_schedule();
    }
  }
  mark_dirty();
}

static void layer_update(Layer *layer, GContext *ctx) {
  ScreenLayerData *data = layer_get_data(layer);
  const Screen *screen = screens_get(data->screen);
  screen->draw(ctx, &s_state, &s_layout, (int32_t)time(NULL));
}

static void init(void) {
  int preferred = storage_load_preferred_station();
  int station = preferred >= 0 ? preferred : storage_load_last_station();
  app_state_init(&s_state, station, preferred >= 0 ?
                 STATION_MODE_PREFERRED : STATION_MODE_NEAREST);
  schedule_store_init(&s_schedule);
  load_best_departures();
  ui_init();

  for (ScreenId screen = SCREEN_DEPARTURES; screen < SCREEN_COUNT; screen++) {
    s_windows[screen] = window_create();
    window_set_background_color(s_windows[screen], GColorWhite);
    window_set_click_config_provider(s_windows[screen], click_config_provider);
    Layer *root = window_get_root_layer(s_windows[screen]);
    if (screen == SCREEN_DEPARTURES) {
      s_layout = ui_layout_make(layer_get_bounds(root));
      s_state.departure_visible_rows = s_layout.departure_visible_rows;
      app_state_update_visible_start(&s_state);
    }
    s_layers[screen] = layer_create_with_data(layer_get_bounds(root),
                                              sizeof(ScreenLayerData));
    ScreenLayerData *data = layer_get_data(s_layers[screen]);
    data->screen = screen;
    layer_set_update_proc(s_layers[screen], layer_update);
    layer_add_child(root, s_layers[screen]);
  }
  window_stack_push(s_windows[SCREEN_DEPARTURES], false);

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(512, 128);
  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  touch_service_subscribe(touch_handler, NULL);
  backlight_service_subscribe(backlight_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = connection_changed
  });
  s_state.phone_connected = connection_service_peek_pebble_app_connection();
  request_departures();
}

static void deinit(void) {
  connection_service_unsubscribe();
  backlight_service_unsubscribe();
  touch_service_unsubscribe();
  tick_timer_service_unsubscribe();
  cancel_refresh_timer();
  cancel_request_timeout();
  schedule_store_deinit(&s_schedule);
  ui_deinit();
  for (ScreenId screen = SCREEN_DEPARTURES; screen < SCREEN_COUNT; screen++) {
    layer_destroy(s_layers[screen]);
    window_destroy(s_windows[screen]);
  }
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
