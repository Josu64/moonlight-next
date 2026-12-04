/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MOONLIGHT_NEXTUI_CONTROLLER_READER_H
#define MOONLIGHT_NEXTUI_CONTROLLER_READER_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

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

#endif
