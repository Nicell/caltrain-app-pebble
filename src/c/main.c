#include <pebble.h>
#include <stdlib.h>
#include <string.h>

#include "app_state.h"
#include "protocol.h"
#include "protocol.generated.h"
#include "schedule_store.h"
#include "screens.h"
#include "spring.h"
#include "storage.h"
#include "ui.h"

#define REFRESH_MS (2 * 60 * 1000)
#define RETRY_INITIAL_MS (30 * 1000)
#define REQUEST_TIMEOUT_MS (15 * 1000)
#define LIVE_CACHE_MAX_AGE_SECONDS (60 * 60)
#define DETAIL_MAX_AGE_SECONDS (60 * 60)
#define EMPTY_SCHEDULE_RETRY_SECONDS (15 * 60)
#define SWIPE_MIN_PX 18
#define DRAG_LOCK_PX 8
#define SPRING_FRAME_MS 33
#define SPRING_MAX_STEP_MS 50
#define SPRING_PROJECT_MS 120
#define SPRING_STIFFNESS 256
#define SPRING_DAMPING 32
#define SPRING_SETTLE_POSITION_Q8 128
#define SPRING_SETTLE_VELOCITY_Q8 (6 * 256)
#define SPRING_MAX_MS 600
#define SPRING_MAX_VELOCITY 1200
#define BUTTON_BOUNCE_PX 10
#define BUTTON_SPRING_STIFFNESS 400
#define BUTTON_SPRING_DAMPING 40
#define BUTTON_SPRING_MAX_MS 350
#define BUTTON_BOUNDARY_REPEAT_MS 350

typedef enum {
  TOUCH_AXIS_NONE,
  TOUCH_AXIS_HORIZONTAL,
  TOUCH_AXIS_VERTICAL
} TouchAxis;

static Window *s_windows[SCREEN_COUNT];
static Layer *s_layers[SCREEN_COUNT];
static AppTimer *s_refresh_timer;
static AppTimer *s_request_timeout;
static AppTimer *s_scroll_timer;
static AppTimer *s_route_follow_timer;
static AppState s_state;
static ScheduleStore s_schedule;
static UiLayout s_layout;
static GPoint s_touch_down;
static GPoint s_touch_last;
static bool s_touch_active;
static bool s_touch_suppressed;
static TouchAxis s_touch_axis;
static uint32_t s_touch_down_at;
static uint32_t s_touch_last_at;
static int s_touch_velocity;
static uint32_t s_backlight_on_at;
static bool s_companion_ready;
static uint32_t s_retry_ms = RETRY_INITIAL_MS;
static uint32_t s_next_request_id;
static uint32_t s_active_request_id;
static int32_t s_active_request_train;
static int32_t s_schedule_refresh_at;
static int32_t s_spring_position_q8;
static int32_t s_spring_velocity_q8;
static int32_t s_spring_target_q8;
static uint32_t s_spring_last_at;
static uint32_t s_spring_elapsed_ms;
static bool s_button_scroll_animation;
static uint32_t s_last_button_boundary_at;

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

static void schedule_route_follow_resume(void);

static void route_follow_resume_callback(void *context) {
  (void)context;
  s_route_follow_timer = NULL;
  int32_t now = (int32_t)time(NULL);
  if (s_state.screen != SCREEN_ROUTE || s_state.route_auto_follow) return;
  if (now < s_state.route_follow_resume_at) {
    schedule_route_follow_resume();
    return;
  }
  app_state_follow_route(&s_state, s_layout.route_visible_rows, now);
  mark_dirty();
}

static void schedule_route_follow_resume(void) {
  if (s_route_follow_timer) {
    app_timer_cancel(s_route_follow_timer);
    s_route_follow_timer = NULL;
  }
  if (s_state.screen != SCREEN_ROUTE || s_state.route_auto_follow ||
      !s_state.route_follow_resume_at) return;
  int32_t remaining = s_state.route_follow_resume_at - (int32_t)time(NULL);
  uint32_t delay = remaining > 0 ? (uint32_t)remaining * 1000 : 1;
  s_route_follow_timer = app_timer_register(
    delay, route_follow_resume_callback, NULL);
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
static void request_train_detail(void);
static void request_current_data(void);
static void start_button_scroll_animation(int target);
static int button_selection(void);
static uint32_t clock_ms(void);

static void refresh_timer_callback(void *context) {
  (void)context;
  s_refresh_timer = NULL;
  request_current_data();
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

static uint32_t refresh_delay_from(int32_t updated) {
  int32_t now = (int32_t)time(NULL);
  int32_t age = updated > 0 && now >= updated ? now - updated : 0;
  int32_t interval = REFRESH_MS / 1000;
  if (age >= interval) return 1000;
  return (uint32_t)(interval - age) * 1000;
}

static void expire_active_detail(int32_t now) {
  if (!s_state.has_active_departure || !s_state.active_updated ||
      now < s_state.active_updated ||
      now - s_state.active_updated < DETAIL_MAX_AGE_SECONDS)
    return;
  for (int index = 0; index < s_state.route_count; index++)
    s_state.route_stops[index].estimated = s_state.route_stops[index].scheduled;
  if (s_state.route_count &&
      s_state.route_boarding_index >= 0 &&
      s_state.route_boarding_index < s_state.route_count) {
    s_state.active_departure.departure =
      s_state.route_stops[s_state.route_boarding_index].scheduled;
    s_state.active_departure.minutes_late = 0;
    s_state.active_departure.source = DATA_SOURCE_SCHEDULE;
    s_state.active_data_source = DATA_SOURCE_SCHEDULE;
  }
  s_state.active_updated = 0;
}

static void request_timeout_callback(void *context) {
  (void)context;
  s_request_timeout = NULL;
  if (s_state.sync_state != SYNC_REQUESTING) return;
  s_active_request_id = 0;
  s_active_request_train = 0;
  s_state.sync_state = SYNC_FAILED;
  expire_active_detail((int32_t)time(NULL));
  app_state_set_status(&s_state,
    s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
    s_state.departure_count ? "Cached - update failed" : "Update failed");
  schedule_retry();
  mark_dirty();
}

static int merge_with_schedule(const Departure *primary, int primary_count,
                               DataSource primary_source, int32_t now,
                               Departure *departures) {
  if (!s_schedule.data)
    return app_state_merge_departures(primary, primary_count, primary_source,
                                      NULL, 0, departures, MAX_DEPARTURES);

  Departure scheduled[MAX_DEPARTURES];
  int scheduled_count = schedule_store_departures(
    &s_schedule, s_state.station, now, scheduled, MAX_DEPARTURES);
  int count = app_state_merge_departures(
    primary, primary_count, primary_source, scheduled, scheduled_count,
    departures, MAX_DEPARTURES);
  s_schedule_refresh_at = scheduled_count ? scheduled[0].departure + 121 :
                          now + EMPTY_SCHEDULE_RETRY_SECONDS;
  return count;
}

static bool apply_schedule(void) {
  if (!s_schedule.data) return false;
  Departure departures[MAX_DEPARTURES];
  int32_t now = (int32_t)time(NULL);
  int32_t updated = s_state.last_updated;
  int count = schedule_store_departures(&s_schedule, s_state.station, now, departures,
                                        MAX_DEPARTURES);
  app_state_set_departures(&s_state, departures, count, DATA_SOURCE_SCHEDULE,
                           updated);
  app_state_set_status(&s_state, count ? "Offline schedule" :
                       "No scheduled trains");
  s_schedule_refresh_at = count ? departures[0].departure + 121 :
                          now + EMPTY_SCHEDULE_RETRY_SECONDS;
  return true;
}

static bool live_data_expired(int32_t now) {
  return s_state.last_updated > 0 && now >= s_state.last_updated &&
         now - s_state.last_updated >= LIVE_CACHE_MAX_AGE_SECONDS;
}

static void load_best_departures(void) {
  Departure departures[MAX_DEPARTURES];
  int count = 0;
  int32_t updated = 0;
  if (storage_load_live_departures(s_state.station, (int32_t)time(NULL),
                                   departures, &count, &updated) && count) {
    Departure merged[MAX_DEPARTURES];
    int merged_count = merge_with_schedule(
      departures, count, DATA_SOURCE_CACHED_LIVE, (int32_t)time(NULL), merged);
    app_state_set_departures(&s_state, merged, merged_count,
                             app_state_departure_source(
                               merged, merged_count, DATA_SOURCE_CACHED_LIVE),
                             updated);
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
  s_next_request_id++;
  if (!s_next_request_id) s_next_request_id++;
  s_active_request_id = s_next_request_id;
  s_active_request_train = 0;
  dict_write_uint32(iterator, PROTOCOL_REQUEST_ID, s_active_request_id);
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

static void request_train_detail(void) {
  if (!s_state.has_active_departure ||
      (s_state.screen != SCREEN_DETAIL && s_state.screen != SCREEN_ROUTE) ||
      s_state.sync_state == SYNC_REQUESTING)
    return;
  if (!s_state.phone_connected) {
    s_state.sync_state = SYNC_IDLE;
    expire_active_detail((int32_t)time(NULL));
    mark_dirty();
    return;
  }
  DictionaryIterator *iterator;
  AppMessageResult result = app_message_outbox_begin(&iterator);
  if (result != APP_MSG_OK || !iterator) {
    s_state.sync_state = SYNC_FAILED;
    schedule_retry();
    mark_dirty();
    return;
  }
  s_next_request_id++;
  if (!s_next_request_id) s_next_request_id++;
  s_active_request_id = s_next_request_id;
  s_active_request_train = s_state.active_departure.number;
  dict_write_int32(iterator, PROTOCOL_DETAIL_REQUEST, s_active_request_train);
  dict_write_uint32(iterator, PROTOCOL_REQUEST_ID, s_active_request_id);
  dict_write_end(iterator);
  s_state.sync_state = SYNC_REQUESTING;
  mark_dirty();
  app_message_outbox_send();
  cancel_request_timeout();
  s_request_timeout = app_timer_register(REQUEST_TIMEOUT_MS,
                                         request_timeout_callback, NULL);
}

static void request_current_data(void) {
  if (s_state.screen == SCREEN_DETAIL || s_state.screen == SCREEN_ROUTE)
    request_train_detail();
  else
    request_departures();
}

static void live_response_received(const char *value) {
  LiveResponse response;
  if (!protocol_parse_live_response(value, &response)) return;
  if (!s_active_request_id || response.request_id != s_active_request_id) return;
  cancel_request_timeout();
  s_active_request_id = 0;
  s_active_request_train = 0;
  s_state.station = response.station;
  s_state.nearest_resolved = true;
  storage_save_last_station(response.station);
  storage_save_live_departures(response.station, response.departures,
                               response.count, response.updated);
  Departure merged[MAX_DEPARTURES];
  int merged_count = merge_with_schedule(
    response.departures, response.count, DATA_SOURCE_LIVE,
    (int32_t)time(NULL), merged);
  if (merged_count) {
    DataSource source = app_state_departure_source(
      merged, merged_count, DATA_SOURCE_LIVE);
    app_state_set_departures(&s_state, merged, merged_count, source,
                             response.updated);
    app_state_set_status(&s_state, "Updated now");
  } else {
    app_state_set_departures(&s_state, NULL, 0, DATA_SOURCE_LIVE,
                             response.updated);
    app_state_set_status(&s_state, "No upcoming trains");
  }
  s_state.sync_state = SYNC_IDLE;
  s_retry_ms = RETRY_INITIAL_MS;
  schedule_refresh(refresh_delay_from(response.updated));
  mark_dirty();
}

static void detail_response_received(const char *value) {
  DetailResponse response;
  if (!protocol_parse_detail_response(value, &response)) return;
  if (!s_active_request_id || response.request_id != s_active_request_id ||
      response.train_number != s_active_request_train ||
      !s_state.has_active_departure ||
      response.train_number != s_state.active_departure.number)
    return;

  RouteStop route[MAX_ROUTE_STOPS];
  int boarding = 0;
  int count = schedule_store_route(
    &s_schedule, &s_state.active_departure, s_state.active_station,
    (int32_t)time(NULL), route, MAX_ROUTE_STOPS, &boarding);
  if (!count || count != response.count) return;
  for (int index = 0; index < count; index++) {
    if (route[index].station != response.stops[index].station) return;
    route[index].estimated = route[index].scheduled +
                             response.stops[index].minutes_late * 60;
  }

  cancel_request_timeout();
  s_active_request_id = 0;
  s_active_request_train = 0;
  int selected = s_state.route_selected;
  memcpy(s_state.route_stops, route, count * sizeof(RouteStop));
  s_state.route_count = count;
  s_state.route_boarding_index = boarding;
  if (selected < 0) selected = 0;
  if (selected >= count) selected = count - 1;
  s_state.route_selected = selected;
  s_state.active_departure.departure = route[boarding].estimated;
  s_state.active_departure.minutes_late =
    response.stops[boarding].minutes_late;
  s_state.active_departure.source = DATA_SOURCE_LIVE;
  s_state.active_data_source = DATA_SOURCE_LIVE;
  s_state.active_updated = response.updated;
  s_state.sync_state = SYNC_IDLE;
  s_retry_ms = RETRY_INITIAL_MS;
  schedule_refresh(refresh_delay_from(response.updated));
  mark_dirty();
}

static void request_failed(void) {
  cancel_request_timeout();
  s_active_request_id = 0;
  s_active_request_train = 0;
  s_state.sync_state = SYNC_FAILED;
  expire_active_detail((int32_t)time(NULL));
  app_state_set_status(&s_state,
    s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
    s_state.departure_count ? "Cached - update failed" : "Update failed");
  schedule_retry();
  mark_dirty();
}

static void send_schedule_status(const char *status, uint32_t version) {
  DictionaryIterator *iterator;
  if (app_message_outbox_begin(&iterator) != APP_MSG_OK || !iterator) return;
  char value[32];
  snprintf(value, sizeof(value), "%s,%lu", status, (unsigned long)version);
  dict_write_cstring(iterator, PROTOCOL_SCHEDULE_STATUS, value);
  dict_write_end(iterator);
  app_message_outbox_send();
}

static void inbox_received(DictionaryIterator *iterator, void *context) {
  (void)context;
  Tuple *response = dict_find(iterator, PROTOCOL_RESPONSE);
  Tuple *detail_response = dict_find(iterator, PROTOCOL_DETAIL_RESPONSE);
  Tuple *error = dict_find(iterator, PROTOCOL_ERROR);
  Tuple *ready = dict_find(iterator, PROTOCOL_READY);
  Tuple *meta_tuple = dict_find(iterator, PROTOCOL_SCHEDULE_META);
  Tuple *chunk = dict_find(iterator, PROTOCOL_SCHEDULE_CHUNK);
  Tuple *chunk_index = dict_find(iterator, PROTOCOL_SCHEDULE_CHUNK_INDEX);

  if (response && response->type == TUPLE_CSTRING)
    live_response_received(response->value->cstring);
  if (detail_response && detail_response->type == TUPLE_CSTRING)
    detail_response_received(detail_response->value->cstring);
  if (error && error->type == TUPLE_CSTRING) {
    uint32_t request_id;
    if (protocol_parse_error_request_id(error->value->cstring, &request_id) &&
        request_id == s_active_request_id)
      request_failed();
  }
  if (meta_tuple && meta_tuple->type == TUPLE_CSTRING) {
    ScheduleMetaMessage meta;
    if (protocol_parse_schedule_meta(meta_tuple->value->cstring, &meta)) {
      bool accepted = schedule_store_begin_sync(
        &s_schedule, meta.version, meta.length, meta.chunks);
      send_schedule_status(accepted ? "accepted" : "rejected", meta.version);
    }
  }
  if (chunk && chunk_index && chunk->type == TUPLE_BYTE_ARRAY) {
    ScheduleChunkResult result = schedule_store_receive_chunk(
      &s_schedule, (uint8_t)chunk_index->value->int32,
      chunk->value->data, chunk->length);
    if (result == SCHEDULE_CHUNK_REJECTED)
      send_schedule_status("rejected", s_schedule.sync_version);
    else if (result == SCHEDULE_CHUNK_INSTALLED)
      send_schedule_status("installed", schedule_store_version(&s_schedule));
    if (result == SCHEDULE_CHUNK_INSTALLED &&
        (s_state.data_source == DATA_SOURCE_SCHEDULE || !s_state.departure_count)) {
      apply_schedule();
      mark_dirty();
    }
    if (result == SCHEDULE_CHUNK_INSTALLED && s_state.has_active_departure &&
        !s_state.active_updated)
      prepare_active_route();
  }
  if (ready && !s_companion_ready) {
    s_companion_ready = true;
    s_state.phone_connected = true;
    cancel_request_timeout();
    s_state.sync_state = SYNC_IDLE;
    request_current_data();
  }
}

static void outbox_failed(DictionaryIterator *iterator, AppMessageResult reason,
                          void *context) {
  (void)reason;
  (void)context;
  if (iterator && (dict_find(iterator, PROTOCOL_REQUEST) ||
                   dict_find(iterator, PROTOCOL_DETAIL_REQUEST)))
    request_failed();
}

static void connection_changed(bool connected) {
  s_state.phone_connected = connected;
  if (!connected) {
    s_companion_ready = false;
    cancel_refresh_timer();
    cancel_request_timeout();
    s_active_request_id = 0;
    s_active_request_train = 0;
    s_state.sync_state = SYNC_IDLE;
    expire_active_detail((int32_t)time(NULL));
    app_state_set_status(&s_state,
      s_state.data_source == DATA_SOURCE_SCHEDULE ? "Offline schedule" :
      s_state.departure_count ? "Cached - waiting" : "Waiting for phone");
    mark_dirty();
    return;
  }
  s_retry_ms = RETRY_INITIAL_MS;
  request_current_data();
}

static void apply_station_choice(void) {
  cancel_request_timeout();
  s_active_request_id = 0;
  s_state.sync_state = SYNC_IDLE;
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
  s_state.departure_scroll_px = 0;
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
    if (app_state_open_selected_departure(&s_state)) {
      prepare_active_route();
      cancel_refresh_timer();
      request_train_detail();
    }
  } else if (action == SCREEN_ACTION_APPLY_STATION) apply_station_choice();
  else if (action == SCREEN_ACTION_EXIT) {
    window_stack_pop(true);
    return;
  }
  ScreenId next = s_state.screen;
  if (next == previous) return;
  if ((previous == SCREEN_DETAIL || previous == SCREEN_ROUTE) &&
      next == SCREEN_DEPARTURES) {
    cancel_refresh_timer();
    cancel_request_timeout();
    s_active_request_id = 0;
    s_active_request_train = 0;
    s_state.sync_state = SYNC_IDLE;
    s_retry_ms = RETRY_INITIAL_MS;
    request_departures();
  }
  schedule_route_follow_resume();
  mark_screen_dirty(previous);
  mark_screen_dirty(next);
  if (screen_depth(next) > screen_depth(previous))
    window_stack_push(s_windows[next], true);
  else
    window_stack_pop(true);
}

static void move_selection(int delta) {
  int current_scroll = screens_scroll_position(&s_state);
  // Button focus owns a row-aligned logical target while the visible scroll
  // position catches up. Let screen movement derive its next target from that
  // logical position rather than from an in-between animation frame.
  int logical_scroll = s_scroll_timer && s_button_scroll_animation ?
                       s_spring_target_q8 / 256 : current_scroll;
  if (logical_scroll != current_scroll)
    screens_set_scroll_visual(&s_state, &s_layout, logical_scroll);
  int previous_selection = button_selection();
  ScreenId previous = s_state.screen;
  const Screen *screen = screens_current(&s_state);
  handle_action(previous, screen->move(&s_state, delta));
  if (s_state.screen == previous && screens_scroll_row_height(&s_state)) {
    int target = screens_scroll_position(&s_state);
    int next_selection = button_selection();
    screens_set_scroll_visual(&s_state, &s_layout, current_scroll);
    if (next_selection == previous_selection) {
      bool has_rows = s_state.screen == SCREEN_STATIONS ||
                      (s_state.screen == SCREEN_DEPARTURES &&
                       s_state.departure_count) ||
                      (s_state.screen == SCREEN_ROUTE && s_state.route_count);
      if (has_rows) {
        int boundary = delta < 0 ? 0 :
                       screens_scroll_limit(&s_state, &s_layout);
        uint32_t now = clock_ms();
        bool rapid_repeat = s_last_button_boundary_at &&
          now - s_last_button_boundary_at < BUTTON_BOUNDARY_REPEAT_MS;
        s_last_button_boundary_at = now;
        if (abs(current_scroll - boundary) > BUTTON_BOUNCE_PX) {
          // A held button can reach the last row before the viewport. Catch up
          // smoothly; jumping straight to an overscrolled boundary is visible.
          start_button_scroll_animation(boundary);
        } else if (!rapid_repeat) {
          screens_set_scroll_visual(
            &s_state, &s_layout,
            boundary + (delta < 0 ? -BUTTON_BOUNCE_PX : BUTTON_BOUNCE_PX));
          start_button_scroll_animation(boundary);
        }
      }
    } else {
      s_last_button_boundary_at = 0;
      start_button_scroll_animation(target);
    }
  }
  schedule_route_follow_resume();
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
  ScreenAction action = screen->tap(&s_state, &s_layout, GPoint(x, y));
  schedule_route_follow_resume();
  handle_action(previous, action);
  mark_dirty();
}

static uint32_t clock_ms(void) {
  time_t seconds;
  uint16_t milliseconds;
  time_ms(&seconds, &milliseconds);
  return (uint32_t)seconds * 1000 + milliseconds;
}

static void cancel_scroll_animation(void) {
  if (s_scroll_timer) {
    app_timer_cancel(s_scroll_timer);
    s_scroll_timer = NULL;
  }
}

static void scroll_animation_callback(void *context) {
  (void)context;
  s_scroll_timer = NULL;
  uint32_t now = clock_ms();
  int32_t signed_dt = (int32_t)(now - s_spring_last_at);
  uint32_t elapsed_dt = signed_dt > 0 ? (uint32_t)signed_dt : SPRING_FRAME_MS;
  uint32_t dt = elapsed_dt;
  if (dt < 8) dt = 8;
  if (dt > SPRING_MAX_STEP_MS) dt = SPRING_MAX_STEP_MS;
  // Lifetime follows the amount of physics actually integrated. Charging an
  // uncapped stalled frame here would hit the timeout and snap to the target
  // even though the model intentionally advanced by only SPRING_MAX_STEP_MS.
  s_spring_elapsed_ms += dt;
  s_spring_last_at = now;

  int stiffness = s_button_scroll_animation ?
                  BUTTON_SPRING_STIFFNESS : SPRING_STIFFNESS;
  int damping = s_button_scroll_animation ?
                BUTTON_SPRING_DAMPING : SPRING_DAMPING;
  // PebbleOS/QEMU commonly delivers redraw timers at 34-40 ms. Integrate that
  // measured time in stable fixed-point substeps while retaining one redraw
  // per callback; one large Euler step visibly reverses near the target.
  spring_advance_q8(&s_spring_position_q8, &s_spring_velocity_q8,
                    s_spring_target_q8, dt, stiffness, damping);
  int32_t next_error_q8 = s_spring_position_q8 - s_spring_target_q8;

  int position = (s_spring_position_q8 + 128) / 256;
  if (s_button_scroll_animation)
    screens_set_scroll_visual(&s_state, &s_layout, position);
  else
    screens_set_scroll(&s_state, &s_layout, position);
  mark_dirty();

  int32_t absolute_error = next_error_q8 < 0 ?
                           -next_error_q8 : next_error_q8;
  int32_t absolute_velocity = s_spring_velocity_q8 < 0 ?
                              -s_spring_velocity_q8 : s_spring_velocity_q8;
  bool settled = absolute_error <= SPRING_SETTLE_POSITION_Q8 &&
                 absolute_velocity <= SPRING_SETTLE_VELOCITY_Q8;
  bool timed_out = s_spring_elapsed_ms >= (s_button_scroll_animation ?
                                           BUTTON_SPRING_MAX_MS :
                                           SPRING_MAX_MS);
  if (settled || timed_out) {
    if (s_button_scroll_animation)
      screens_set_scroll_visual(&s_state, &s_layout,
                                s_spring_target_q8 / 256);
    else
      screens_set_scroll(&s_state, &s_layout, s_spring_target_q8 / 256);
    mark_dirty();
    return;
  }
  s_scroll_timer = app_timer_register(SPRING_FRAME_MS,
                                      scroll_animation_callback, NULL);
}

static void start_scroll_animation(int velocity) {
  cancel_scroll_animation();
  s_button_scroll_animation = false;
  s_last_button_boundary_at = 0;
  int row_height = screens_scroll_row_height(&s_state);
  if (!row_height) return;
  if (velocity > SPRING_MAX_VELOCITY) velocity = SPRING_MAX_VELOCITY;
  if (velocity < -SPRING_MAX_VELOCITY) velocity = -SPRING_MAX_VELOCITY;
  int position = screens_scroll_position(&s_state);
  int projected = position + velocity * SPRING_PROJECT_MS / 1000;
  int target = ((projected + row_height / 2) / row_height) * row_height;
  int limit = screens_scroll_limit(&s_state, &s_layout);
  if (target < 0) target = 0;
  if (target > limit) target = limit;

  s_spring_position_q8 = position * 256;
  s_spring_velocity_q8 = velocity * 256;
  s_spring_target_q8 = target * 256;
  s_spring_last_at = clock_ms();
  s_spring_elapsed_ms = 0;
  if (position == target && abs(velocity) <= 6) {
    screens_set_scroll(&s_state, &s_layout, target);
    mark_dirty();
    return;
  }
  s_scroll_timer = app_timer_register(SPRING_FRAME_MS,
                                      scroll_animation_callback, NULL);
}

static void start_button_scroll_animation(int target) {
  if (!screens_scroll_row_height(&s_state)) return;
  // A repeat retargets from the pixels currently on screen. Momentum belongs
  // to the old target, so carrying it into the replacement spring can briefly
  // move against the new target and appear as jitter.
  cancel_scroll_animation();
  s_button_scroll_animation = true;
  int position = screens_scroll_position(&s_state);
  s_spring_position_q8 = position * 256;
  s_spring_velocity_q8 = 0;
  s_spring_target_q8 = target * 256;
  s_spring_last_at = clock_ms();
  s_spring_elapsed_ms = 0;
  if (s_spring_position_q8 == s_spring_target_q8) {
    return;
  }
  s_scroll_timer = app_timer_register(SPRING_FRAME_MS,
                                      scroll_animation_callback, NULL);
}

static int button_selection(void) {
  if (s_state.screen == SCREEN_DEPARTURES) return s_state.selected;
  if (s_state.screen == SCREEN_STATIONS) return s_state.picker_selected;
  if (s_state.screen == SCREEN_ROUTE) return s_state.route_selected;
  return 0;
}

static void update_touch_velocity(int delta, uint32_t now) {
  uint32_t dt = now - s_touch_last_at;
  if (!delta || !dt) return;
  int instantaneous = delta * 1000 / (int)dt;
  s_touch_velocity = s_touch_velocity ?
                     (s_touch_velocity * 2 + instantaneous) / 3 :
                     instantaneous;
}

static void backlight_handler(bool on) {
  if (!on) return;
  s_backlight_on_at = clock_ms();
  if (s_touch_active &&
      (int32_t)(s_backlight_on_at - s_touch_down_at) >= -150)
    s_touch_suppressed = true;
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
    cancel_scroll_animation();
    s_last_button_boundary_at = 0;
    s_touch_down = GPoint(event->x, event->y);
    s_touch_last = s_touch_down;
    s_touch_down_at = clock_ms();
    s_touch_last_at = s_touch_down_at;
    s_touch_velocity = 0;
    s_touch_active = true;
    s_touch_suppressed = false;
    s_touch_axis = TOUCH_AXIS_NONE;
  } else if (event->type == TouchEvent_PositionUpdate && s_touch_active) {
    if (s_touch_suppressed) {
      s_touch_last = GPoint(event->x, event->y);
      return;
    }
    int total_dx = event->x - s_touch_down.x;
    int total_dy = event->y - s_touch_down.y;
    if (s_touch_axis == TOUCH_AXIS_NONE &&
        (abs(total_dx) >= DRAG_LOCK_PX || abs(total_dy) >= DRAG_LOCK_PX)) {
      s_touch_axis = abs(total_dx) > abs(total_dy) ?
                     TOUCH_AXIS_HORIZONTAL : TOUCH_AXIS_VERTICAL;
    }
    if (s_touch_axis == TOUCH_AXIS_VERTICAL) {
      int delta = s_touch_last.y - event->y;
      uint32_t now = clock_ms();
      update_touch_velocity(delta, now);
      if (delta && s_state.screen == SCREEN_ROUTE) {
        app_state_pause_route_follow(&s_state, (int32_t)time(NULL));
        schedule_route_follow_resume();
      }
      if (delta && screens_scroll_by(&s_state, &s_layout, delta)) mark_dirty();
      s_touch_last_at = now;
    }
    s_touch_last = GPoint(event->x, event->y);
  } else if (event->type == TouchEvent_Liftoff && s_touch_active) {
    uint32_t liftoff_at = clock_ms();
    int dx = event->x - s_touch_down.x;
    int dy = event->y - s_touch_down.y;
    s_touch_active = false;
    if (s_touch_suppressed || touch_woke_backlight(liftoff_at)) return;
    if (s_touch_axis == TOUCH_AXIS_VERTICAL ||
        (abs(dy) >= SWIPE_MIN_PX && abs(dy) > abs(dx))) {
      if (s_state.screen == SCREEN_ROUTE) {
        app_state_pause_route_follow(&s_state, (int32_t)time(NULL));
        schedule_route_follow_resume();
      }
      if (s_touch_axis == TOUCH_AXIS_NONE) {
        screens_scroll_by(&s_state, &s_layout, -dy);
        uint32_t duration = liftoff_at - s_touch_down_at;
        if (duration) s_touch_velocity = -dy * 1000 / (int)duration;
      } else {
        int final_delta = s_touch_last.y - event->y;
        update_touch_velocity(final_delta, liftoff_at);
        if (final_delta)
          screens_scroll_by(&s_state, &s_layout, final_delta);
      }
      start_scroll_animation(s_touch_velocity);
    } else if (s_touch_axis == TOUCH_AXIS_HORIZONTAL ||
               (abs(dx) >= SWIPE_MIN_PX && abs(dx) > abs(dy))) {
      screens_enter_touch_mode(&s_state);
      if (dx < -SWIPE_MIN_PX)
        tap_at(s_touch_down.x, s_touch_down.y);
      else if (dx > SWIPE_MIN_PX)
        go_back();
    } else {
      screens_enter_touch_mode(&s_state);
      tap_at(event->x, event->y);
    }
  }
}

static void prepare_button_input(void) {
  // Snapping derives focus from scroll position, so only do it when leaving
  // touch mode. Repeating it in button mode would reset rows sharing a window.
  if (s_state.touch_mode) {
    cancel_scroll_animation();
    screens_snap_scroll(&s_state, &s_layout);
  }
  screens_enter_button_mode(&s_state);
}

static void up_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prepare_button_input();
  move_selection(-1);
}

static void down_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prepare_button_input();
  move_selection(1);
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  s_last_button_boundary_at = 0;
  prepare_button_input();
  if (s_scroll_timer && s_button_scroll_animation) {
    cancel_scroll_animation();
    screens_set_scroll_visual(&s_state, &s_layout,
                              s_spring_target_q8 / 256);
  }
  activate();
}

static void back_click(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  s_last_button_boundary_at = 0;
  cancel_scroll_animation();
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
  int32_t now = (int32_t)time(NULL);
  if (s_state.screen == SCREEN_DEPARTURES) {
    if (s_state.data_source == DATA_SOURCE_SCHEDULE) {
      if (!s_schedule_refresh_at || now >= s_schedule_refresh_at)
        apply_schedule();
    } else if (s_state.data_source == DATA_SOURCE_LIVE ||
               s_state.data_source == DATA_SOURCE_CACHED_LIVE) {
      if (live_data_expired(now) && apply_schedule()) {
        mark_dirty();
        return;
      }
      Departure upcoming[MAX_DEPARTURES];
      int count = 0;
      int32_t cutoff = now - 120;
      for (int index = 0; index < s_state.departure_count; index++) {
        if (s_state.departures[index].departure >= cutoff)
          upcoming[count++] = s_state.departures[index];
      }
      DataSource source = s_state.data_source;
      int32_t updated = s_state.last_updated;
      if (s_schedule_refresh_at && now >= s_schedule_refresh_at) {
        Departure merged[MAX_DEPARTURES];
        count = merge_with_schedule(upcoming, count, source, now, merged);
        source = app_state_departure_source(merged, count, source);
        app_state_set_departures(&s_state, merged, count, source,
                                 updated);
      } else {
        source = app_state_departure_source(upcoming, count, source);
        app_state_set_departures(&s_state, upcoming, count, source,
                                 updated);
      }
      if (!count) apply_schedule();
    }
  } else if (s_state.screen == SCREEN_DETAIL ||
             s_state.screen == SCREEN_ROUTE) {
    expire_active_detail(now);
    if (s_state.screen == SCREEN_ROUTE)
      app_state_follow_route(&s_state, s_layout.route_visible_rows, now);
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
      s_state.departure_row_height = s_layout.departure_row_height;
      s_state.picker_row_height = s_layout.picker_row_height;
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
  cancel_scroll_animation();
  if (s_route_follow_timer) app_timer_cancel(s_route_follow_timer);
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
