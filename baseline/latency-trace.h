/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MOONLIGHT_NEXTUI_LATENCY_TRACE_H
#define MOONLIGHT_NEXTUI_LATENCY_TRACE_H

#include <stdbool.h>
#include <stdint.h>
#include <Limelight.h>
#include <libavutil/frame.h>

struct latency_frame {
  unsigned trial;
  uint32_t sequence;
  uint64_t receive_us, enqueue_us, decode_us, ready_us;
  uint16_t host_tenths_ms;
};

enum latency_loop_stage {
  LATENCY_EVENT_WAIT,
  LATENCY_TEXTURE_UPLOAD,
  LATENCY_RENDER_COPY,
  LATENCY_RENDER_PRESENT,
};

void latency_trace_init(void);
void latency_trace_close(void);
bool latency_trace_enabled(void);
uint64_t latency_trace_now(void);
void latency_trace_input(uint64_t dispatch_us, uint64_t submit_us, unsigned sdl_button,
                         int32_t sdl_instance, uint32_t sdl_ticks, int status);
void latency_trace_reader_input(uint64_t kernel_us, unsigned code, uint64_t dispatch_us,
                                uint64_t submit_us, unsigned sdl_button, int32_t sdl_instance, int status);
void latency_trace_loop(enum latency_loop_stage stage, uint64_t begin_us, uint64_t end_us);
void latency_trace_decode(struct latency_frame *trace, const DECODE_UNIT *unit);
void latency_trace_picture(struct latency_frame *trace, const AVFrame *frame);
void latency_trace_present(const struct latency_frame *trace, uint64_t render_us,
                           uint64_t upload_us, uint64_t submit_us);

#endif
