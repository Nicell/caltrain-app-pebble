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
