/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "cedar-client.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cedar.h"
#include "cedar_sync.h"

enum { FRAME_US = 16667, PARSER_WAIT_NS = 8000000, DECODE_ATTEMPTS = 16 };

struct cedar_client {
  struct cedar_decoder *decoder;
  AVFrame *frame;
  int64_t next_pts;
  size_t pps_size;
  unsigned char pps[256];
};

static uint64_t monotonic_ns(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

struct cedar_client *cedar_client_open(int width, int height, int fps, bool nv12_upload) {
  if (width != 720 || height != 480 || fps != 60) {
    fprintf(stderr, "Cedar is enabled for the verified 720x480 60 FPS mode.\n");
    return NULL;
  }

  struct cedar_client *client = calloc(1, sizeof(*client));
  if (!client)
    return NULL;

  const struct cedar_config config = {
    .codec = CEDAR_CODEC_H264,
    .width = width,
    .height = height,
    .fps = fps,
    .pixel_format = CEDAR_PIXEL_NV12,
    .display_hold = 3,
    .smooth = 0,
    .low_delay = 1,
  };
  char error[256];
  client->decoder = cedar_open(&config, error, sizeof(error));
  if (!client->decoder) {
    fprintf(stderr, "Cedar initialization: %s\n", error);
    cedar_client_close(client);
    return NULL;
  }

  client->frame = av_frame_alloc();
  if (client->frame) {
    client->frame->format = nv12_upload ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P;
    client->frame->width = width;
    client->frame->height = height;
    /* At 720 pixels, 16-byte alignment keeps both NV12 pitches tight for GLES2. */
    if (av_frame_get_buffer(client->frame, nv12_upload ? 16 : 32) == 0)
      return client;
  }

  fprintf(stderr, "Cedar could not allocate the SDL upload frame.\n");
  cedar_client_close(client);
  return NULL;
}

void cedar_client_close(struct cedar_client *client) {
  if (client) {
    cedar_close(client->decoder);
    av_frame_free(&client->frame);
    free(client);
  }
}

static bool update_pps(struct cedar_client *client, PDECODE_UNIT unit) {
  for (PLENTRY entry = unit->bufferList; entry != NULL; entry = entry->next) {
    if (entry->bufferType != BUFFER_TYPE_PPS)
      continue;

    const unsigned char *data = (const unsigned char *)entry->data;
    if (entry->length < 4 || (size_t)entry->length > sizeof(client->pps) ||
        data[0] != 0 || data[1] != 0)
      return false;
    int prefix = data[2] == 1 ? 3 : 4;
    if (entry->length <= prefix || data[prefix - 1] != 1 ||
        (prefix == 4 && data[2] != 0) || (data[prefix] & 31) != 8)
      return false;

    client->pps_size = (size_t)entry->length;
    memcpy(client->pps, data, client->pps_size);
  }
  return client->pps_size != 0;
}

/* Copy into a refcounted SDL upload frame before returning Cedar's buffer. */
static bool copy_picture(AVFrame *frame, const CedarVideoPicture *picture, int64_t pts) {
  const int width = frame->width;
  const int height = frame->height;
  const int stride = picture->nLineStride;
  if (picture->nPts != pts || picture->ePixelFormat != CEDAR_PIXEL_NV12 ||
      picture->bFrameErrorFlag || picture->b10BitPicFlag || picture->bEnableAfbcFlag ||
      picture->nLbcSize || !picture->pData0 || !picture->pData1 ||
      picture->nWidth != width || picture->nHeight != height || stride < width ||
      picture->nLeftOffset != 0 || picture->nTopOffset != 0 ||
      picture->nRightOffset != width || picture->nBottomOffset != height ||
      av_frame_make_writable(frame) < 0)
    return false;

  for (int row = 0; row < height; ++row)
    memcpy(frame->data[0] + (size_t)row * frame->linesize[0],
           picture->pData0 + (size_t)row * stride, width);

  if (frame->format == AV_PIX_FMT_NV12) {
    for (int row = 0; row < height / 2; ++row)
      memcpy(frame->data[1] + (size_t)row * frame->linesize[1],
             picture->pData1 + (size_t)row * stride, width);
    return true;
  }

  for (int row = 0; row < height / 2; ++row) {
    const unsigned char *uv = (const unsigned char *)picture->pData1 + (size_t)row * stride;
    unsigned char *u = frame->data[1] + (size_t)row * frame->linesize[1];
    unsigned char *v = frame->data[2] + (size_t)row * frame->linesize[2];
    for (int col = 0; col < width / 2; ++col) {
      u[col] = uv[2 * col];
      v[col] = uv[2 * col + 1];
    }
  }
  return true;
}

const AVFrame *cedar_client_submit(struct cedar_client *client,
                                  const void *data, size_t size, PDECODE_UNIT unit) {
  if (!update_pps(client, unit)) {
    fprintf(stderr, "Cedar received a frame without a usable H.264 PPS.\n");
    return NULL;
  }

  /* The verified H.264 parser closes this picture when it sees its trailing PPS. */
  const struct cedar_segment segments[] = {{data, size}, {client->pps, client->pps_size}};
  unsigned sequence = cedar_sync_seq();
  uint64_t deadline = monotonic_ns() + PARSER_WAIT_NS;
  int64_t pts = client->next_pts;
  if (cedar_submit(client->decoder, segments, 2, pts) != 0) {
    fprintf(stderr, "Cedar rejected the compressed picture.\n");
    return NULL;
  }

  cedar_sync_wait(sequence, deadline);
  for (int attempt = 0; attempt < DECODE_ATTEMPTS; ++attempt) {
    sequence = cedar_sync_seq();
    int result = cedar_decode(client->decoder);
    if (result == CEDAR_RESULT_FRAME_DECODED || result == CEDAR_RESULT_KEYFRAME_DECODED) {
      CedarVideoPicture *picture = cedar_request_picture(client->decoder);
      if (!picture) {
        fprintf(stderr, "Cedar held the decoded picture.\n");
        return NULL;
      }
      bool copied = copy_picture(client->frame, picture, pts);
      int returned = cedar_return_picture(client->decoder, picture);
      if (!copied || returned != 0) {
        fprintf(stderr, "Cedar picture validation or buffer return failed.\n");
        return NULL;
      }
      client->next_pts += FRAME_US;
      return client->frame;
    }
    if (result == CEDAR_RESULT_NO_BITSTREAM && cedar_sync_wait(sequence, deadline))
      continue;
    if (result != CEDAR_RESULT_OK && result != CEDAR_RESULT_CONTINUE)
      break;
  }

  fprintf(stderr, "Cedar did not deliver the current H.264 picture.\n");
  return NULL;
}
