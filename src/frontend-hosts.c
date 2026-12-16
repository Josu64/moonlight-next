#define _GNU_SOURCE
#include "frontend-hosts.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <unistd.h>

static const char *const off_on[] = {"Off", "On"};
static const char *const decoders[] = {"Auto (Cedar)", "FFmpeg"};
static const char *const resolutions[] = {
    [RESOLUTION_NATIVE] = "1x Native",
    [RESOLUTION_THREE_QUARTERS] = "0.75x Native",
    [RESOLUTION_HALF] = "0.5x Native",
    [RESOLUTION_720X480] = "720 × 480 (3:2)",
    [RESOLUTION_640X480] = "640 × 480 (4:3)",
    [RESOLUTION_768X432] = "768 × 432 (16:9)",
    [RESOLUTION_1280X720] = "1280 × 720 (16:9)",
};

struct stream_size stream_resolution_size(enum stream_resolution preset, int width, int height)
{
    int quarters;
    switch (preset) {
    case RESOLUTION_720X480: return (struct stream_size){720, 480};
    case RESOLUTION_640X480: return (struct stream_size){640, 480};
    case RESOLUTION_768X432: return (struct stream_size){768, 432};
    case RESOLUTION_1280X720: return (struct stream_size){1280, 720};
    case RESOLUTION_NATIVE: quarters = 4; break;
    case RESOLUTION_THREE_QUARTERS: quarters = 3; break;
    case RESOLUTION_HALF: quarters = 2; break;
    default: return (struct stream_size){0, 0};
    }
    // Round down to even dimensions for 4:2:0 video.
    return (struct stream_size){width * quarters / 8 * 2, height * quarters / 8 * 2};
}

static const char *const frame_rates[] = {
    [FRAME_RATE_AUTO] = "Auto",
    [FRAME_RATE_60] = "60 FPS",
    [FRAME_RATE_50] = "50 FPS",
    [FRAME_RATE_30] = "30 FPS",
    [FRAME_RATE_24] = "24 FPS",
};

int stream_fps(enum stream_frame_rate preset, int refresh_hz)
{
    switch (preset) {
    case FRAME_RATE_AUTO: return refresh_hz >= 24 && refresh_hz <= 60 ? refresh_hz : 60;
    case FRAME_RATE_50: return 50;
    case FRAME_RATE_30: return 30;
    case FRAME_RATE_24: return 24;
    case FRAME_RATE_60: return 60;
    }
    return 60;
}

static const char *const scaling_modes[] = {
    [SCALING_STRETCH] = "Stretch",
    [SCALING_FIT_WIDTH] = "Fit Width",
    [SCALING_FIT_HEIGHT] = "Fit Height",
};
static const char *const audio_periods[] = {
    [AUDIO_PERIOD_STANDARD] = "4096 samples",
    [AUDIO_PERIOD_LOW_LATENCY] = "1024 samples (Low latency)",
};
static const char *const controller_layouts[] = {
    [CONTROLLER_LAYOUT_XBOX] = "ABXY",
    [CONTROLLER_LAYOUT_NINTENDO] = "BAYX",
};
static const char *const session_on_sleep_choices[] = {
    [SESSION_ON_SLEEP_RESUME] = "Resume",
    [SESSION_ON_SLEEP_END] = "End",
};

const struct stream_setting_definition stream_setting_definitions[STREAM_SETTING_COUNT] = {
    [STREAM_BITRATE] = { .key = "bitrate", .label = "Bitrate preset",
                         .default_value = DEFAULT_BITRATE_KBPS },
    [STREAM_RESOLUTION] = { .key = "resolution", .label = "Stream resolution",
                            .choices = resolutions, .choice_count = sizeof(resolutions) / sizeof(*resolutions),
                            .default_value = RESOLUTION_NATIVE },
    [STREAM_FRAME_RATE] = { .key = "fps", .label = "Stream frame rate",
                            .choices = frame_rates, .choice_count = sizeof(frame_rates) / sizeof(*frame_rates),
                            .default_value = FRAME_RATE_60 },
    [STREAM_SCALING] = { .key = "scaling", .label = "Scaling mode",
                         .choices = scaling_modes, .choice_count = sizeof(scaling_modes) / sizeof(*scaling_modes),
                         .default_value = SCALING_STRETCH },
    [STREAM_AUDIO_PERIOD] = { .key = "audio_period", .label = "Audio period",
                              .choices = audio_periods, .choice_count = 2,
                              .default_value = AUDIO_PERIOD_STANDARD },
    [STREAM_VSYNC] = { .key = "vsync", .label = "VSync", .choices = off_on, .choice_count = 2 },
    [STREAM_DECODER] = { .key = "decoder", .label = "Decoder", .choices = decoders, .choice_count = 2 },
    [STREAM_NV12_UPLOAD] = { .key = "nv12", .label = "NV12 (Cedar)", .choices = off_on, .choice_count = 2 },
    [STREAM_INPUT_BEFORE_RENDER] = { .key = "input_before_render", .label = "Input before render",
                                     .choices = off_on, .choice_count = 2 },
    [STREAM_DEDICATED_READER] = { .key = "dedicated_reader", .label = "Dedicated controller reader",
                                  .choices = off_on, .choice_count = 2 },
    [STREAM_CONTROLLER_LAYOUT] = { .key = "controller_layout", .label = "Controller layout",
                                   .choices = controller_layouts, .choice_count = 2,
                                   .default_value = CONTROLLER_LAYOUT_XBOX, .global_only = true },
    [STREAM_SESSION_ON_SLEEP] = { .key = "session_on_sleep", .label = "Session on sleep",
                                  .choices = session_on_sleep_choices, .choice_count = 2,
                                  .default_value = SESSION_ON_SLEEP_RESUME },
};

static const char global_settings_row[] = "@settings-v1";
static const char pc_settings_column[] = "overrides-v1";

struct stream_settings resolve_stream_settings(const struct stream_settings *defaults,
                                               const struct stream_settings *overrides)
{
    struct stream_settings settings = {0};
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i) {
        const struct stream_setting_definition *definition = &stream_setting_definitions[i];
        if (overrides && overrides->is_set[i] && !definition->global_only)
            settings.values[i] = overrides->values[i];
        else if (defaults->is_set[i])
            settings.values[i] = defaults->values[i];
        else
            settings.values[i] = definition->default_value;
        settings.is_set[i] = true;
    }
    return settings;
}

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
    host->settings = (struct stream_settings){0};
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

bool host_label_is_placeholder(const struct moonlight_host *host)
{
    // Legacy installs could supply "Windows PC". Long address fallbacks are truncated.
    return !host->label[0] || strcasecmp(host->label, "Windows PC") == 0 ||
           strncasecmp(host->label, host->address, sizeof(host->label) - 1) == 0;
}

static bool upgrade_host_label(struct moonlight_host *saved, const struct moonlight_host *discovered)
{
    if (!host_label_is_placeholder(saved) || host_label_is_placeholder(discovered))
        return false;
    strcpy(saved->label, discovered->label);
    return true;
}

static bool merge_host_labels(struct host_list *list, const struct host_list *discovered)
{
    bool changed = false;
    for (int i = 0; i < list->count; ++i) {
        struct moonlight_host *saved = &list->entries[i];
        if (!host_label_is_placeholder(saved))
            continue;
        int index = find_host(discovered, saved);
        if (index >= 0 && upgrade_host_label(saved, &discovered->entries[index]))
            changed = true;
    }
    return changed;
}

static int add_host_entry(struct host_list *list, const struct moonlight_host *host, bool *changed)
{
    int index = find_host(list, host);
    if (index >= 0) {
        if (changed)
            *changed = upgrade_host_label(&list->entries[index], host);
        return index;
    }
    if (list->count == HOST_LIMIT)
        return -1;
    index = list->count++;
    list->entries[index] = *host;
    if (changed)
        *changed = true;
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

static bool valid_setting(int setting, unsigned int value)
{
    if (setting == STREAM_BITRATE)
        return value >= MIN_BITRATE_KBPS && value <= MAX_BITRATE_KBPS;
    return value < stream_setting_definitions[setting].choice_count;
}

static int setting_for_key(const char *key)
{
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i)
        if (strcmp(key, stream_setting_definitions[i].key) == 0)
            return i;
    return -1;
}

static bool read_settings(char *fields, struct stream_settings *settings)
{
    while (fields) {
        char *key = strsep(&fields, "\t");
        char *text = strchr(key, '=');
        if (!text)
            return false;
        *text++ = '\0';
        int setting = setting_for_key(key);
        unsigned int value;
        if (setting < 0 || settings->is_set[setting] ||
            !parse_number(text, 0, 65535, &value) || !valid_setting(setting, value))
            return false;
        settings->is_set[setting] = true;
        settings->values[setting] = value;
    }
    return true;
}

static bool read_host_entry(char *address, char *fields, struct host_list *list)
{
    if (!fields)
        return false;
    char *port_text = strsep(&fields, "\t");
    if (!fields)
        return false;
    char *label = strsep(&fields, "\t");
    const char *format = strsep(&fields, "\t");
    unsigned int port;
    struct moonlight_host host = {0};
    if (!parse_number(port_text, 1, 65535, &port) || !make_host(&host, address, port, label))
        return false;

    if (format) {
        unsigned int legacy_bitrate;
        // Legacy rows start with a concrete bitrate. Import the PC with no overrides.
        if (strcmp(format, pc_settings_column) == 0) {
            if (!read_settings(fields, &host.settings))
                return false;
        } else if (!parse_bitrate(format, &legacy_bitrate)) {
            return false;
        }
    }
    return add_host_entry(list, &host, NULL) >= 0;
}

int read_host_entries(FILE *input, struct host_list *list)
{
    struct host_list result = {0};
    bool read_defaults = false;
    char *line = NULL;
    size_t capacity = 0;
    int status = 0;
    for (ssize_t length; (length = getline(&line, &capacity, input)) >= 0;) {
        if (length == 0 || line[length - 1] != '\n' || memchr(line, '\0', length)) {
            status = -1;
            break;
        }
        line[length - 1] = '\0';
        char *fields = line;
        char *address = strsep(&fields, "\t");
        if (strcmp(address, global_settings_row) == 0) {
            if (read_defaults || !read_settings(fields, &result.defaults)) {
                status = -1;
                break;
            }
            read_defaults = true;
        } else if (!read_host_entry(address, fields, &result)) {
            status = -1;
            break;
        }
    }
    if (!feof(input) || ferror(input))
        status = -1;
    free(line);
    if (status == 0)
        *list = result;
    return status;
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

static bool write_settings(FILE *output, const struct stream_settings *settings)
{
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i)
        if (settings->is_set[i] && fprintf(output, "\t%s=%u", stream_setting_definitions[i].key,
                                           settings->values[i]) < 0)
            return false;
    return fputc('\n', output) != EOF;
}

static bool write_host_entries(FILE *output, const struct host_list *list)
{
    if (fputs(global_settings_row, output) == EOF || !write_settings(output, &list->defaults))
        return false;
    for (int i = 0; i < list->count; ++i) {
        const struct moonlight_host *host = &list->entries[i];
        if (fprintf(output, "%s\t%u\t%s\t%s", host->address, host->port, host->label,
                    pc_settings_column) < 0 || !write_settings(output, &host->settings))
            return false;
    }
    return true;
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
            bool written = write_host_entries(output, list) && fflush(output) == 0 && fsync(fd) == 0;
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

static int update_host_list(struct host_list *list, const struct moonlight_host *host,
                            const struct stream_settings *settings, unsigned int edited_fields,
                            bool *changed)
{
    if (!settings)
        return add_host_entry(list, host, changed);
    int index = host ? find_host(list, host) : 0;
    if (index < 0)
        return index;

    struct stream_settings *saved = host ? &list->entries[index].settings : &list->defaults;
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i) {
        if (edited_fields & (1u << i)) {
            saved->is_set[i] = settings->is_set[i];
            saved->values[i] = settings->values[i];
        }
    }
    *changed = true;
    return index;
}

static int lock_host_list(const char *path, struct host_list *current)
{
    char *lock_path;
    if (asprintf(&lock_path, "%s.lock", path) < 0)
        return -1;
    int lock_fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    free(lock_path);
    if (lock_fd < 0)
        return -1;

    if (flock(lock_fd, LOCK_EX) < 0 || load_host_list(path, current) < 0) {
        close(lock_fd);
        return -1;
    }
    return lock_fd;
}

static int persist_host_list(const char *path, struct host_list *list,
                             const struct moonlight_host *host, const struct stream_settings *settings,
                             unsigned int edited_fields)
{
    bool changed = false;
    if (!path)
        return update_host_list(list, host, settings, edited_fields, &changed);

    struct host_list current = *list;
    int lock_fd = lock_host_list(path, &current);
    if (lock_fd < 0)
        return -1;
    int index = update_host_list(&current, host, settings, edited_fields, &changed);
    if (index >= 0 && changed && write_host_list(path, &current) < 0)
        index = -1;
    if (index >= 0)
        *list = current;
    close(lock_fd);
    return index;
}

int refresh_host_labels(const char *path, struct host_list *list, const struct host_list *discovered)
{
    if (discovered->count == 0)
        return 0;

    struct host_list current = {0};
    int lock_fd = lock_host_list(path, &current);
    if (lock_fd < 0)
        return -1;
    int result = 0;
    if (merge_host_labels(&current, discovered))
        result = write_host_list(path, &current);
    if (result == 0) {
        // Keep the open menu's rows and indices stable.
        result = merge_host_labels(list, &current);
    }
    close(lock_fd);
    return result;
}

int save_host(const char *path, struct host_list *list, const struct moonlight_host *host)
{
    return persist_host_list(path, list, host, NULL, 0);
}

int save_stream_settings(const char *path, struct host_list *list,
                         const struct moonlight_host *host, const struct stream_settings *settings,
                         unsigned int edited_fields)
{
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i)
        if ((edited_fields & (1u << i)) && settings->is_set[i] &&
            (!valid_setting(i, settings->values[i]) || (host && stream_setting_definitions[i].global_only)))
            return -1;
    return persist_host_list(path, list, host, settings, edited_fields);
}
