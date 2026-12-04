#ifndef MOONLIGHT_FRONTEND_HOSTS_H
#define MOONLIGHT_FRONTEND_HOSTS_H

#include <stdbool.h>
#include <stdio.h>

enum {
    HOST_LIMIT = 32, DEFAULT_HOST_PORT = 47989,
    MIN_BITRATE_KBPS = 1000, DEFAULT_BITRATE_KBPS = 8000, MAX_BITRATE_KBPS = 30000
};

struct stream_settings {
    unsigned int bitrate_kbps;
    bool vsync;
    bool software_decoder;
    bool input_before_render;
    bool nv12_upload;
    bool dedicated_reader;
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
};

bool make_host(struct moonlight_host *host, const char *address,
               unsigned int port, const char *label);
int find_host(const struct host_list *list, const struct moonlight_host *host);
int read_host_entries(FILE *input, struct host_list *list);
/* Returns 1 when the file does not exist. */
int load_host_list(const char *path, struct host_list *list);
/* Adds or selects the endpoint and returns its index in the refreshed list. */
int save_host(const char *path, struct host_list *list, const struct moonlight_host *host);
int save_host_settings(const char *path, struct host_list *list, const struct moonlight_host *host);
bool parse_bitrate(const char *text, unsigned int *bitrate);

#endif
