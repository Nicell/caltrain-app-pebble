#pragma once

#include "ui.h"

typedef enum {
  SCREEN_ACTION_NONE,
  SCREEN_ACTION_OPEN_DETAIL,
  SCREEN_ACTION_APPLY_STATION,
  SCREEN_ACTION_EXIT
} ScreenAction;

typedef struct {
  void (*draw)(GContext *ctx, const AppState *state, const UiLayout *layout,
               int32_t now);
  ScreenAction (*move)(AppState *state, int delta);
  ScreenAction (*activate)(AppState *state);
  ScreenAction (*back)(AppState *state);
  ScreenAction (*tap)(AppState *state, const UiLayout *layout, GPoint point);
} Screen;

const Screen *screens_current(const AppState *state);
const Screen *screens_get(ScreenId screen);
void screens_enter_touch_mode(AppState *state);
void screens_enter_button_mode(AppState *state);
bool screens_scroll_by(AppState *state, const UiLayout *layout, int delta_px);
void screens_snap_scroll(AppState *state, const UiLayout *layout);
int screens_scroll_position(const AppState *state);
int screens_scroll_limit(const AppState *state, const UiLayout *layout);
int screens_scroll_row_height(const AppState *state);
bool screens_set_scroll(AppState *state, const UiLayout *layout, int position);
bool screens_set_scroll_visual(AppState *state, const UiLayout *layout,
                               int position);
