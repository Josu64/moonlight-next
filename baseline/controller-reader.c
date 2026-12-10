/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include "controller-reader.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <libevdev/libevdev.h>
#include <linux/input.h>
#include <poll.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* The fixed layout exposed by the installed H700 SDL driver. */
static const char h700_mapping[] =
    "19000000010000000100000000016e01,ANBERNIC-keys,"
    "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,guide:b8,"
    "leftstick:b9,rightstick:b10,lefttrigger:a2,righttrigger:a5,leftx:a0,lefty:a1,"
    "rightx:a3,righty:a4,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";

struct binding {
  unsigned code;
  unsigned control;
  bool axis;
};

/* evdev codes describe the original kernel layout, before NextUI remaps it. */
static const struct binding buttons[] = {
  {BTN_SOUTH, SDL_CONTROLLER_BUTTON_B, false},
  {BTN_EAST, SDL_CONTROLLER_BUTTON_A, false},
  {BTN_C, SDL_CONTROLLER_BUTTON_X, false},
  {BTN_NORTH, SDL_CONTROLLER_BUTTON_Y, false},
  {BTN_WEST, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, false},
  {BTN_Z, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, false},
  {BTN_TL, SDL_CONTROLLER_BUTTON_BACK, false},
  {BTN_TR, SDL_CONTROLLER_BUTTON_START, false},
  {BTN_TL2, SDL_CONTROLLER_BUTTON_GUIDE, false},
  {BTN_TR2, SDL_CONTROLLER_BUTTON_LEFTSTICK, false},
  {BTN_MODE, SDL_CONTROLLER_BUTTON_RIGHTSTICK, false},
  {BTN_SELECT, SDL_CONTROLLER_AXIS_TRIGGERLEFT, true},
  {BTN_START, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, true},
  {KEY_VOLUMEDOWN, CONTROLLER_VOLUME_DOWN, false},
  {KEY_VOLUMEUP, CONTROLLER_VOLUME_UP, false},
};

static const struct binding sticks[] = {
  {ABS_Z, SDL_CONTROLLER_AXIS_LEFTX, true},
  {ABS_RX, SDL_CONTROLLER_AXIS_LEFTY, true},
  {ABS_RY, SDL_CONTROLLER_AXIS_RIGHTX, true},
  {ABS_RZ, SDL_CONTROLLER_AXIS_RIGHTY, true},
};

static struct {
  struct libevdev *device;
  SDL_Thread *thread;
  int fd, stop_pipe[2];
  controller_input_handler handler;
  void *context;
  int16_t axes[SDL_CONTROLLER_AXIS_MAX];
  int16_t buttons[CONTROLLER_INPUT_BUTTON_COUNT];
} reader = {.fd = -1, .stop_pipe = {-1, -1}};

static bool matches_device(const struct libevdev *device) {
  const char *name = libevdev_get_name(device);
  if (!name || strcmp(name, "ANBERNIC-keys") != 0 ||
      libevdev_get_id_bustype(device) != BUS_HOST || libevdev_get_id_vendor(device) != 1 ||
      libevdev_get_id_product(device) != 1 || libevdev_get_id_version(device) != 0x100)
    return false;
  for (size_t i = 0; i < SDL_arraysize(buttons); ++i) {
    if (buttons[i].control < SDL_CONTROLLER_BUTTON_MAX &&
        !libevdev_has_event_code(device, EV_KEY, buttons[i].code))
      return false;
  }
  for (size_t i = 0; i < SDL_arraysize(sticks); ++i) {
    const struct input_absinfo *axis = libevdev_get_abs_info(device, sticks[i].code);
    if (!axis || axis->minimum >= 0 || axis->maximum <= 0)
      return false;
  }
  return libevdev_has_event_code(device, EV_ABS, ABS_HAT0X) &&
         libevdev_has_event_code(device, EV_ABS, ABS_HAT0Y);
}

static struct libevdev *open_matching_device(bool (*matches)(const struct libevdev *)) {
  glob_t paths = {0};
  struct libevdev *found = NULL;
  if (glob("/dev/input/event*", 0, NULL, &paths) == 0) {
    for (size_t i = 0; i < paths.gl_pathc; ++i) {
      int fd = open(paths.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0)
        continue;
      struct libevdev *device = NULL;
      if (libevdev_new_from_fd(fd, &device) == 0 && matches(device) &&
          libevdev_set_clock_id(device, CLOCK_MONOTONIC) == 0) {
        found = device;
        break;
      }
      libevdev_free(device);
      close(fd);
    }
  }
  globfree(&paths);
  return found;
}

static bool open_device(void) {
  reader.device = open_matching_device(matches_device);
  if (!reader.device)
    return false;
  reader.fd = libevdev_get_fd(reader.device);
  return true;
}

static void deliver(bool axis, unsigned control, int16_t value, unsigned code, uint64_t time) {
  int16_t *last = axis ? &reader.axes[control] : &reader.buttons[control];
  if (*last == value)
    return;
  *last = value;
  const struct controller_input input = {
    .axis = axis, .control = control, .value = value, .kernel_code = code, .kernel_us = time,
  };
  reader.handler(&input, reader.context);
}

static void deliver_key(const struct binding *binding, int value, uint64_t time) {
  /* Linux value 2 is an autorepeat, not another state change. */
  if (value == 0 || value == 1) {
    int16_t scaled = binding->axis ? value * SDL_JOYSTICK_AXIS_MAX : value;
    deliver(binding->axis, binding->control, scaled, binding->code, time);
  }
}

static void deliver_stick(const struct binding *binding, int value, uint64_t time) {
  const struct input_absinfo *range = libevdev_get_abs_info(reader.device, binding->code);
  value = SDL_max(range->minimum, SDL_min(value, range->maximum));
  int maximum = value < 0 ? -SDL_JOYSTICK_AXIS_MIN : SDL_JOYSTICK_AXIS_MAX;
  int64_t bound = value < 0 ? -(int64_t)range->minimum : range->maximum;
  int16_t scaled = (int64_t)value * maximum / bound;
  deliver(true, binding->control, scaled, binding->code, time);
}

static void deliver_hat(unsigned code, int value, uint64_t time) {
  bool horizontal = code == ABS_HAT0X;
  unsigned negative = horizontal ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : SDL_CONTROLLER_BUTTON_DPAD_UP;
  unsigned positive = horizontal ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : SDL_CONTROLLER_BUTTON_DPAD_DOWN;
  unsigned released = value < 0 ? positive : negative;
  unsigned other = value < 0 ? negative : positive;
  deliver(false, released, 0, code, time);
  deliver(false, other, value != 0, code, time);
}

static void refresh_state(void) {
  for (size_t i = 0; i < SDL_arraysize(buttons); ++i)
    deliver_key(&buttons[i], libevdev_get_event_value(reader.device, EV_KEY, buttons[i].code), 0);
  for (size_t i = 0; i < SDL_arraysize(sticks); ++i)
    deliver_stick(&sticks[i], libevdev_get_event_value(reader.device, EV_ABS, sticks[i].code), 0);
  deliver_hat(ABS_HAT0X, libevdev_get_event_value(reader.device, EV_ABS, ABS_HAT0X), 0);
  deliver_hat(ABS_HAT0Y, libevdev_get_event_value(reader.device, EV_ABS, ABS_HAT0Y), 0);
}

static void handle_event(const struct input_event *event) {
  uint64_t time = (uint64_t)event->time.tv_sec * 1000000 + event->time.tv_usec;
  if (event->type == EV_KEY) {
    for (size_t i = 0; i < SDL_arraysize(buttons); ++i) {
      if (event->code == buttons[i].code) {
        deliver_key(&buttons[i], event->value, time);
        return;
      }
    }
  } else if (event->type == EV_ABS) {
    if (event->code == ABS_HAT0X || event->code == ABS_HAT0Y) {
      deliver_hat(event->code, event->value, time);
      return;
    }
    for (size_t i = 0; i < SDL_arraysize(sticks); ++i) {
      if (event->code == sticks[i].code) {
        deliver_stick(&sticks[i], event->value, time);
        return;
      }
    }
  }
}

static int read_pending(void) {
  struct input_event event;
  for (int count = 0; count < 64; ++count) {
    int status = libevdev_next_event(reader.device, LIBEVDEV_READ_FLAG_NORMAL, &event);
    if (status < 0)
      return status;
    if (status == LIBEVDEV_READ_STATUS_SYNC) {
      do {
        status = libevdev_next_event(reader.device, LIBEVDEV_READ_FLAG_SYNC, &event);
      } while (status >= 0 || status == -EINTR);
      if (status != -EAGAIN)
        return status;
      refresh_state();
    } else {
      handle_event(&event);
    }
  }
  return 0;
}

static int controller_thread(void *unused) {
  (void)unused;
  struct pollfd fds[] = {
    {.fd = reader.stop_pipe[0], .events = POLLIN},
    {.fd = reader.fd, .events = POLLIN},
  };
  refresh_state();
  while (true) {
    /* Drain libevdev's queue before blocking on the kernel descriptor. */
    if (poll(fds, 1, 0) > 0)
      return 0;
    int status = read_pending();
    if (status == 0 || status == -EINTR)
      continue;
    if (status != -EAGAIN)
      break;
    int ready = poll(fds, SDL_arraysize(fds), -1);
    if (ready < 0 && errno == EINTR)
      continue;
    if (ready < 0)
      break;
    if (fds[0].revents)
      return 0;
    if (fds[1].revents & (POLLERR | POLLHUP | POLLNVAL))
      break;
  }
  reader.handler(NULL, reader.context);
  return 1;
}

bool controller_reader_start(SDL_GameController *pad, controller_input_handler handler, void *context) {
  char *mapping = SDL_GameControllerMapping(pad);
  bool matches_mapping = mapping && strncmp(mapping, h700_mapping, sizeof(h700_mapping) - 1) == 0;
  SDL_free(mapping);
  if (!matches_mapping || !open_device())
    return false;
  if (pipe2(reader.stop_pipe, O_CLOEXEC) == 0) {
    reader.handler = handler;
    reader.context = context;
    memset(reader.axes, 0, sizeof(reader.axes));
    memset(reader.buttons, 0, sizeof(reader.buttons));
    reader.thread = SDL_CreateThread(controller_thread, "H700 controller", NULL);
    if (reader.thread)
      return true;
  }
  controller_reader_stop();
  return false;
}

void controller_reader_stop(void) {
  if (reader.stop_pipe[1] >= 0)
    close(reader.stop_pipe[1]);
  if (reader.thread)
    SDL_WaitThread(reader.thread, NULL);
  if (reader.stop_pipe[0] >= 0)
    close(reader.stop_pipe[0]);
  if (reader.fd >= 0)
    close(reader.fd);
  libevdev_free(reader.device);
  reader.device = NULL;
  reader.thread = NULL;
  reader.fd = reader.stop_pipe[0] = reader.stop_pipe[1] = -1;
}

static bool matches_power_device(const struct libevdev *device) {
  const char *name = libevdev_get_name(device);
  return name && strcmp(name, "axp2202-pek") == 0 &&
         libevdev_has_event_code(device, EV_KEY, KEY_POWER);
}

bool h700_power_button_open(struct h700_power_button *button) {
  *button = (struct h700_power_button){.device = open_matching_device(matches_power_device)};
  return button->device != NULL;
}

void h700_power_button_close(struct h700_power_button *button) {
  if (button->device) {
    close(libevdev_get_fd(button->device));
    libevdev_free(button->device);
  }
  *button = (struct h700_power_button){0};
}

static bool power_button_event(struct h700_power_button *button, const struct input_event *event) {
  if (event->type != EV_KEY || event->code != KEY_POWER)
    return false;

  int64_t time_us = (int64_t)event->time.tv_sec * 1000000 + event->time.tv_usec;
  if (event->value == 1 && !button->pressed) {
    button->pressed = true;
    button->down_us = time_us;
  } else if (event->value == 0 && button->pressed) {
    button->pressed = false;
    // NextUI uses a one-second threshold for a long power press.
    return time_us >= button->down_us && time_us - button->down_us < 1000000;
  }
  return false;
}

bool h700_power_button_poll(struct h700_power_button *button) {
  if (!button->device)
    return false;

  struct input_event event;
  for (int count = 0; count < 64; ++count) {
    int status = libevdev_next_event(button->device, LIBEVDEV_READ_FLAG_NORMAL, &event);
    if (status == LIBEVDEV_READ_STATUS_SYNC) {
      // An incomplete gesture cannot trigger sleep.
      button->pressed = false;
      do {
        status = libevdev_next_event(button->device, LIBEVDEV_READ_FLAG_SYNC, &event);
      } while (status >= 0 || status == -EINTR);
      if (status == -EAGAIN)
        continue;
    } else if (status == LIBEVDEV_READ_STATUS_SUCCESS) {
      if (power_button_event(button, &event))
        return true;
      continue;
    }
    if (status == -EINTR)
      continue;
    if (status != -EAGAIN)
      h700_power_button_close(button);
    break;
  }
  return false;
}
