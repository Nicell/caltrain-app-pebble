#pragma once

#include <pebble.h>

#include "app_state.h"

typedef struct {
  GRect bounds;
  GRect clock;
  GRect footer;
  GRect header;
  GRect departure_viewport;
  GRect departure_rows[3];
  int departure_visible_rows;
  int departure_row_height;
  GRect picker_viewport;
  GRect picker_rows[PICKER_VISIBLE_ROWS];
  int picker_visible_rows;
  int picker_row_height;
  GRect route_viewport;
  GRect route_rows[ROUTE_VISIBLE_ROWS];
  int route_visible_rows;
} UiLayout;

void ui_init(void);
void ui_deinit(void);
UiLayout ui_layout_make(GRect bounds);
int ui_departure_hit(const UiLayout *layout, const AppState *state,
                     GPoint point);
int ui_picker_hit(const UiLayout *layout, const AppState *state, GPoint point);
int ui_route_hit(const UiLayout *layout, const AppState *state, GPoint point);
void ui_draw_departures(GContext *ctx, const AppState *state,
                        const UiLayout *layout, int32_t now);
void ui_draw_station_picker(GContext *ctx, const AppState *state,
                            const UiLayout *layout, int32_t now);
void ui_draw_detail(GContext *ctx, const AppState *state,
                    const UiLayout *layout, int32_t now);
void ui_draw_route(GContext *ctx, const AppState *state,
                   const UiLayout *layout, int32_t now);
