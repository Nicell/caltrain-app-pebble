#pragma once

#include <pebble.h>

#include "app_state.h"

typedef struct {
  GRect bounds;
  GRect clock;
  GRect footer;
  GRect header;
  GRect departure_rows[3];
  int departure_visible_rows;
  GRect picker_rows[PICKER_VISIBLE_ROWS];
  int picker_visible_rows;
  GRect route_rows[ROUTE_VISIBLE_ROWS];
  int route_visible_rows;
} UiLayout;

void ui_init(void);
void ui_deinit(void);
UiLayout ui_layout_make(GRect bounds);
int ui_departure_hit(const UiLayout *layout, GPoint point);
int ui_picker_hit(const UiLayout *layout, GPoint point);
int ui_route_hit(const UiLayout *layout, GPoint point);
void ui_draw_departures(GContext *ctx, const AppState *state,
                        const UiLayout *layout, int32_t now);
void ui_draw_station_picker(GContext *ctx, const AppState *state,
                            const UiLayout *layout, int32_t now);
void ui_draw_detail(GContext *ctx, const AppState *state,
                    const UiLayout *layout, int32_t now);
void ui_draw_route(GContext *ctx, const AppState *state,
                   const UiLayout *layout, int32_t now);
