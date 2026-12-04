/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include "latency-trace.h"

#include <fcntl.h>
#include <glob.h>
#include <inttypes.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <SDL.h>

/* Same clock and epoch used by the pinned Common C decode-unit timestamps. */
extern uint64_t PltGetMicroseconds(void);

static bool enabled;
static int input_fd = -1;
static unsigned last_trial;
static unsigned last_presented_trial;

struct watched_button {
  uint64_t time_us;
  int32_t instance;
  uint32_t ticks;
  unsigned button;
};

struct loop_span {
  uint64_t begin_us, end_us;
  enum latency_loop_stage stage;
};

static SDL_mutex *watch_lock;
static struct watched_button watched[512];
static struct loop_span *spans;
enum { LOOP_CAPACITY = 65536 };
static unsigned watched_count, watched_lost, span_count, spans_lost;

uint64_t latency_trace_now(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (uint64_t)time.tv_sec * 1000000 + time.tv_nsec / 1000;
}

bool latency_trace_enabled(void) {
  return enabled;
}

static bool handheld_button_device(const char *name) {
  return name && strcmp(name, "ANBERNIC-keys") == 0;
}

static int SDLCALL watch_button(void *unused, SDL_Event *event) {
  (void)unused;
  if (event->type != SDL_CONTROLLERBUTTONDOWN)
    return 1;

  struct watched_button button = {
    .time_us = latency_trace_now(),
    .instance = event->cbutton.which,
    .ticks = event->cbutton.timestamp,
    .button = event->cbutton.button,
  };
  SDL_LockMutex(watch_lock);
  if (watched_count < SDL_arraysize(watched))
    watched[watched_count++] = button;
  else
    ++watched_lost;
  SDL_UnlockMutex(watch_lock);
  return 1;
}

void latency_trace_init(void) {
  const char *setting = getenv("MOONLIGHT_TEST_TRACE");
  enabled = setting && strcmp(setting, "1") == 0;
  last_trial = 0;
  last_presented_trial = 0;
  if (!enabled)
    return;

  watched_count = watched_lost = span_count = spans_lost = 0;
  spans = calloc(LOOP_CAPACITY, sizeof(*spans));
  watch_lock = SDL_CreateMutex();
  if (watch_lock)
    SDL_AddEventWatch(watch_button, NULL);

  glob_t paths = {0};
  if (glob("/dev/input/event*", 0, NULL, &paths) == 0) {
    for (size_t i = 0; i < paths.gl_pathc; ++i) {
      int fd = open(paths.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      char name[128] = {0};
      int clock = CLOCK_MONOTONIC;
      if (fd < 0)
        continue;
      if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && handheld_button_device(name) &&
          ioctl(fd, EVIOCSCLOCKID, &clock) == 0) {
        input_fd = fd;
        break;
      }
      close(fd);
    }
  }
  globfree(&paths);
  printf("Latency trace: evdev_clock=%s sdl_watch=%u sdl_spans=%u\n",
         input_fd >= 0 ? "monotonic" : "unavailable", (unsigned)(watch_lock != NULL),
         (unsigned)(spans != NULL));
}

void latency_trace_close(void) {
  if (watch_lock) {
    SDL_DelEventWatch(watch_button, NULL);
    SDL_DestroyMutex(watch_lock);
    watch_lock = NULL;
    for (unsigned i = 0; i < watched_count; ++i) {
      const struct watched_button *button = &watched[i];
      printf("Latency SDL button: watch_us=%" PRIu64 " instance=%" PRId32
             " ticks=%" PRIu32 " button=%u\n",
             button->time_us, button->instance, button->ticks, button->button);
    }
  }
  if (spans) {
    static const char *const names[] = {"wait", "upload", "copy", "present"};
    for (unsigned i = 0; i < span_count; ++i) {
      const struct loop_span *span = &spans[i];
      printf("Latency SDL loop: stage=%s begin_us=%" PRIu64 " end_us=%" PRIu64 "\n",
             names[span->stage], span->begin_us, span->end_us);
    }
    free(spans);
    spans = NULL;
  }
  if (enabled)
    printf("Latency SDL summary: watched=%u lost_buttons=%u spans=%u lost_spans=%u\n",
           watched_count, watched_lost, span_count, spans_lost);
  if (input_fd >= 0)
    close(input_fd);
  input_fd = -1;
  enabled = false;
}

void latency_trace_loop(enum latency_loop_stage stage, uint64_t begin_us, uint64_t end_us) {
  if (!spans || !begin_us || end_us <= begin_us)
    return;
  if (span_count < LOOP_CAPACITY)
    spans[span_count++] = (struct loop_span){.begin_us = begin_us, .end_us = end_us, .stage = stage};
  else
    ++spans_lost;
}

static uint64_t kernel_press(uint64_t dispatch_us, unsigned *code) {
  struct input_event event;
  uint64_t press_us = 0;
  unsigned matches = 0;
  bool dropped = false;
  while (input_fd >= 0 && read(input_fd, &event, sizeof(event)) == sizeof(event)) {
    if (event.type == EV_SYN && event.code == SYN_DROPPED)
      dropped = true;
    if (event.type != EV_KEY || event.value != 1)
      continue;
    uint64_t timestamp = (uint64_t)event.time.tv_sec * 1000000 + event.time.tv_usec;
    if (timestamp <= dispatch_us && dispatch_us - timestamp <= 500000) {
      press_us = timestamp;
      *code = event.code;
      ++matches;
    }
  }
  if (matches == 1 && !dropped)
    return press_us;
  *code = 0;
  return 0;
}

static void log_input(uint64_t kernel_us, unsigned code, uint64_t dispatch_us, uint64_t submit_us,
                      unsigned sdl_button, int32_t sdl_instance, uint32_t sdl_ticks, int status) {
  printf("Latency input: kernel_us=%" PRIu64 " dispatch_us=%" PRIu64
         " input_us=%" PRIu64 " sdl_button=%u evdev_code=%u sdl_instance=%" PRId32
         " sdl_ticks=%" PRIu32 " status=%d\n",
         kernel_us, dispatch_us, submit_us, sdl_button, code, sdl_instance, sdl_ticks, status);
}

void latency_trace_input(uint64_t dispatch_us, uint64_t submit_us, unsigned sdl_button,
                         int32_t sdl_instance, uint32_t sdl_ticks, int status) {
  unsigned code = 0;
  uint64_t kernel_us = kernel_press(dispatch_us, &code);
  log_input(kernel_us, code, dispatch_us, submit_us, sdl_button, sdl_instance, sdl_ticks, status);
}

void latency_trace_reader_input(uint64_t kernel_us, unsigned code, uint64_t dispatch_us,
                                uint64_t submit_us, unsigned sdl_button, int32_t sdl_instance, int status) {
  log_input(kernel_us, code, dispatch_us, submit_us, sdl_button, sdl_instance, 0, status);
}

static uint64_t to_monotonic(uint64_t earlier, uint64_t common_now, uint64_t local_now) {
  if (!earlier || earlier > common_now || common_now - earlier > local_now)
    return 0;
  return local_now - (common_now - earlier);
}

void latency_trace_decode(struct latency_frame *trace, const DECODE_UNIT *unit) {
  trace->decode_us = latency_trace_now();
  uint64_t common_now = PltGetMicroseconds();
  uint64_t local_after = latency_trace_now();
  trace->sequence = (uint32_t)unit->frameNumber;
  trace->host_tenths_ms = unit->frameHostProcessingLatency;
  if (local_after - trace->decode_us <= 250) {
    uint64_t local_now = trace->decode_us + (local_after - trace->decode_us) / 2;
    trace->receive_us = to_monotonic(unit->receiveTimeUs, common_now, local_now);
    trace->enqueue_us = to_monotonic(unit->enqueueTimeUs, common_now, local_now);
  }
}

/* The fullscreen fixture scales its 16 x 2 marker to this grid at 720 x 480. */
static unsigned marker_id(const AVFrame *frame) {
  if (frame->width != 720 || frame->height != 480 || !frame->data[0] || frame->linesize[0] < 720)
    return 0;
  unsigned value = 0;
  for (int bit = 0; bit < 16; ++bit) {
    int column = 30 + 12 * bit;
    unsigned top = frame->data[0][86 * frame->linesize[0] + column];
    unsigned bottom = frame->data[0][98 * frame->linesize[0] + column];
    if (!((top >= 175 && bottom <= 75) || (top <= 75 && bottom >= 175)))
      return 0;
    value = (value << 1) | (top >= 175);
  }
  return (value >> 8) == 0xa6 ? value & 0xff : 0;
}

void latency_trace_picture(struct latency_frame *trace, const AVFrame *frame) {
  trace->ready_us = latency_trace_now();
  trace->trial = marker_id(frame);
  if (trace->trial && trace->trial != last_trial) {
    last_trial = trace->trial;
    printf("Latency match: trial=%u seq=%" PRIu32 " first_ready_us=%" PRIu64 "\n",
           trace->trial, trace->sequence, trace->ready_us);
  }
}

void latency_trace_present(const struct latency_frame *trace, uint64_t render_us,
                           uint64_t upload_us, uint64_t submit_us) {
  if (trace->trial == last_presented_trial)
    return;
  last_presented_trial = trace->trial;
  printf("Latency frame: trial=%u seq=%" PRIu32 " host_tenths_ms=%u receive_us=%" PRIu64
         " enqueue_us=%" PRIu64 " decode_us=%" PRIu64 " ready_us=%" PRIu64
         " render_us=%" PRIu64 " upload_us=%" PRIu64 " present_us=%" PRIu64 "\n",
         trace->trial, trace->sequence, (unsigned)trace->host_tenths_ms, trace->receive_us,
         trace->enqueue_us, trace->decode_us, trace->ready_us, render_us, upload_us, submit_us);
}
