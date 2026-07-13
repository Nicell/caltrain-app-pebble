#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "stations.generated.h"

typedef struct {
  GFont micro;
  GFont tiny;
  GFont small;
  GFont small_bold;
  GFont route;
  GFont body;
  GFont body_bold;
  GFont time;
  GFont hero;
  GPath *pin_tip;
  GPath *star;
} UiTheme;

static UiTheme s_theme;
static GPoint s_pin_points[] = {{-6, 0}, {6, 0}, {0, 10}};
static const GPathInfo PIN_PATH = {3, s_pin_points};
static GPoint s_star_points[] = {
  {0, -9}, {2, -3}, {9, -3}, {4, 1}, {6, 8},
  {0, 4}, {-6, 8}, {-4, 1}, {-9, -3}, {-2, -3}
};
static const GPathInfo STAR_PATH = {10, s_star_points};

#define TIME_CACHE_COUNT 16

typedef struct {
  int32_t minute;
  bool compact;
  bool style_24h;
  bool valid;
  char text[12];
} TimeCacheEntry;

static TimeCacheEntry s_time_cache[TIME_CACHE_COUNT];
static uint8_t s_time_cache_next;

void ui_init(void) {
  s_theme.micro = fonts_get_system_font(FONT_KEY_GOTHIC_09);
  s_theme.tiny = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  s_theme.small = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  s_theme.small_bold = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_theme.route = fonts_get_system_font(FONT_KEY_ROBOTO_CONDENSED_21);
  s_theme.body = fonts_get_system_font(FONT_KEY_GOTHIC_24);
  s_theme.body_bold = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_theme.time = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_theme.hero = fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD);
  s_theme.pin_tip = gpath_create(&PIN_PATH);
  s_theme.star = gpath_create(&STAR_PATH);
}

void ui_deinit(void) {
  if (s_theme.pin_tip) gpath_destroy(s_theme.pin_tip);
  if (s_theme.star) gpath_destroy(s_theme.star);
}

UiLayout ui_layout_make(GRect bounds) {
  UiLayout layout = { .bounds = bounds };
  int width = bounds.size.w;
  int height = bounds.size.h;
  layout.clock = GRect(0, PBL_IF_ROUND_ELSE(3, 1), width, 30);
  layout.footer = GRect(PBL_IF_ROUND_ELSE(38, 8),
                        height - PBL_IF_ROUND_ELSE(29, 26),
                        width - PBL_IF_ROUND_ELSE(76, 16), 24);
  layout.header = GRect(PBL_IF_ROUND_ELSE(38, 10),
                        PBL_IF_ROUND_ELSE(34, 23),
                        width - PBL_IF_ROUND_ELSE(76, 20),
                        PBL_IF_ROUND_ELSE(43, 40));
  int departure_x = PBL_IF_ROUND_ELSE(28, 8);
  int departure_width = width - departure_x * 2;
  layout.departure_visible_rows = 3;
  layout.departure_row_height = PBL_IF_ROUND_ELSE(DEPARTURE_ROW_HEIGHT, 46);
  int departure_y = PBL_IF_ROUND_ELSE(78, 64);
  layout.departure_viewport = GRect(
    0, departure_y, width,
    layout.departure_visible_rows * layout.departure_row_height);
  for (int row = 0; row < 3; row++)
    layout.departure_rows[row] = GRect(
      departure_x, departure_y + row * layout.departure_row_height,
      departure_width, layout.departure_row_height);
  int picker_x = PBL_IF_ROUND_ELSE(40, 8);
  layout.picker_visible_rows = PICKER_VISIBLE_ROWS;
  layout.picker_row_height = PBL_IF_ROUND_ELSE(PICKER_ROW_HEIGHT, 32);
  int picker_y = PBL_IF_ROUND_ELSE(44, 38);
  layout.picker_viewport = GRect(
    0, picker_y, width,
    layout.picker_visible_rows * layout.picker_row_height);
  for (int row = 0; row < PICKER_VISIBLE_ROWS; row++)
    layout.picker_rows[row] = GRect(
      picker_x, picker_y + row * layout.picker_row_height,
      width - picker_x * 2, layout.picker_row_height);
  int route_x = PBL_IF_ROUND_ELSE(30, 5);
  layout.route_visible_rows = PBL_IF_ROUND_ELSE(4, 3);
  layout.route_viewport = GRect(
    0, 93, width, layout.route_visible_rows * ROUTE_ROW_HEIGHT);
  for (int row = 0; row < ROUTE_VISIBLE_ROWS; row++)
    layout.route_rows[row] = GRect(
      route_x, 93 + row * ROUTE_ROW_HEIGHT,
      width - route_x * 2, ROUTE_ROW_HEIGHT);
  return layout;
}

static bool point_in_rect(GPoint point, GRect rect) {
  return point.x >= rect.origin.x && point.y >= rect.origin.y &&
         point.x < rect.origin.x + rect.size.w &&
         point.y < rect.origin.y + rect.size.h;
}

int ui_departure_hit(const UiLayout *layout, const AppState *state,
                     GPoint point) {
  GRect station_target = GRect(
                               0, layout->header.origin.y +
                                  PBL_IF_ROUND_ELSE(-4, 0),
                               layout->bounds.size.w,
                               layout->header.size.h + 13);
  if (point_in_rect(point, station_target)) return -1;
  if (point_in_rect(point, layout->departure_viewport)) {
    int content_y = point.y - layout->departure_viewport.origin.y +
                    state->departure_scroll_px;
    int index = content_y / layout->departure_row_height;
    if (index >= 0 && index < state->departure_count) return index;
  }
  return -2;
}

int ui_picker_hit(const UiLayout *layout, const AppState *state, GPoint point) {
  if (point_in_rect(point, layout->picker_viewport)) {
    int content_y = point.y - layout->picker_viewport.origin.y +
                    state->picker_scroll_px;
    int index = content_y / layout->picker_row_height;
    if (index >= 0 && index < PICKER_COUNT) return index;
  }
  return -1;
}

int ui_route_hit(const UiLayout *layout, const AppState *state, GPoint point) {
  if (point_in_rect(point, layout->route_viewport)) {
    int content_y = point.y - layout->route_viewport.origin.y +
                    state->route_scroll_px;
    int index = content_y / ROUTE_ROW_HEIGHT;
    if (index >= 0 && index < state->route_count) return index;
  }
  return -1;
}

static void draw_text(GContext *ctx, const char *text, GFont font, GColor color,
                      GRect rect, GTextAlignment alignment) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, rect, GTextOverflowModeTrailingEllipsis,
                     alignment, NULL);
}

static void draw_line(GContext *ctx, GColor color, GPoint from, GPoint to) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, from, to);
}

static void clear_outside_list(GContext *ctx, const UiLayout *layout,
                               GRect viewport) {
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(0, 0, layout->bounds.size.w,
                                viewport.origin.y), 0, GCornerNone);
  int bottom = viewport.origin.y + viewport.size.h;
  graphics_fill_rect(ctx, GRect(0, bottom, layout->bounds.size.w,
                                layout->bounds.size.h - bottom),
                     0, GCornerNone);
}

static int scroll_progress(int scroll_px, int count, int visible_rows,
                           int row_height) {
  if (count <= 0) return 0;
  int maximum = (count - visible_rows) * row_height;
  if (maximum <= 0) return count;
  if (scroll_px < 0) scroll_px = 0;
  if (scroll_px > maximum) scroll_px = maximum;
  return 1 + (scroll_px * (count - 1) + maximum / 2) / maximum;
}

static void format_cached_time(int32_t timestamp, bool compact,
                               char *buffer, size_t size) {
  int32_t minute = timestamp / 60;
  bool style_24h = clock_is_24h_style();
  for (int index = 0; index < TIME_CACHE_COUNT; index++) {
    TimeCacheEntry *entry = &s_time_cache[index];
    if (entry->valid && entry->minute == minute &&
        entry->compact == compact && entry->style_24h == style_24h) {
      snprintf(buffer, size, "%s", entry->text);
      return;
    }
  }

  TimeCacheEntry *entry = &s_time_cache[s_time_cache_next];
  s_time_cache_next = (s_time_cache_next + 1) % TIME_CACHE_COUNT;
  time_t value = timestamp;
  struct tm *local = localtime(&value);
  if (style_24h) {
    snprintf(entry->text, sizeof(entry->text), "%02d:%02d",
             local->tm_hour, local->tm_min);
  } else {
    int hour = local->tm_hour % 12;
    if (!hour) hour = 12;
    if (compact)
      snprintf(entry->text, sizeof(entry->text), "%d:%02d",
               hour, local->tm_min);
    else
      snprintf(entry->text, sizeof(entry->text), "%d:%02d %s",
               hour, local->tm_min, local->tm_hour < 12 ? "AM" : "PM");
  }
  entry->minute = minute;
  entry->compact = compact;
  entry->style_24h = style_24h;
  entry->valid = true;
  snprintf(buffer, size, "%s", entry->text);
}

static void format_time(int32_t timestamp, char *buffer, size_t size) {
  format_cached_time(timestamp, false, buffer, size);
}

static void format_compact_time(int32_t timestamp, char *buffer, size_t size) {
  format_cached_time(timestamp, true, buffer, size);
}

static const char *train_type(uint8_t type) {
  if (type == 1) return "Local";
  if (type == 2) return "Limited";
  if (type == 3) return "Express";
  return "Train";
}

static const char *row_train_type(uint8_t type, bool narrow) {
  if (type == 1) return narrow ? "Loc" : "Local";
  if (type == 2) return "Ltd";
  if (type == 3) return "Exp";
  return train_type(type);
}

static const char *route_station_name(uint8_t station) {
  if (station == 0) return "San Francisco";
  if (station == 1) return "22nd St";
  if (station == 3) return "South SF";
  if (station == 5) return "Millbrae";
  if (station == 13) return "Redwood";
  if (station == 17) return "California Ave";
  if (station == 19) return "Mt View";
  if (station == 24) return "San Jose";
  return STATION_NAMES[station];
}

static const char *compact_station_name(uint8_t station) {
  if (station == 0) return "SF";
  return route_station_name(station);
}

static void draw_clock(GContext *ctx, const UiLayout *layout, int32_t now) {
  char text[12];
  format_time(now, text, sizeof(text));
  draw_text(ctx, text, s_theme.body, GColorBlack, layout->clock,
            GTextAlignmentCenter);
}

static void draw_chrome(GContext *ctx, const UiLayout *layout) {
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, layout->bounds, 0, GCornerNone);
}

static void draw_location_pin(GContext *ctx, GPoint center, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_circle(ctx, GPoint(center.x, center.y - 3), 7);
  if (s_theme.pin_tip) {
    gpath_move_to(s_theme.pin_tip, GPoint(center.x, center.y + 1));
    gpath_draw_filled(ctx, s_theme.pin_tip);
  }
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, GPoint(center.x, center.y - 3), 2);
}

static void draw_star(GContext *ctx, GPoint center, GColor color) {
  if (!s_theme.star) return;
  graphics_context_set_fill_color(ctx, color);
  gpath_move_to(s_theme.star, center);
  gpath_draw_filled(ctx, s_theme.star);
}

static void draw_right_chevron(GContext *ctx, GPoint center, GColor color) {
  graphics_context_set_stroke_width(ctx, 2);
  graphics_context_set_stroke_color(ctx, color);
  graphics_draw_line(ctx, GPoint(center.x - 3, center.y - 5),
                     GPoint(center.x + 2, center.y));
  graphics_draw_line(ctx, GPoint(center.x + 2, center.y),
                     GPoint(center.x - 3, center.y + 5));
}

static void draw_train_arrow(GContext *ctx, GPoint center, bool northbound,
                             GColor color) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, GPoint(center.x, center.y - 9),
                     GPoint(center.x, center.y + 9));
  int tip_y = center.y + (northbound ? -9 : 9);
  int wing_y = center.y + (northbound ? -2 : 2);
  graphics_draw_line(ctx, GPoint(center.x - 5, wing_y),
                     GPoint(center.x, tip_y));
  graphics_draw_line(ctx, GPoint(center.x, tip_y),
                     GPoint(center.x + 5, wing_y));
}

static void draw_footer_text(GContext *ctx, const UiLayout *layout,
                             const char *text) {
  draw_text(ctx, text, s_theme.tiny, GColorDarkGray, layout->footer,
            GTextAlignmentCenter);
}

static void format_status(const AppState *state, char *text, size_t size) {
  if (state->sync_state == SYNC_REQUESTING)
    snprintf(text, size, "UPDATING...");
  else if (state->data_source == DATA_SOURCE_SCHEDULE &&
           !state->phone_connected)
    snprintf(text, size, "OFFLINE SCHEDULE");
  else if (state->last_updated) {
    char updated[12];
    format_time(state->last_updated, updated, sizeof(updated));
    snprintf(text, size, "UPDATED %s", updated);
  } else
    snprintf(text, size, "%s", state->status);
}

static void draw_station_header(GContext *ctx, const AppState *state,
                                const UiLayout *layout) {
  GRect rect = layout->header;
  bool focused = !state->touch_mode && state->selected < 0;
  int pin_x = rect.origin.x + PBL_IF_ROUND_ELSE(21, 14);
  draw_location_pin(ctx, GPoint(pin_x, rect.origin.y + 21),
                    focused ? GColorRed : GColorBlack);
  draw_text(ctx, route_station_name(state->station), s_theme.body_bold,
            GColorBlack,
            GRect(pin_x + 18, rect.origin.y + 4, rect.size.w - 52, 32),
            GTextAlignmentLeft);
  draw_right_chevron(ctx,
    GPoint(rect.origin.x + rect.size.w - 14, rect.origin.y + 20),
    focused ? GColorRed : GColorBlack);
  draw_line(ctx, GColorLightGray,
            GPoint(0, rect.origin.y + rect.size.h),
            GPoint(layout->bounds.size.w, rect.origin.y + rect.size.h));
}

static void draw_departure_row(GContext *ctx, const AppState *state,
                               const UiLayout *layout, int index, GRect rect,
                               int32_t now) {
  const Departure *departure = &state->departures[index];
  bool focused = !state->touch_mode && state->selected == index;
  char text[48];
  format_compact_time(departure->departure, text, sizeof(text));
  draw_text(ctx, text, s_theme.time, focused ? GColorRed : GColorBlack,
            GRect(rect.origin.x + 4,
                  rect.origin.y + PBL_IF_ROUND_ELSE(6, 4), 82, 38),
            GTextAlignmentLeft);
  int metadata_x = rect.origin.x + PBL_IF_ROUND_ELSE(68, 65);
  int countdown_x = layout->bounds.size.w - PBL_IF_ROUND_ELSE(65, 46);
  bool northbound = departure->destination < state->station;
  const char *direction = northbound ? "NB" : "SB";
  int destination_x = metadata_x + PBL_IF_ROUND_ELSE(16, 12);
  int destination_width = countdown_x - destination_x - 4;
  draw_train_arrow(ctx,
                   GPoint(metadata_x + 3,
                          rect.origin.y + PBL_IF_ROUND_ELSE(25, 23)),
                   northbound,
                   GColorRed);
  draw_text(ctx, compact_station_name(departure->destination), s_theme.body,
            GColorBlack,
            GRect(destination_x,
                  rect.origin.y + PBL_IF_ROUND_ELSE(0, 1),
                  destination_width, 31),
            GTextAlignmentLeft);
  const char *type = row_train_type(
    departure->type, PBL_IF_ROUND_ELSE(false, true));
  snprintf(text, sizeof(text), "%s %s #%ld", direction, type,
           (long)departure->number);
  draw_text(ctx, text, s_theme.tiny, GColorBlack,
            GRect(destination_x,
                  rect.origin.y + PBL_IF_ROUND_ELSE(25, 25),
                  destination_width, 20), GTextAlignmentLeft);
  int minutes = (departure->departure - now + 59) / 60;
  if (minutes < 0) minutes = 0;
  if (minutes >= 100)
    snprintf(text, sizeof(text), "%dh+", minutes / 60);
  else
    snprintf(text, sizeof(text), minutes ? "%dm" : "Due", minutes);
  draw_text(ctx, text, s_theme.body_bold,
            minutes <= 5 ? GColorRed : GColorBlack,
            GRect(countdown_x,
                  rect.origin.y + PBL_IF_ROUND_ELSE(6, 4), 40, 32),
            GTextAlignmentRight);
  draw_line(ctx, GColorLightGray,
            GPoint(0, rect.origin.y + rect.size.h),
            GPoint(layout->bounds.size.w, rect.origin.y + rect.size.h));
}

void ui_draw_departures(GContext *ctx, const AppState *state,
                        const UiLayout *layout, int32_t now) {
  draw_chrome(ctx, layout);
  int start = state->departure_scroll_px / layout->departure_row_height;
  int offset = state->departure_scroll_px % layout->departure_row_height;
  int visible_count = state->departure_count - start;
  int draw_rows = layout->departure_visible_rows + (offset ? 1 : 0);
  if (visible_count > draw_rows) visible_count = draw_rows;
  for (int row = 0; row < visible_count; row++) {
    GRect rect = layout->departure_rows[0];
    rect.origin.y += row * layout->departure_row_height - offset;
    draw_departure_row(ctx, state, layout, start + row, rect, now);
  }
  clear_outside_list(ctx, layout, layout->departure_viewport);
  draw_clock(ctx, layout, now);
  draw_station_header(ctx, state, layout);
  if (!visible_count) {
    int empty_inset = PBL_IF_ROUND_ELSE(30, 8);
    draw_text(ctx, state->sync_state == SYNC_REQUESTING ? "Loading trains..." :
              "No upcoming trains", s_theme.body_bold, GColorBlack,
              GRect(empty_inset, 116,
                    layout->bounds.size.w - empty_inset * 2, 32),
              GTextAlignmentCenter);
    draw_text(ctx, STATION_NAMES[state->station], s_theme.small, GColorDarkGray,
              GRect(35, 148, layout->bounds.size.w - 70, 25),
              GTextAlignmentCenter);
  }
  char footer[48];
  format_status(state, footer, sizeof(footer));
  draw_footer_text(ctx, layout, footer);
}

void ui_draw_station_picker(GContext *ctx, const AppState *state,
                            const UiLayout *layout, int32_t now) {
  draw_chrome(ctx, layout);
  int start = state->picker_scroll_px / layout->picker_row_height;
  int offset = state->picker_scroll_px % layout->picker_row_height;
  int draw_rows = layout->picker_visible_rows + (offset ? 1 : 0);
  for (int row = 0; row < draw_rows; row++) {
    int index = start + row;
    if (index >= PICKER_COUNT) break;
    GRect rect = layout->picker_rows[0];
    rect.origin.y += row * layout->picker_row_height - offset;
    bool focused = !state->touch_mode && index == state->picker_selected;
    const char *label = index == 0 ? "Use nearest" : STATION_NAMES[index - 1];
    draw_text(ctx, label, focused ? s_theme.body_bold : s_theme.body,
              focused ? GColorRed : GColorBlack,
              GRect(rect.origin.x + 5, rect.origin.y,
                    rect.size.w - 39, 31), GTextAlignmentLeft);
    if (focused && index > 0)
      draw_star(ctx, GPoint(rect.origin.x + rect.size.w - 15,
                            rect.origin.y + 16), GColorRed);
    else if (index == 0)
      draw_location_pin(ctx, GPoint(rect.origin.x + rect.size.w - 16,
                                    rect.origin.y + 17),
                        focused ? GColorRed : GColorBlack);
    draw_line(ctx, GColorLightGray,
              GPoint(0, rect.origin.y + rect.size.h),
              GPoint(layout->bounds.size.w, rect.origin.y + rect.size.h));
  }
  clear_outside_list(ctx, layout, layout->picker_viewport);
  draw_clock(ctx, layout, now);
  draw_line(ctx, GColorLightGray,
            GPoint(0, layout->picker_viewport.origin.y),
            GPoint(layout->bounds.size.w, layout->picker_viewport.origin.y));
  char footer[20];
  int position = state->touch_mode ? scroll_progress(
    state->picker_scroll_px, PICKER_COUNT, layout->picker_visible_rows,
    layout->picker_row_height) : state->picker_selected + 1;
  snprintf(footer, sizeof(footer), "%d / %d", position, PICKER_COUNT);
  draw_footer_text(ctx, layout, footer);
}

static int draw_type_badge(GContext *ctx, const char *type, int center_x, int y) {
  int width = 50;
  if (type[0] == 'L' && type[1] == 'i') width = 66;
  else if (type[0] == 'E') width = 68;
  GRect rect = GRect(center_x - width / 2, y, width, 30);
  graphics_context_set_fill_color(ctx, GColorRed);
  graphics_fill_rect(ctx, rect, 4, GCornersAll);
  draw_text(ctx, type, s_theme.body_bold, GColorWhite,
            GRect(rect.origin.x, rect.origin.y - 2, rect.size.w, 30),
            GTextAlignmentCenter);
  return rect.origin.x + rect.size.w;
}

static void format_active_status(const AppState *state, char *text,
                                 size_t size) {
  if (state->sync_state == SYNC_REQUESTING && !state->active_updated)
    snprintf(text, size, "CHECKING FOR UPDATES...");
  else if (state->active_updated) {
    char updated[12];
    format_time(state->active_updated, updated, sizeof(updated));
    snprintf(text, size, "UPDATED %s", updated);
  } else if (!state->phone_connected)
    snprintf(text, size, "OFFLINE - SCHEDULED");
  else
    snprintf(text, size, "SCHEDULED DEPARTURE");
}

void ui_draw_detail(GContext *ctx, const AppState *state,
                    const UiLayout *layout, int32_t now) {
  draw_chrome(ctx, layout);
  draw_clock(ctx, layout, now);
  if (!state->has_active_departure) return;
  const Departure *departure = &state->active_departure;
  int width = layout->bounds.size.w;
  int content_shift = PBL_IF_ROUND_ELSE(0, 9);
  const char *type = train_type(departure->type);
  int badge_right = draw_type_badge(
    ctx, type, width / 2 - 31, 50 - content_shift);
  char text[64];
  snprintf(text, sizeof(text), "#%ld", (long)departure->number);
  draw_text(ctx, text, s_theme.body_bold, GColorBlack,
            GRect(badge_right + 6, 48 - content_shift,
                  width - badge_right - 10, 34),
            GTextAlignmentLeft);
  GRect route_rect = GRect(PBL_IF_ROUND_ELSE(20, 4), 84 - content_shift,
                           width - PBL_IF_ROUND_ELSE(40, 8), 32);
  snprintf(text, sizeof(text), "%s  >  %s",
           compact_station_name(state->active_station),
           compact_station_name(departure->destination));
  draw_text(ctx, text, s_theme.route, GColorBlack, route_rect,
            GTextAlignmentCenter);
  format_compact_time(departure->departure, text, sizeof(text));
  draw_text(ctx, text, s_theme.hero, GColorBlack,
            GRect(PBL_IF_ROUND_ELSE(34, 8), 111 - content_shift,
                  width - PBL_IF_ROUND_ELSE(112, 64), 60),
            GTextAlignmentLeft);
  int minutes = (departure->departure - now + 59) / 60;
  if (minutes < 0) minutes = 0;
  char minute_text[12];
  if (minutes >= 100)
    snprintf(minute_text, sizeof(minute_text), "%dh+", minutes / 60);
  else
    snprintf(minute_text, sizeof(minute_text), "%d", minutes);
  GFont countdown_font = minutes < 100 ? s_theme.hero : s_theme.time;
  GSize minute_size = graphics_text_layout_get_content_size(
    minute_text, countdown_font, GRect(0, 0, 100, 60),
    GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
  int min_width = minutes < 100 ? 28 : 0;
  int countdown_right = width - PBL_IF_ROUND_ELSE(18, 5);
  int countdown_x = countdown_right - minute_size.w - min_width - 2;
  draw_text(ctx, minute_text, countdown_font, GColorRed,
            GRect(countdown_x, 111 - content_shift, minute_size.w + 2, 60),
            GTextAlignmentLeft);
  if (minutes < 100)
    draw_text(ctx, "min", s_theme.small_bold, GColorRed,
              GRect(countdown_x + minute_size.w + 2, 132 - content_shift,
                    min_width, 24),
              GTextAlignmentLeft);
  int detail_divider_y = 176 - content_shift;
  int detail_metadata_y = 181 - content_shift;
  draw_line(ctx, GColorLightGray, GPoint(0, detail_divider_y),
            GPoint(width, detail_divider_y));
  char scheduled[12];
  format_compact_time(departure->departure - departure->minutes_late * 60,
                      scheduled, sizeof(scheduled));
  if (state->active_data_source != DATA_SOURCE_SCHEDULE &&
      departure->minutes_late > 1) {
    char delay[16];
    snprintf(text, sizeof(text), "Scheduled %s", scheduled);
    if (departure->minutes_late >= 100)
      snprintf(delay, sizeof(delay), "+%dh+", departure->minutes_late / 60);
    else
      snprintf(delay, sizeof(delay), "+%d min", departure->minutes_late);
    GSize scheduled_size = graphics_text_layout_get_content_size(
      text, s_theme.small, GRect(0, 0, width, 28),
      GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    GSize delay_size = graphics_text_layout_get_content_size(
      delay, s_theme.small_bold, GRect(0, 0, width, 28),
      GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    const int dot_gap = 7;
    const int dot_width = 4;
    int group_width = scheduled_size.w + dot_gap + dot_width + dot_gap +
                      delay_size.w;
    int group_x = (width - group_width) / 2;
    draw_text(ctx, text, s_theme.small, GColorBlack,
              GRect(group_x, detail_metadata_y, scheduled_size.w + 1, 28),
              GTextAlignmentLeft);
    int dot_x = group_x + scheduled_size.w + dot_gap + dot_width / 2;
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_circle(ctx,
                         GPoint(dot_x, detail_metadata_y + 13), dot_width / 2);
    draw_text(ctx, delay, s_theme.small_bold, GColorRed,
              GRect(dot_x + dot_width / 2 + dot_gap, detail_metadata_y,
                    delay_size.w + 1, 28), GTextAlignmentLeft);
  } else {
    snprintf(text, sizeof(text), "Scheduled %s", scheduled);
    draw_text(ctx, text, s_theme.small, GColorBlack,
              GRect(20, detail_metadata_y, width - 40, 28),
              GTextAlignmentCenter);
  }
  format_active_status(state, text, sizeof(text));
  draw_footer_text(ctx, layout, text);
}

static void draw_stop_marker(GContext *ctx, GPoint center, bool selected,
                             bool passed, bool boarding_station) {
  int radius = boarding_station ? 8 : 6;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, center, radius);
  graphics_context_set_stroke_color(ctx, boarding_station ?
                                    GColorRed : GColorBlack);
  graphics_context_set_stroke_width(ctx, boarding_station ? 3 : 2);
  graphics_draw_circle(ctx, center, radius);
  if (selected) {
    graphics_context_set_fill_color(ctx, GColorRed);
    graphics_fill_circle(ctx, center, 3);
  } else if (passed) {
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_line(ctx, GPoint(center.x - 3, center.y),
                       GPoint(center.x - 1, center.y + 3));
    graphics_draw_line(ctx, GPoint(center.x - 1, center.y + 3),
                       GPoint(center.x + 4, center.y - 3));
  }
}

static int route_boarding_now_index(const AppState *state, int32_t now) {
  int result = -1;
  int32_t closest = 3 * 60;
  for (int index = 0; index < state->route_count; index++) {
    int32_t delta = state->route_stops[index].estimated - now;
    if (delta < -60 || delta > 2 * 60) continue;
    int32_t distance = delta < 0 ? -delta : delta;
    if (distance < closest) {
      closest = distance;
      result = index;
    }
  }
  return result;
}

void ui_draw_route(GContext *ctx, const AppState *state,
                   const UiLayout *layout, int32_t now) {
  draw_chrome(ctx, layout);
  int width = layout->bounds.size.w;
  char text[48];
  int line_x = PBL_IF_ROUND_ELSE(38, 18);
  int scheduled_x = PBL_IF_ROUND_ELSE(53, 30);
  int station_x = PBL_IF_ROUND_ELSE(105, 77);
  int estimate_x = PBL_IF_ROUND_ELSE(190, 151);
  int time_width = 44;
  int anchor = state->route_scroll_px / ROUTE_ROW_HEIGHT;
  int first = anchor > 0 ? anchor - 1 : 0;
  int last = anchor + layout->route_visible_rows + 1;
  if (last >= state->route_count) last = state->route_count - 1;
  int visible = last >= first ? last - first + 1 : 0;
  int boarding_now_index = route_boarding_now_index(state, now);
  GRect route_clip = GRect(0, 84, width, layout->footer.origin.y - 84);
  if (visible > 0) {
    int first_y = layout->route_rows[0].origin.y + 8 +
                  first * ROUTE_ROW_HEIGHT - state->route_scroll_px;
    int last_y = layout->route_rows[0].origin.y + 8 +
                 last * ROUTE_ROW_HEIGHT - state->route_scroll_px;
    draw_line(ctx, GColorBlack, GPoint(line_x, first_y), GPoint(line_x, last_y));
  }
  for (int row = 0; row < visible; row++) {
    int index = first + row;
    const RouteStop *stop = &state->route_stops[index];
    GRect rect = layout->route_rows[0];
    rect.origin.y += index * ROUTE_ROW_HEIGHT - state->route_scroll_px;
    int center_y = rect.origin.y + 8;
    bool selected = !state->touch_mode && index == state->route_selected;
    bool passed = stop->estimated < now;
    bool boarding_now = index == boarding_now_index;
    char scheduled[12], estimated[12];
    format_compact_time(stop->scheduled, scheduled, sizeof(scheduled));
    format_compact_time(stop->estimated, estimated, sizeof(estimated));
    draw_text(ctx, scheduled, selected ? s_theme.small_bold : s_theme.small,
              GColorBlack,
              GRect(scheduled_x, rect.origin.y - 3, time_width, 26),
              GTextAlignmentLeft);
    draw_stop_marker(ctx, GPoint(line_x, center_y), selected, passed,
                     index == state->route_boarding_index);
    const char *station_name = compact_station_name(stop->station);
    int station_width = estimate_x - station_x - 5;
    GFont station_font = selected ? s_theme.small_bold : s_theme.small;
    draw_text(ctx, station_name, station_font, GColorBlack,
              GRect(station_x, rect.origin.y - 3, station_width, 25),
              GTextAlignmentLeft);
    draw_text(ctx, estimated, selected ? s_theme.small_bold : s_theme.small,
              selected ? GColorRed : GColorBlack,
              GRect(estimate_x, rect.origin.y - 3, time_width, 25),
              GTextAlignmentLeft);
    if (boarding_now)
      draw_text(ctx, "Boarding now", s_theme.micro, GColorDarkGray,
                GRect(station_x, rect.origin.y + 14,
                      estimate_x - station_x - 5, 14), GTextAlignmentLeft);
  }
  clear_outside_list(ctx, layout, route_clip);
  draw_clock(ctx, layout, now);
  snprintf(text, sizeof(text), "To %s",
           route_station_name(state->active_departure.destination));
  draw_text(ctx, text, s_theme.body, GColorBlack,
            GRect(PBL_IF_ROUND_ELSE(40, 8), 32,
                  width - PBL_IF_ROUND_ELSE(80, 16), 31),
            GTextAlignmentCenter);
  draw_text(ctx, "SCHED", s_theme.micro, GColorBlack,
            GRect(scheduled_x, 66, time_width, 16), GTextAlignmentCenter);
  draw_text(ctx, "EST", s_theme.micro, GColorBlack,
            GRect(estimate_x, 66, time_width, 16), GTextAlignmentCenter);
  draw_line(ctx, GColorLightGray, GPoint(0, 84), GPoint(width, 84));
  if (state->route_count) {
    int position = state->touch_mode ? scroll_progress(
      state->route_scroll_px, state->route_count, layout->route_visible_rows,
      ROUTE_ROW_HEIGHT) : state->route_selected + 1;
    snprintf(text, sizeof(text), "%d of %d", position, state->route_count);
    draw_text(ctx, text, s_theme.body, GColorBlack,
              GRect(20, layout->bounds.size.h - 35, width - 40, 31),
              GTextAlignmentCenter);
  }
}
