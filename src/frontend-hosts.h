#ifndef MOONLIGHT_FRONTEND_HOSTS_H
#define MOONLIGHT_FRONTEND_HOSTS_H

#include <stdbool.h>
#include <stdio.h>

enum {
    HOST_LIMIT = 32, DEFAULT_HOST_PORT = 47989,
    MIN_BITRATE_KBPS = 1000, DEFAULT_BITRATE_KBPS = 8000, MAX_BITRATE_KBPS = 30000
};

enum stream_setting {
    STREAM_BITRATE,
    STREAM_RESOLUTION,
    STREAM_FRAME_RATE,
    STREAM_SCALING,
    STREAM_AUDIO_PERIOD,
    STREAM_VSYNC,
    STREAM_DECODER,
    STREAM_NV12_UPLOAD,
    STREAM_INPUT_BEFORE_RENDER,
    STREAM_DEDICATED_READER,
    STREAM_CONTROLLER_LAYOUT,
    STREAM_SESSION_ON_SLEEP,
    STREAM_SETTING_COUNT
};

enum stream_resolution {
    RESOLUTION_720X480,
    RESOLUTION_640X480,
    RESOLUTION_768X432,
    RESOLUTION_1280X720,
    RESOLUTION_NATIVE,
    RESOLUTION_THREE_QUARTERS,
    RESOLUTION_HALF,
};

struct stream_size {
    int width, height;
};

struct stream_size stream_resolution_size(enum stream_resolution preset, int width, int height);

enum stream_frame_rate {
    FRAME_RATE_AUTO,
    FRAME_RATE_60,
    FRAME_RATE_50,
    FRAME_RATE_30,
    FRAME_RATE_24,
};

int stream_fps(enum stream_frame_rate preset, int refresh_hz);

enum stream_scaling {
    SCALING_STRETCH,
    SCALING_FIT_WIDTH,
    SCALING_FIT_HEIGHT,
};

enum stream_audio_period {
    AUDIO_PERIOD_STANDARD,
    AUDIO_PERIOD_LOW_LATENCY,
};

enum controller_layout {
    CONTROLLER_LAYOUT_XBOX,
    CONTROLLER_LAYOUT_NINTENDO
};

enum session_on_sleep {
    SESSION_ON_SLEEP_RESUME,
    SESSION_ON_SLEEP_END,
};

struct stream_setting_definition {
    const char *key;
    const char *label;
    const char *const *choices;
    unsigned int choice_count;
    unsigned int default_value;
    bool global_only;
};

extern const struct stream_setting_definition stream_setting_definitions[STREAM_SETTING_COUNT];

struct stream_settings {
    unsigned int values[STREAM_SETTING_COUNT];
    bool is_set[STREAM_SETTING_COUNT];
};

struct moonlight_host {
    char address[254];
    char label[128];
    unsigned int port;
    struct stream_settings settings;
};

struct host_list {
    struct moonlight_host entries[HOST_LIMIT];
    int count;
    struct stream_settings defaults;
};

bool make_host(struct moonlight_host *host, const char *address,
               unsigned int port, const char *label);
int find_host(const struct host_list *list, const struct moonlight_host *host);
int read_host_entries(FILE *input, struct host_list *list);
/* Returns 1 when the file does not exist. */
int load_host_list(const char *path, struct host_list *list);
bool host_label_is_placeholder(const struct moonlight_host *host);
/* Adds or selects the endpoint, upgrading a placeholder label when possible. */
int save_host(const char *path, struct host_list *list, const struct moonlight_host *host);
/* Returns 1 when labels in the open list changed, 0 on no change, or -1 on error. */
int refresh_host_labels(const char *path, struct host_list *list, const struct host_list *discovered);
/* A null host updates the global defaults. */
/* Bits in edited_fields select settings to update or clear. */
int save_stream_settings(const char *path, struct host_list *list,
                         const struct moonlight_host *host, const struct stream_settings *settings,
                         unsigned int edited_fields);
struct stream_settings resolve_stream_settings(const struct stream_settings *defaults,
                                               const struct stream_settings *overrides);
bool parse_bitrate(const char *text, unsigned int *bitrate);

#endif
