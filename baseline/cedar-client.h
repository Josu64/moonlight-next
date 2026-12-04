/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MOONLIGHT_NEXTUI_CEDAR_CLIENT_H
#define MOONLIGHT_NEXTUI_CEDAR_CLIENT_H

#include <stdbool.h>
#include <Limelight.h>
#include <libavutil/frame.h>

struct cedar_client;

struct cedar_client *cedar_client_open(int width, int height, int fps, bool nv12_upload);
void cedar_client_close(struct cedar_client *client);

/* Valid until the next submission. The caller may retain an AVFrame reference. */
const AVFrame *cedar_client_submit(struct cedar_client *client,
                                  const void *data, size_t size, PDECODE_UNIT unit);

#endif
