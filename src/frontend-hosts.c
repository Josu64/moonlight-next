#define _GNU_SOURCE
#include "frontend-hosts.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <unistd.h>

bool make_host(struct moonlight_host *host, const char *address,
               unsigned int port, const char *label)
{
    static const char alphabet[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-";
    size_t length = strlen(address);
    if (length == 0 || length >= sizeof(host->address) ||
        address[0] == '-' || address[0] == '.' ||
        strspn(address, alphabet) != length || port == 0 || port > 65535)
        return false;

    if (!label || !label[0])
        label = address;
    size_t label_length = strlen(label);
    if (label_length >= sizeof(host->label)) {
        if (label != address)
            return false;
        label_length = sizeof(host->label) - 1;
    }
    for (size_t i = 0; i < label_length; ++i) {
        unsigned char byte = label[i];
        if (byte < 32 || byte == 127)
            return false;
    }

    memcpy(host->address, address, length + 1);
    memcpy(host->label, label, label_length);
    host->label[label_length] = '\0';
    host->port = port;
    host->settings = (struct stream_settings){.bitrate_kbps = DEFAULT_BITRATE_KBPS};
    return true;
}

int find_host(const struct host_list *list, const struct moonlight_host *host)
{
    for (int i = 0; i < list->count; ++i) {
        const struct moonlight_host *entry = &list->entries[i];
        if (entry->port == host->port && strcasecmp(entry->address, host->address) == 0)
            return i;
    }
    return -1;
}

static int add_host_entry(struct host_list *list, const struct moonlight_host *host)
{
    int index = find_host(list, host);
    if (index >= 0)
        return index;
    if (list->count == HOST_LIMIT)
        return -1;
    index = list->count++;
    list->entries[index] = *host;
    return index;
}

static bool parse_number(const char *text, unsigned int min, unsigned int max,
                         unsigned int *value)
{
    size_t length = strlen(text);
    if (length == 0 || length > 5 || strspn(text, "0123456789") != length)
        return false;
    unsigned long number = strtoul(text, NULL, 10);
    if (number < min || number > max)
        return false;
    *value = (unsigned int)number;
    return true;
}

bool parse_bitrate(const char *text, unsigned int *bitrate)
{
    return parse_number(text, MIN_BITRATE_KBPS, MAX_BITRATE_KBPS, bitrate);
}

static bool read_settings(char *fields, struct stream_settings *settings)
{
    const char *bitrate = strsep(&fields, "\t");
    const char *vsync = strsep(&fields, "\t");
    const char *decoder = strsep(&fields, "\t");
    const char *input_before_render = strsep(&fields, "\t");
    const char *nv12_upload = strsep(&fields, "\t");
    const char *dedicated_reader = strsep(&fields, "\t");
    unsigned int vsync_value, decoder_value;
    unsigned int input_before_render_value = 0;
    unsigned int nv12_value = 0;
    unsigned int dedicated_reader_value = 0;
    if (!vsync || !decoder || fields ||
        !parse_bitrate(bitrate, &settings->bitrate_kbps) ||
        !parse_number(vsync, 0, 1, &vsync_value) ||
        !parse_number(decoder, 0, 1, &decoder_value) ||
        (input_before_render &&
         !parse_number(input_before_render, 0, 1, &input_before_render_value)) ||
        (nv12_upload && !parse_number(nv12_upload, 0, 1, &nv12_value)) ||
        (dedicated_reader && !parse_number(dedicated_reader, 0, 1, &dedicated_reader_value)))
        return false;
    settings->vsync = vsync_value != 0;
    settings->software_decoder = decoder_value != 0;
    settings->input_before_render = input_before_render_value != 0;
    settings->nv12_upload = nv12_value != 0;
    settings->dedicated_reader = dedicated_reader_value != 0;
    return true;
}

int read_host_entries(FILE *input, struct host_list *list)
{
    struct host_list result = {0};
    char line[420];
    while (fgets(line, sizeof(line), input)) {
        char *newline = strchr(line, '\n');
        if (!newline)
            return -1;
        *newline = '\0';
        char *port_text = strchr(line, '\t');
        if (!port_text)
            return -1;
        *port_text++ = '\0';
        char *label = strchr(port_text, '\t');
        if (!label)
            return -1;
        *label++ = '\0';
        char *settings = strchr(label, '\t');
        if (settings)
            *settings++ = '\0';
        unsigned int port;
        if (!parse_number(port_text, 1, 65535, &port))
            return -1;
        struct moonlight_host host = {0};
        if (!make_host(&host, line, port, label) ||
            (settings && !read_settings(settings, &host.settings)) ||
            add_host_entry(&result, &host) < 0)
            return -1;
    }
    if (ferror(input))
        return -1;
    *list = result;
    return 0;
}

int load_host_list(const char *path, struct host_list *list)
{
    FILE *input = fopen(path, "r");
    if (!input)
        return errno == ENOENT ? 1 : -1;
    int result = read_host_entries(input, list);
    fclose(input);
    return result;
}

static int write_host_list(const char *path, const struct host_list *list)
{
    char *temporary;
    if (asprintf(&temporary, "%s.XXXXXX", path) < 0)
        return -1;
    int fd = mkstemp(temporary);
    int result = -1;
    if (fd >= 0) {
        FILE *output = fdopen(fd, "w");
        if (output) {
            bool written = true;
            for (int i = 0; i < list->count && written; ++i) {
                const struct moonlight_host *host = &list->entries[i];
                const char *input = "";
                const char *nv12 = "";
                if (host->settings.nv12_upload || host->settings.dedicated_reader)
                    nv12 = host->settings.nv12_upload ? "\t1" : "\t0";
                if (host->settings.input_before_render || nv12[0])
                    input = host->settings.input_before_render ? "\t1" : "\t0";
                written = fprintf(output, "%s\t%u\t%s\t%u\t%d\t%d%s%s%s\n",
                                  host->address, host->port, host->label,
                                  host->settings.bitrate_kbps, host->settings.vsync,
                                  host->settings.software_decoder,
                                  input, nv12, host->settings.dedicated_reader ? "\t1" : "") >= 0;
            }
            written = written && fflush(output) == 0 && fsync(fd) == 0;
            if (fclose(output) == 0 && written)
                result = rename(temporary, path);
        } else {
            close(fd);
        }
        if (result < 0)
            unlink(temporary);
    }
    free(temporary);
    return result;
}

static int persist_host(const char *path, struct host_list *list,
                        const struct moonlight_host *host, bool settings_only)
{
    if (!path) {
        if (!settings_only)
            return add_host_entry(list, host);
        int index = find_host(list, host);
        if (index >= 0)
            list->entries[index].settings = host->settings;
        return index;
    }

    char *lock_path;
    if (asprintf(&lock_path, "%s.lock", path) < 0)
        return -1;
    int lock_fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    free(lock_path);
    if (lock_fd < 0)
        return -1;

    int index = -1;
    if (flock(lock_fd, LOCK_EX) == 0) {
        struct host_list current = *list;
        if (load_host_list(path, &current) >= 0) {
            int previous_count = current.count;
            index = settings_only ? find_host(&current, host) : add_host_entry(&current, host);
            if (index >= 0 && settings_only)
                current.entries[index].settings = host->settings;
            if (index >= 0 && (settings_only || current.count != previous_count)) {
                if (write_host_list(path, &current) < 0)
                    index = -1;
            }
            if (index >= 0)
                *list = current;
        }
    }
    close(lock_fd);
    return index;
}

int save_host(const char *path, struct host_list *list, const struct moonlight_host *host)
{
    return persist_host(path, list, host, false);
}

int save_host_settings(const char *path, struct host_list *list, const struct moonlight_host *host)
{
    if (host->settings.bitrate_kbps < MIN_BITRATE_KBPS ||
        host->settings.bitrate_kbps > MAX_BITRATE_KBPS)
        return -1;
    return persist_host(path, list, host, true);
}
