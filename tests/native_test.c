#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "protocol.h"
#include "schedule_codec.h"
#include "spring.h"

static void test_stable_detail_copy(void) {
  AppState state;
  app_state_init(&state, 15, STATION_MODE_PREFERRED);
  Departure first = {
    .number = 101, .departure = 2000, .destination = 24, .type = 1
  };
  app_state_set_departures(&state, &first, 1, DATA_SOURCE_LIVE, 1000);
  state.selected = 0;
  assert(app_state_open_selected_departure(&state));
  assert(state.active_departure.number == 101);
  assert(state.active_station == 15);
  assert(state.active_data_source == DATA_SOURCE_LIVE);

  Departure replacement = {
    .number = 999, .departure = 3000, .destination = 0, .type = 3
  };
  app_state_set_departures(&state, &replacement, 1, DATA_SOURCE_LIVE, 1100);
  assert(state.active_departure.number == 101);
  assert(state.active_data_source == DATA_SOURCE_LIVE);
  assert(state.screen == SCREEN_DETAIL);
}

static void test_selection_windows(void) {
  AppState state;
  app_state_init(&state, 15, STATION_MODE_NEAREST);
  Departure rows[MAX_DEPARTURES] = {0};
  app_state_set_departures(&state, rows, MAX_DEPARTURES,
                           DATA_SOURCE_SCHEDULE, 0);
  for (int index = 0; index < 5; index++) app_state_move_departure(&state, 1);
  assert(state.selected == 4);
  assert(state.visible_start == 2);
  state.departure_visible_rows = 2;
  app_state_update_visible_start(&state);
  assert(state.visible_start == 3);
  state.picker_selected = 31;
  assert(app_state_picker_window_start(&state, PICKER_VISIBLE_ROWS) == 27);
}

static void test_touch_scroll_state(void) {
  AppState state;
  app_state_init(&state, 15, STATION_MODE_NEAREST);
  state.touch_mode = true;
  state.departure_scroll_px = 1000;
  Departure rows[5] = {0};
  app_state_set_departures(&state, rows, 5, DATA_SOURCE_LIVE, 1000);
  assert(state.departure_scroll_px == 2 * DEPARTURE_ROW_HEIGHT);
  assert(state.visible_start == 2);

  RouteStop route[10] = {0};
  app_state_set_route(&state, route, 10, 8);
  assert(state.route_selected == 8);
  assert(state.route_scroll_px == 6 * ROUTE_ROW_HEIGHT);
}

static void test_live_schedule_merge(void) {
  Departure live[] = {{
    .number = 638,
    .departure = 1050,
    .destination = 24,
    .minutes_late = 5,
    .type = 1,
    .source = DATA_SOURCE_LIVE
  }};
  Departure scheduled[] = {
    { .number = 638, .departure = 750, .destination = 24,
      .type = 1, .source = DATA_SOURCE_SCHEDULE },
    { .number = 640, .departure = 900, .destination = 24,
      .type = 1, .source = DATA_SOURCE_SCHEDULE },
    { .number = 642, .departure = 1200, .destination = 24,
      .type = 1, .source = DATA_SOURCE_SCHEDULE }
  };
  Departure merged[MAX_DEPARTURES];
  int count = app_state_merge_departures(
    live, 1, DATA_SOURCE_LIVE, scheduled, 3, merged, MAX_DEPARTURES);
  assert(count == 3);
  assert(merged[0].number == 640);
  assert(merged[0].source == DATA_SOURCE_SCHEDULE);
  assert(merged[1].number == 638);
  assert(merged[1].departure == 1050);
  assert(merged[1].source == DATA_SOURCE_LIVE);
  assert(merged[2].number == 642);
  assert(app_state_departure_source(merged, count, DATA_SOURCE_LIVE) ==
         DATA_SOURCE_LIVE);

  count = app_state_merge_departures(
    NULL, 0, DATA_SOURCE_LIVE, scheduled, 3, merged, MAX_DEPARTURES);
  assert(count == 3);
  assert(app_state_departure_source(merged, count, DATA_SOURCE_LIVE) ==
         DATA_SOURCE_SCHEDULE);
}

static void test_severe_delay_service_day_merge(void) {
  const int delays[] = {31, 100, 130, 255};
  for (unsigned index = 0; index < sizeof(delays) / sizeof(delays[0]); index++) {
    int32_t scheduled_time = 2000000 + (int32_t)index * 1000;
    Departure live = {
      .number = 638,
      .departure = scheduled_time + delays[index] * 60,
      .destination = 24,
      .minutes_late = (uint8_t)delays[index],
      .type = 1,
      .source = DATA_SOURCE_LIVE
    };
    Departure scheduled[] = {
      { .number = 638, .departure = scheduled_time, .destination = 24,
        .type = 1, .source = DATA_SOURCE_SCHEDULE },
      { .number = 638, .departure = scheduled_time + 24 * 60 * 60,
        .destination = 24, .type = 1, .source = DATA_SOURCE_SCHEDULE }
    };
    Departure merged[MAX_DEPARTURES];
    int count = app_state_merge_departures(
      &live, 1, DATA_SOURCE_LIVE, scheduled, 2, merged, MAX_DEPARTURES);
    assert(count == 2);
    assert(merged[0].number == 638);
    assert(merged[0].source == DATA_SOURCE_LIVE);
    assert(merged[0].minutes_late == delays[index]);
    assert(merged[1].source == DATA_SOURCE_SCHEDULE);
  }

  // The same occurrence still merges when its delay pushes the estimate over
  // midnight; tomorrow's reuse of the train number remains a separate row.
  int32_t before_midnight = 10 * 24 * 60 * 60 - 10 * 60;
  Departure crossing = {
    .number = 174, .departure = before_midnight + 130 * 60,
    .destination = 24, .minutes_late = 130,
    .type = 1, .source = DATA_SOURCE_LIVE
  };
  Departure days[] = {
    { .number = 174, .departure = before_midnight, .destination = 24,
      .type = 1, .source = DATA_SOURCE_SCHEDULE },
    { .number = 174, .departure = before_midnight + 24 * 60 * 60,
      .destination = 24, .type = 1, .source = DATA_SOURCE_SCHEDULE }
  };
  Departure merged[MAX_DEPARTURES];
  int count = app_state_merge_departures(
    &crossing, 1, DATA_SOURCE_LIVE, days, 2, merged, MAX_DEPARTURES);
  assert(count == 2);
  assert(merged[0].source == DATA_SOURCE_LIVE);
  assert(merged[1].source == DATA_SOURCE_SCHEDULE);
}

static void test_route_auto_follow(void) {
  AppState state;
  app_state_init(&state, 15, STATION_MODE_PREFERRED);
  RouteStop route[8] = {0};
  for (int index = 0; index < 8; index++)
    route[index].estimated = (index + 1) * 100;
  app_state_set_route(&state, route, 8, 1);
  state.route_auto_follow = true;

  assert(!app_state_follow_route(&state, 4, 199));
  assert(state.route_selected == 1);
  assert(app_state_follow_route(&state, 4, 201));
  assert(state.route_selected == 2);
  assert(state.route_scroll_px == 0);
  assert(app_state_follow_route(&state, 4, 501));
  assert(state.route_selected == 5);
  assert(state.route_scroll_px == 3 * ROUTE_ROW_HEIGHT);

  state.touch_mode = true;
  state.route_selected = 2;
  assert(app_state_follow_route(&state, 4, 701));
  assert(state.route_selected == 2);
  assert(state.route_scroll_px == 4 * ROUTE_ROW_HEIGHT);

  state.route_auto_follow = false;
  assert(!app_state_follow_route(&state, 4, 800));

  app_state_pause_route_follow(&state, 250);
  assert(!app_state_follow_route(&state, 4, 309));
  assert(app_state_follow_route(&state, 4, 310));
  assert(state.route_auto_follow);
  assert(state.route_follow_resume_at == 0);
}

static void test_schedule_decoder(void) {
  // CTS1 header, one template mapped to every weekday, then two trains.
  const uint8_t bytes[] = {
    'C', 'T', 'S', '1', 1, 1, 0, 0, 0, 0, 0, 0, 0,
    2, 0,
    102, 0, 44, 1, 34, 0, 15, 30, 24, 30,
    104, 0, 104, 1, 33, 0, 25, 60
  };
  ScheduleIndex index;
  assert(schedule_codec_index(bytes, sizeof(bytes), &index));
  assert(schedule_codec_hash(bytes, sizeof(bytes)) != 0);
  ScheduleServiceDay day = { .weekday = 1, .midnight = 1000000 };
  Departure departures[MAX_DEPARTURES];
  int count = schedule_codec_departures(bytes, sizeof(bytes), &index, 0,
                                        &day, 1, 1000000,
                                        departures, MAX_DEPARTURES);
  assert(count == 2);
  assert(departures[0].number == 102);
  assert(departures[0].destination == 24);
  assert(departures[0].source == DATA_SOURCE_SCHEDULE);
  assert(departures[0].departure == 1000000 + 300 * 60);
  assert(departures[1].number == 104);

  RouteStop route[MAX_ROUTE_STOPS];
  int boarding = -1;
  count = schedule_codec_route(bytes, sizeof(bytes), &index, 102, 15,
                               1000000 + 330 * 60, &day, 1,
                               route, MAX_ROUTE_STOPS, &boarding);
  assert(count == 3);
  assert(boarding == 1);
  assert(route[0].station == 0);
  assert(route[1].station == 15);
  assert(route[2].station == 24);
  AppState state;
  app_state_init(&state, 15, STATION_MODE_PREFERRED);
  app_state_set_route(&state, route, count, boarding);
  assert(state.route_boarding_index == 1);
  assert(state.route_selected == 1);
  app_state_move_route(&state, 1);
  assert(state.route_boarding_index == 1);
  assert(state.route_selected == 2);

  count = schedule_codec_departures(bytes, sizeof(bytes), &index, 24,
                                    &day, 1, 1000000,
                                    departures, MAX_DEPARTURES);
  assert(count == 0); // A terminal arrival is not boardable.

  uint8_t invalid[sizeof(bytes)];
  memcpy(invalid, bytes, sizeof(bytes));
  invalid[20] = STATION_COUNT;
  assert(!schedule_codec_index(invalid, sizeof(invalid), &index));
}

static void test_live_and_detail_protocol_validation(void) {
  LiveResponse live;
  assert(protocol_parse_live_response(
    "9,Palo Alto,1700000000,1,638,24,1700015300,255,1", &live));
  assert(live.request_id == 9);
  assert(live.station == 15);
  assert(live.departures[0].minutes_late == 255);
  assert(!protocol_parse_live_response(
    "9,Palo Alto,1700000000,1,638,24,1700015300,256,1", &live));

  DetailResponse detail;
  assert(protocol_parse_detail_response(
    "10,638,1700000000,3,0,120,15,125,24,130", &detail));
  assert(detail.request_id == 10);
  assert(detail.train_number == 638);
  assert(detail.count == 3);
  assert(detail.stops[1].station == 15);
  assert(detail.stops[1].minutes_late == 125);
  assert(!protocol_parse_detail_response(
    "10,638,1700000000,2,15,1,15,2", &detail));
  assert(!protocol_parse_detail_response(
    "10,638,1700000000,1,15,1,24,2", &detail));
  assert(!protocol_parse_detail_response(
    "10,638,1700000000,1,15,256", &detail));
}

static int rounded_q8(int32_t value) {
  return (value + 128) / 256;
}

static void assert_monotonic_spring(int from, int to, int stiffness,
                                    int damping) {
  const uint32_t frame_times[] = {38, 35, 34, 33, 38, 39, 38, 39, 39, 33};
  int32_t position = from * 256;
  int32_t velocity = 0;
  int previous = from;
  for (unsigned index = 0;
       index < sizeof(frame_times) / sizeof(frame_times[0]); index++) {
    spring_advance_q8(&position, &velocity, to * 256,
                      frame_times[index], stiffness, damping);
    int rendered = rounded_q8(position);
    if (to > from) {
      assert(rendered >= previous);
      assert(rendered <= to);
    } else {
      assert(rendered <= previous);
      assert(rendered >= to);
    }
    previous = rendered;
  }
}

static void test_spring_frame_stability(void) {
  // Button spring constants previously reversed by a pixel at 34-40 ms.
  assert_monotonic_spring(0, 36, 400, 40);
  assert_monotonic_spring(36, 0, 400, 40);
  // The shared touch spring uses these constants and the same integrator.
  assert_monotonic_spring(0, 50, 256, 32);
  assert_monotonic_spring(50, 0, 256, 32);

  // A capped delayed frame must remain bounded and move toward the target.
  int32_t position = 0;
  int32_t velocity = 0;
  spring_advance_q8(&position, &velocity, 36 * 256, 50, 400, 40);
  assert(position > 0 && position <= 36 * 256);
}

int main(void) {
  test_stable_detail_copy();
  test_selection_windows();
  test_touch_scroll_state();
  test_live_schedule_merge();
  test_severe_delay_service_day_merge();
  test_route_auto_follow();
  test_schedule_decoder();
  test_live_and_detail_protocol_validation();
  test_spring_frame_stability();
  puts("native model tests passed");
  return 0;
}
