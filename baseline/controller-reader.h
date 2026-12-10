/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MOONLIGHT_NEXTUI_CONTROLLER_READER_H
#define MOONLIGHT_NEXTUI_CONTROLLER_READER_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* Local controls follow the SDL controller button range. */
enum {
  CONTROLLER_VOLUME_DOWN = SDL_CONTROLLER_BUTTON_MAX,
  CONTROLLER_VOLUME_UP,
  CONTROLLER_INPUT_BUTTON_COUNT,
};

struct controller_input {
  bool axis;
  unsigned control;
  int16_t value;
  unsigned kernel_code;
  uint64_t kernel_us;
};

/* A null event reports that the input device stopped responding. */
typedef void (*controller_input_handler)(const struct controller_input *event, void *context);

bool controller_reader_start(SDL_GameController *pad, controller_input_handler handler, void *context);
void controller_reader_stop(void);

struct libevdev;
struct h700_power_button {
  struct libevdev *device;
  int64_t down_us;
  bool pressed;
};

bool h700_power_button_open(struct h700_power_button *button);
bool h700_power_button_poll(struct h700_power_button *button);
void h700_power_button_close(struct h700_power_button *button);

#endif
