#define AP_IMPLEMENTATION
#include "apostrophe.h"
#define AP_WIDGETS_IMPLEMENTATION
#include "apostrophe_widgets.h"

#include "frontend-hosts.h"
#include "mouse-controls.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

enum {
    APP_LIMIT = 128, HOST_UNPAIRED = 3,
    SESSION_END_FAILED = 20, SESSION_LID_CLOSED = 21, SESSION_LID_END_FAILED = 22,
    SESSION_CONNECTION_ENDED = 23, SESSION_POWER_SLEEP = 24, SESSION_POWER_END_FAILED = 25,
    SESSION_NOT_RESUMABLE = 26
};

struct app_catalog {
    struct moonlight_host *host;
    char *titles[APP_LIMIT];
    int count;
};

static const char engine[] = "./engine.sh";
static const char connecting_to_pc[] = "Connecting to PC";
static const char reconnecting_to_pc[] = "Reconnecting to PC";

static bool connect_to_pc(struct app_catalog *catalog, const char *status);

static bool is_rg34xxsp(void)
{
    const char *device = getenv("DEVICE");
    return device && strcmp(device, "rg34xxsp") == 0;
}

static bool dedicated_reader_available(void)
{
    const char *experimental = getenv("MOONLIGHT_EXPERIMENTAL_CONTROLLER_READER");
    return is_rg34xxsp() || (experimental && strcmp(experimental, "1") == 0);
}

static bool dedicated_reader_enabled(const struct stream_settings *settings)
{
    return dedicated_reader_available() && settings->values[STREAM_DEDICATED_READER];
}

static int wait_for_child(pid_t child)
{
    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0 || !WIFEXITED(status))
        return -1;
    return WEXITSTATUS(status);
}

static int run_command(char *argv[])
{
    pid_t child;
    int error = posix_spawn(&child, argv[0], NULL, NULL, argv, environ);
    if (error) {
        fprintf(stderr, "Could not start %s: %s\n", argv[0], strerror(error));
        return -1;
    }
    return wait_for_child(child);
}

static int append_title(struct app_catalog *catalog, const char *title)
{
    for (int i = 0; i < catalog->count; ++i) {
        if (strcmp(catalog->titles[i], title) == 0)
            return 0;
    }
    if (catalog->count == APP_LIMIT)
        return -1;
    char *copy = strdup(title);
    if (!copy)
        return -1;
    catalog->titles[catalog->count++] = copy;
    return 0;
}

static void free_catalog(struct app_catalog *catalog)
{
    for (int i = 0; i < catalog->count; ++i)
        free(catalog->titles[i]);
    catalog->count = 0;
}

static int read_catalog(FILE *output, void *userdata)
{
    struct app_catalog *catalog = userdata;
    char *line = NULL;
    size_t capacity = 0;
    int result = 0;
    for (ssize_t length; (length = getline(&line, &capacity, output)) >= 0;) {
        if (length > 0 && line[length - 1] == '\n')
            line[--length] = '\0';
        if (length > 0 && line[length - 1] == '\r')
            line[--length] = '\0';
        size_t digits = strspn(line, "0123456789");
        if (digits > 0 && strncmp(line + digits, ". ", 2) == 0 && line[digits + 2]) {
            if (append_title(catalog, line + digits + 2) < 0) {
                result = -1;
                break;
            }
        }
    }
    if (ferror(output))
        result = -1;
    free(line);
    return result;
}

static int capture_engine(char *argv[], int output_fd,
                          int (*parse)(FILE *, void *), void *userdata)
{
    int descriptors[2];
    if (pipe(descriptors) != 0)
        return -1;

    posix_spawn_file_actions_t actions;
    int result = posix_spawn_file_actions_init(&actions);
    if (result != 0) {
        close(descriptors[0]);
        close(descriptors[1]);
        return -1;
    }

    pid_t child;
    result = posix_spawn_file_actions_addclose(&actions, descriptors[0]);
    if (!result && descriptors[1] != output_fd)
        result = posix_spawn_file_actions_adddup2(&actions, descriptors[1], output_fd);
    if (!result && descriptors[1] != output_fd)
        result = posix_spawn_file_actions_addclose(&actions, descriptors[1]);
    if (!result)
        result = posix_spawn(&child, engine, &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(descriptors[1]);
    if (result != 0) {
        close(descriptors[0]);
        fprintf(stderr, "Could not start the Moonlight engine: %s\n", strerror(result));
        return -1;
    }

    FILE *output = fdopen(descriptors[0], "r");
    if (output) {
        result = parse(output, userdata);
        fclose(output);
    } else {
        close(descriptors[0]);
        result = -1;
    }
    int status = wait_for_child(child);
    return result == 0 ? status : -1;
}

static int load_catalog(void *userdata)
{
    struct app_catalog *catalog = userdata;
    char port[6];
    snprintf(port, sizeof(port), "%u", catalog->host->port);
    char *argv[] = { (char *)engine, "list", catalog->host->address, port, NULL };
    int result = capture_engine(argv, STDOUT_FILENO, read_catalog, catalog);
    if (result != 0)
        free_catalog(catalog);
    return result;
}

static bool start_ui(ap_config *config)
{
    if (ap_init(config) == AP_OK)
        return true;
    fprintf(stderr, "Could not open Moonlight: %s\n", ap_get_error());
    return false;
}

static void show_message(const char *text)
{
    ap_footer_item footer = { .button = AP_BTN_A, .label = "OK", .is_confirm = true };
    ap_message_opts message = { .message = text, .footer = &footer, .footer_count = 1 };
    ap_confirm_result result;
    ap_confirmation(&message, &result);
}

static int request_host_status(const struct moonlight_host *host, char *deadline)
{
    char port[6];
    snprintf(port, sizeof(port), "%u", host->port);
    char *argv[] = { (char *)engine, "status", (char *)host->address, port, deadline, NULL };
    return run_command(argv);
}

static int quick_host_status(void *userdata)
{
    return request_host_status(userdata, "3");
}

static int read_playback_gain(FILE *output, void *userdata)
{
    char line[8], end;
    int value;
    if (!fgets(line, sizeof(line), output) ||
        sscanf(line, "%d%c", &value, &end) != 2 || end != '\n' || value < 0 || value > 63)
        return -1;
    *(int *)userdata = value;
    return 0;
}

static unsigned theme_rgb(SDL_Color color)
{
    return (unsigned)color.r << 16 | (unsigned)color.g << 8 | color.b;
}

static void export_stream_theme(void)
{
    const ap_theme *theme = ap_get_theme();
    char colors[56], font_size[12];
    snprintf(colors, sizeof(colors), "%06x %06x %06x %06x %06x %06x %06x",
             theme_rgb(theme->text), theme_rgb(theme->highlight),
             theme_rgb(theme->highlighted_text), theme_rgb(theme->background), theme_rgb(theme->accent),
             theme_rgb(theme->button_label), theme_rgb(theme->hint));
    snprintf(font_size, sizeof(font_size), "%d",
             ap_font_size_for_resolution(16 + ap_get_font_bump()));
    setenv("MOONLIGHT_OVERLAY_COLORS", colors, 1);
    setenv("MOONLIGHT_OVERLAY_FONT", theme->font_path, 1);
    setenv("MOONLIGHT_OVERLAY_FONT_SIZE", font_size, 1);
    setenv("MOONLIGHT_OVERLAY_CLOCK_24H", ap__read_nextui_setting_int("clock24h", 1) ? "1" : "0", 1);
}

static bool end_session_on_sleep(const struct moonlight_host *host)
{
    return host->settings.values[STREAM_SESSION_ON_SLEEP] == SESSION_ON_SLEEP_END;
}

static struct stream_size current_stream_size(enum stream_resolution preset)
{
    // Use the fullscreen output even if Apostrophe had to guess the UI size.
    int width, height;
    if (SDL_GetRendererOutputSize(ap_get_renderer(), &width, &height) != 0 || width <= 0 || height <= 0) {
        width = ap_get_screen_width();
        height = ap_get_screen_height();
    }
    return stream_resolution_size(preset, width, height);
}

static int current_stream_fps(enum stream_frame_rate preset)
{
    SDL_DisplayMode mode;
    int refresh = 0;
    if (preset == FRAME_RATE_AUTO && SDL_GetCurrentDisplayMode(0, &mode) == 0)
        refresh = mode.refresh_rate;
    return stream_fps(preset, refresh);
}

static int stream_app(struct moonlight_host *host, char *title, bool resume, struct stream_size size, int fps)
{
    char frame_rate[12];
    snprintf(frame_rate, sizeof(frame_rate), "%d", fps);
    char resolution[24];
    snprintf(resolution, sizeof(resolution), "%dx%d", size.width, size.height);
    static const char *const scaling_args[] = {
        [SCALING_STRETCH] = "stretch",
        [SCALING_FIT_WIDTH] = "fit-width",
        [SCALING_FIT_HEIGHT] = "fit-height",
    };
    char port[6], bitrate[6];
    int playback_gain = -1;
    if (is_rg34xxsp()) {
        char *read_gain[] = { (char *)engine, "playback-gain", NULL };
        if (capture_engine(read_gain, STDOUT_FILENO, read_playback_gain, &playback_gain) != 0)
            playback_gain = -1;
    }

    snprintf(port, sizeof(port), "%u", host->port);
    snprintf(bitrate, sizeof(bitrate), "%u", host->settings.values[STREAM_BITRATE]);
    const char *layout = host->settings.values[STREAM_CONTROLLER_LAYOUT] == CONTROLLER_LAYOUT_NINTENDO
                         ? "nintendo" : "xbox";
    const char *audio_period = host->settings.values[STREAM_AUDIO_PERIOD] == AUDIO_PERIOD_LOW_LATENCY
                                ? "1024" : "4096";
    char *argv[] = { (char *)engine, resume ? "resume" : "stream", host->address, port, title, bitrate,
                     host->settings.values[STREAM_VSYNC] ? "1" : "0",
                     host->settings.values[STREAM_DECODER] ? "ffmpeg" : "auto",
                     host->settings.values[STREAM_INPUT_BEFORE_RENDER] ? "1" : "0",
                     host->settings.values[STREAM_NV12_UPLOAD] ? "nv12" : "planar",
                     dedicated_reader_enabled(&host->settings) ? "1" : "0", (char *)layout,
                     resolution,
                     (char *)scaling_args[host->settings.values[STREAM_SCALING]],
                     (char *)audio_period, end_session_on_sleep(host) ? "1" : "0", frame_rate, NULL };
    int status = run_command(argv);
    fprintf(stderr, "Stream exited with status %d.\n", status);
    if (status == -1 && playback_gain >= 0) {
        char value[12];
        snprintf(value, sizeof(value), "%u", (unsigned)playback_gain);
        char *restore_gain[] = { (char *)engine, "restore-playback-gain", value, NULL };
        if (run_command(restore_gain) != 0)
            fprintf(stderr, "Could not restore playback gain after the stream ended unexpectedly.\n");
    }
    return status;
}

static bool lid_is_closed(void)
{
    const char *lid_path = getenv("MOONLIGHT_LID_STATE_PATH");
    FILE *sensor = lid_path ? fopen(lid_path, "r") : NULL;
    if (!sensor)
        return false;
    int state = fgetc(sensor);
    fclose(sensor);
    return state == '0';
}

static int suspend_handheld(void)
{
    const char *system = getenv("SYSTEM_PATH");
    char helper[PATH_MAX];
    if (!system)
        return -1;
    int length = snprintf(helper, sizeof(helper), "%s/bin/suspend", system);
    if (length < 0 || (size_t)length >= sizeof(helper))
        return -1;

    char *argv[] = {
        "/bin/sh", "-c", "export LD_LIBRARY_PATH=\"$MOONLIGHT_NEXTUI_LIBRARY_PATH\"; exec \"$1\"",
        "moonlight-suspend", helper, NULL
    };
    fprintf(stderr, "Stream released. Suspending with the NextUI helper.\n");
    int status = run_command(argv);
    fprintf(stderr, "NextUI suspend helper returned %d.\n", status);
    return status;
}

static int find_app(const struct app_catalog *catalog, const char *title)
{
    for (int i = 0; i < catalog->count; ++i) {
        if (strcmp(catalog->titles[i], title) == 0)
            return i;
    }
    return -1;
}

static int choose_app(ap_config *config, struct app_catalog *catalog, bool preview)
{
    ap_list_item items[APP_LIMIT] = {0};
    int selected = find_app(catalog, "Desktop");
    ap_status_bar_opts status = { .show_battery = true, .show_wifi = true };
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK" },
        { .button = AP_BTN_A, .label = "STREAM", .is_confirm = true },
    };
    ap_list_opts options = ap_list_default_opts("Apps", items, catalog->count);
    options.status_bar = &status;
    options.footer = footer;
    options.footer_count = SDL_arraysize(footer);
    bool resume = false;
    while (true) {
        if (!resume) {
            for (int i = 0; i < catalog->count; ++i)
                items[i].label = catalog->titles[i];
            options.item_count = catalog->count;
            options.initial_index = selected >= 0 ? selected : 0;
            ap_list_result choice;
            if (ap_list(&options, &choice) != AP_OK || choice.selected_index < 0 ||
                choice.selected_index >= catalog->count)
                return 0;
            selected = choice.selected_index;
            options.visible_start_index = choice.visible_start_index;
            if (preview)
                continue;
        }

        ap_process_opts checking = { .message = connecting_to_pc };
        const char *heading = reconnecting_to_pc;
        int result = 0;
        bool resume_after_wake = false;
        if (resume || ap_process_message(&checking, quick_host_status, catalog->host) == 0) {
            struct stream_size size = current_stream_size(catalog->host->settings.values[STREAM_RESOLUTION]);
            int fps = current_stream_fps(catalog->host->settings.values[STREAM_FRAME_RATE]);
            export_stream_theme();
            ap_quit();
            result = stream_app(catalog->host, catalog->titles[selected], resume, size, fps);
            bool lid_closed = result == SESSION_LID_CLOSED || result == SESSION_LID_END_FAILED;
            bool power_sleep = result == SESSION_POWER_SLEEP || result == SESSION_POWER_END_FAILED;
            bool suspend_requested = lid_closed || power_sleep;
            bool sleep_end_failed = result == SESSION_LID_END_FAILED || result == SESSION_POWER_END_FAILED;
            bool end_on_sleep = end_session_on_sleep(catalog->host);
            int sleep_status = (power_sleep || (lid_closed && lid_is_closed())) ? suspend_handheld() : 0;
            resume_after_wake = suspend_requested && sleep_status == 0 && !sleep_end_failed && !end_on_sleep;
            if (!start_ui(config))
                return -1;
            if (sleep_status != 0)
                show_message("Stream closed. The handheld couldn't suspend.");
            if (sleep_end_failed)
                show_message("The PC did not confirm that the session ended.");
            if (suspend_requested && end_on_sleep) {
                resume = false;
                continue;
            }

            if (result == SESSION_CONNECTION_ENDED || result < 0)
                heading = "Stream disconnected";
            else if (resume && result != 0 && !suspend_requested && result != SESSION_END_FAILED)
                heading = "Couldn't resume stream";
            else if (!suspend_requested && result != 0 && result != SESSION_END_FAILED)
                heading = "Couldn't start stream";
            else if (!suspend_requested)
                heading = "Checking PC";
        }

        struct app_catalog refreshed = { .host = catalog->host };
        if (!connect_to_pc(&refreshed, heading))
            return 0;
        int refreshed_index = find_app(&refreshed, catalog->titles[selected]);
        if (refreshed_index != selected)
            options.visible_start_index = 0;
        selected = refreshed_index >= 0 ? refreshed_index : find_app(&refreshed, "Desktop");
        free_catalog(catalog);
        *catalog = refreshed;
        resume = resume_after_wake && refreshed_index >= 0;

        if (result == SESSION_END_FAILED)
            show_message("The PC did not confirm that the session ended.");
        else if (result == SESSION_NOT_RESUMABLE || (resume_after_wake && !resume))
            show_message("The session is no longer available to resume.");
    }
}

static int read_discovery(FILE *output, void *userdata)
{
    return read_host_entries(output, userdata);
}

static int discover_hosts(void *userdata)
{
    char *argv[] = { (char *)engine, "discover", NULL };
    return capture_engine(argv, STDOUT_FILENO, read_discovery, userdata);
}

static int host_status(void *userdata)
{
    return request_host_status(userdata, NULL);
}

static bool pairing_pin(char pin[5])
{
    FILE *random = fopen("/dev/urandom", "rb");
    if (!random)
        return false;
    uint32_t value;
    bool read;
    do {
        read = fread(&value, sizeof(value), 1, random) == 1;
    } while (read && value >= UINT32_MAX - UINT32_MAX % 9000);
    fclose(random);
    if (read)
        snprintf(pin, 5, "%04u", 1000 + value % 9000);
    return read;
}

static int spawn_engine_group(char *argv[], FILE *output, pid_t *child)
{
    posix_spawnattr_t attributes;
    posix_spawn_file_actions_t actions;
    int result = posix_spawnattr_init(&attributes);
    if (result != 0)
        return result;
    result = posix_spawn_file_actions_init(&actions);
    if (result != 0) {
        posix_spawnattr_destroy(&attributes);
        return result;
    }

    result = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    if (result == 0)
        result = posix_spawnattr_setpgroup(&attributes, 0);
    if (result == 0 && !output)
        result = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    if (result == 0 && output) {
        int fd = fileno(output);
        result = posix_spawn_file_actions_adddup2(&actions, fd, STDOUT_FILENO);
        if (result == 0 && fd != STDOUT_FILENO)
            result = posix_spawn_file_actions_addclose(&actions, fd);
    }
    if (result == 0)
        result = posix_spawn(child, engine, &actions, &attributes, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    return result;
}

static void cancel_pairing(pid_t child)
{
    kill(-child, SIGTERM);
    Uint32 until = SDL_GetTicks() + 500;
    while (!SDL_TICKS_PASSED(SDL_GetTicks(), until)) {
        pid_t result = waitpid(child, NULL, WNOHANG);
        if (result > 0 || (result < 0 && errno != EINTR))
            return;
        SDL_Delay(20);
    }
    kill(-child, SIGKILL);
    wait_for_child(child);
}

static int pair_host(struct moonlight_host *host)
{
    char pin[5];
    if (!pairing_pin(pin))
        return AP_ERROR;

    char port[6];
    snprintf(port, sizeof(port), "%u", host->port);
    char *argv[] = { (char *)engine, "pair", host->address, port, pin, NULL };
    pid_t child;
    int error = spawn_engine_group(argv, NULL, &child);
    if (error != 0) {
        fprintf(stderr, "Could not start pairing: %s\n", strerror(error));
        return AP_ERROR;
    }

    const char *message = "Enter this PIN on the PC's pairing page.";
    TTF_Font *font = ap_get_font(AP_FONT_LARGE);
    TTF_Font *pin_font = ap_get_font(AP_FONT_EXTRA_LARGE);
    ap_footer_item footer = { .button = AP_BTN_B, .label = "CANCEL" };
    const int width = ap_get_screen_width();
    const int height = ap_get_screen_height();
    while (true) {
        int status;
        pid_t result = waitpid(child, &status, WNOHANG);
        if (result > 0)
            return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? AP_OK : AP_ERROR;
        if (result < 0 && errno != EINTR)
            return AP_ERROR;

        ap_input_event event;
        while (ap_poll_input(&event)) {
            if (event.pressed && event.button == AP_BTN_B) {
                cancel_pairing(child);
                return AP_CANCELLED;
            }
        }
        ap_theme *theme = ap_get_theme();
        ap_draw_background();
        ap_draw_screen_title("Pair PC", NULL);
        ap_draw_text_wrapped(font, message, AP_S(24), height / 3,
                             width - AP_S(48), theme->text, AP_ALIGN_CENTER);
        int pin_width = ap_measure_text(pin_font, pin);
        ap_draw_text(pin_font, pin, (width - pin_width) / 2, height / 2, theme->text);
        ap_draw_footer(&footer, 1);
        ap_request_frame_in(100);
        ap_present();
    }
}

static bool pair_saved_pc(struct moonlight_host *host)
{
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK" },
        { .button = AP_BTN_A, .label = "PAIR PC", .is_confirm = true },
    };
    ap_message_opts message = {
        .message = "Pair this PC again to stream.",
        .footer = footer,
        .footer_count = SDL_arraysize(footer),
    };
    ap_confirm_result choice;
    if (ap_confirmation(&message, &choice) != AP_OK || !choice.confirmed)
        return false;
    int result = pair_host(host);
    if (result != AP_OK && result != AP_CANCELLED)
        show_message("Pairing failed or timed out. Check the PC and try again.");
    return result == AP_OK;
}

static bool connect_to_pc(struct app_catalog *catalog, const char *status)
{
    struct moonlight_host *host = catalog->host;
    char port[6];
    snprintf(port, sizeof(port), "%u", host->port);
    char *argv[] = { (char *)engine, "list", host->address, port, NULL };

    Uint32 retry_at = SDL_GetTicks();
    Uint32 retry_delay = 0;
    FILE *output = NULL;
    pid_t child = 0;
    ap_footer_item footer = { .button = AP_BTN_B, .label = "BACK" };

    while (true) {
        ap_input_event event;
        while (ap_poll_input(&event)) {
            if (event.pressed && event.button == AP_BTN_B) {
                if (child) {
                    kill(-child, SIGKILL);
                    wait_for_child(child);
                    fclose(output);
                }
                return false;
            }
        }

        if (child) {
            int status;
            pid_t finished = waitpid(child, &status, WNOHANG);
            if (finished != 0 && !(finished < 0 && errno == EINTR)) {
                child = 0;
                int result = finished > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
                if (result == 0) {
                    bool loaded = fseek(output, 0, SEEK_SET) == 0 && read_catalog(output, catalog) == 0;
                    fclose(output);
                    if (loaded && catalog->count > 0)
                        return true;
                    free_catalog(catalog);
                    show_message(loaded ? "The PC returned no apps." : "Couldn't read the PC's app list.");
                    return false;
                }

                fclose(output);
                if (result == HOST_UNPAIRED) {
                    if (!pair_saved_pc(host))
                        return false;
                    retry_at = SDL_GetTicks();
                } else {
                    retry_delay = retry_delay ? SDL_min(2 * retry_delay, 5000) : 1000;
                    retry_at = SDL_GetTicks() + retry_delay;
                }
            }
        }
        if (!child && SDL_TICKS_PASSED(SDL_GetTicks(), retry_at)) {
            // A temporary file lets the engine write the catalog without blocking the UI on a pipe.
            output = tmpfile();
            int error = output ? spawn_engine_group(argv, output, &child) : errno;
            if (error != 0) {
                if (output)
                    fclose(output);
                fprintf(stderr, "Could not start the PC connection check: %s\n", strerror(error));
                show_message("Couldn't start the connection check.");
                return false;
            }
        }
        ap_process_opts checking = { .message = retry_delay ? "Waiting for PC…" : status };
        ap_draw_process_message(&checking);
        ap_draw_footer(&footer, 1);
        ap_request_frame_in(100);
        ap_present();
    }
}

static int select_pc_to_add(struct host_list *found, struct moonlight_host *host)
{
    ap_list_item items[HOST_LIMIT + 1] = {0};
    for (int i = 0; i < found->count; ++i) {
        items[i].label = found->entries[i].label;
        items[i].trailing_text = found->entries[i].address;
    }
    items[found->count].label = "Enter address";
    ap_list_opts options = ap_list_default_opts("Add PC", items, found->count + 1);
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK" },
        { .button = AP_BTN_A, .label = "SELECT", .is_confirm = true },
    };
    options.footer = footer;
    options.footer_count = SDL_arraysize(footer);

    ap_list_result choice;
    if (ap_list(&options, &choice) != AP_OK || choice.selected_index < 0)
        return AP_CANCELLED;
    if (choice.selected_index < found->count) {
        *host = found->entries[choice.selected_index];
        return AP_OK;
    }

    ap_keyboard_result address = {0};
    if (ap_keyboard("", "Enter a PC's IP address or hostname", AP_KB_URL, &address) != AP_OK)
        return AP_CANCELLED;
    if (!make_host(host, address.text, DEFAULT_HOST_PORT, NULL)) {
        show_message("Enter a valid IP address or hostname.");
        return AP_ERROR;
    }
    int discovered = find_host(found, host);
    if (discovered >= 0)
        *host = found->entries[discovered];
    return AP_OK;
}

static int add_pc(const char *path, struct host_list *saved, bool preview)
{
    struct host_list found = {0};
    if (preview) {
        make_host(&found.entries[0], "192.0.2.20", DEFAULT_HOST_PORT, "Living Room PC");
        found.count = 1;
    } else {
        ap_process_opts scanning = { .message = "Looking for PCs" };
        if (ap_process_message(&scanning, discover_hosts, &found) != 0)
            found.count = 0;
    }

    struct moonlight_host host = {0};
    if (select_pc_to_add(&found, &host) != AP_OK)
        return -1;

    if (!preview) {
        ap_process_opts checking = { .message = connecting_to_pc };
        int state = ap_process_message(&checking, host_status, &host);
        if (state == HOST_UNPAIRED) {
            int result = pair_host(&host);
            if (result == AP_CANCELLED)
                return -1;
            checking.message = "Checking PC";
            if (result != AP_OK || ap_process_message(&checking, host_status, &host) != 0) {
                show_message("Pairing failed or timed out. Check the PC and try again.");
                return -1;
            }
        } else if (state != 0) {
            show_message("Couldn't reach this PC. Check the address and try again.");
            return -1;
        }
    }

    int index = save_host(path, saved, &host);
    if (index < 0)
        show_message("Couldn't save the PC.");
    return index;
}

static int show_apps(ap_config *config, struct moonlight_host *host, bool preview)
{
    struct app_catalog catalog = {.host = host};
    if (preview) {
        if (append_title(&catalog, "Steam Big Picture") != 0 || append_title(&catalog, "Desktop") != 0) {
            free_catalog(&catalog);
            show_message("Couldn't load the sample apps.");
            return 0;
        }
    } else if (!connect_to_pc(&catalog, connecting_to_pc)) {
        return 0;
    }

    int result = choose_app(config, &catalog, preview);
    free_catalog(&catalog);
    return result;
}

static const unsigned int preset_rates[] = {4000, DEFAULT_BITRATE_KBPS, 12000};
enum { CUSTOM_BITRATE = SDL_arraysize(preset_rates), BITRATE_CHOICES = CUSTOM_BITRATE + 1 };

static int bitrate_option(unsigned int bitrate)
{
    for (int i = 0; i < CUSTOM_BITRATE; ++i)
        if (preset_rates[i] == bitrate)
            return i;
    return CUSTOM_BITRATE;
}

static bool stage_mouse_controls(const char *path, const struct mouse_controls *controls,
                                 char temporary[PATH_MAX])
{
    if (!path || !*path)
        return false;

    int length = snprintf(temporary, PATH_MAX, "%s.XXXXXX", path);
    if (length < 0 || length >= PATH_MAX)
        return false;
    int fd = mkstemp(temporary);
    if (fd < 0)
        return false;

    FILE *output = fdopen(fd, "w");
    if (output) {
        bool written = fprintf(output, "v1\t%u\t%u\t%u\n", (unsigned)controls->pointer,
                               (unsigned)controls->click_buttons, (unsigned)controls->swap_clicks) > 0 &&
                       fflush(output) == 0 && fsync(fd) == 0;
        if (fclose(output) == 0 && written)
            return true;
    } else {
        close(fd);
    }
    unlink(temporary);
    return false;
}

static bool edit_mouse_controls(struct mouse_controls *draft)
{
    ap_option pointer[] = {
        [MOUSE_RIGHT_STICK] = { .label = "Right stick" },
        [MOUSE_LEFT_STICK] = { .label = "Left stick" },
        [MOUSE_DPAD] = { .label = "D-pad" },
    };
    ap_option clicks[] = {
        [MOUSE_SHOULDERS] = { .label = "R1 / R2" },
        [MOUSE_FACE_BUTTONS] = { .label = "Y / X" },
    };
    ap_option swap[] = { { .label = "Off" }, { .label = "On" } };
    enum { POINTER, CLICKS, SWAP, RESTORE };
    ap_options_item items[] = {
        [POINTER] = { .label = "Pointer", .type = AP_OPT_STANDARD, .options = pointer,
                      .option_count = SDL_arraysize(pointer), .selected_option = draft->pointer },
        [CLICKS] = { .label = "Click buttons", .type = AP_OPT_STANDARD, .options = clicks,
                     .option_count = SDL_arraysize(clicks), .selected_option = draft->click_buttons },
        [SWAP] = { .label = "Swap left/right click", .type = AP_OPT_STANDARD, .options = swap,
                   .option_count = SDL_arraysize(swap), .selected_option = draft->swap_clicks },
        [RESTORE] = { .label = "Restore defaults", .type = AP_OPT_CLICKABLE },
    };
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK" },
        { .button = AP_BTN_START, .label = "SAVE", .is_confirm = true },
    };
    ap_options_list_opts options = {
        .title = "Mouse Mode", .items = items, .item_count = SDL_arraysize(items),
        .footer = footer, .footer_count = SDL_arraysize(footer), .confirm_button = AP_BTN_START,
    };
    while (true) {
        ap_options_list_result choice;
        int result = ap_options_list(&options, &choice);
        if (result != AP_OK && result != AP_CANCELLED)
            return false;
        if (choice.action == AP_ACTION_CONFIRMED || choice.action == AP_ACTION_BACK) {
            draft->pointer = items[POINTER].selected_option;
            draft->click_buttons = items[CLICKS].selected_option;
            draft->swap_clicks = items[SWAP].selected_option != 0;
            return choice.action == AP_ACTION_CONFIRMED;
        }
        if (choice.action != AP_ACTION_SELECTED || choice.focused_index != RESTORE)
            return false;
        for (int i = 0; i < RESTORE; ++i)
            items[i].selected_option = 0;
        options.initial_selected_index = RESTORE;
        options.visible_start_index = choice.visible_start_index;
    }
}

static void edit_stream_settings(const char *path, struct host_list *saved,
                                 const struct moonlight_host *host, struct mouse_controls *mouse)
{
    static const char *const preset_labels[] = {"4 Mbps (Low)", "8 Mbps (Balanced)", "12 Mbps (High)"};
    struct stream_settings effective = resolve_stream_settings(&saved->defaults, host ? &host->settings : NULL);
    struct mouse_controls mouse_draft = *mouse;
    unsigned int custom_rate = effective.values[STREAM_BITRATE];
    char custom_label[24];

    // Menu order is independent of the IDs already stored in hosts.tsv.
    static const enum stream_resolution resolution_order[] = {
        RESOLUTION_NATIVE, RESOLUTION_THREE_QUARTERS, RESOLUTION_HALF,
        RESOLUTION_720X480, RESOLUTION_640X480, RESOLUTION_768X432, RESOLUTION_1280X720,
    };
    char resolution_labels[3][48];
    char auto_fps_label[32];
    unsigned int max_choices = BITRATE_CHOICES;
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i)
        if (stream_setting_definitions[i].choice_count > max_choices)
            max_choices = stream_setting_definitions[i].choice_count;
    ap_option choices[STREAM_SETTING_COUNT][max_choices + 1];
    ap_options_item items[STREAM_SETTING_COUNT + 3] = {0};
    int setting_rows[STREAM_SETTING_COUNT];
    int row_count = 0;
    int custom_row = -1;
    bool show_dedicated_reader = dedicated_reader_available();
    for (int i = 0; i < STREAM_SETTING_COUNT; ++i) {
        const struct stream_setting_definition *definition = &stream_setting_definitions[i];
        if ((host && definition->global_only) || (i == STREAM_DEDICATED_READER && !show_dedicated_reader)) {
            setting_rows[i] = -1;
            continue;
        }
        int count = definition->choice_count;
        int selected = effective.values[i];
        if (i == STREAM_BITRATE) {
            count = BITRATE_CHOICES;
            selected = bitrate_option(custom_rate);
            for (int j = 0; j < CUSTOM_BITRATE; ++j)
                choices[i][j] = (ap_option){ .label = preset_labels[j] };
            choices[i][CUSTOM_BITRATE] = (ap_option){ .label = custom_label };
        } else if (i == STREAM_RESOLUTION) {
            for (int j = 0; j < count; ++j) {
                enum stream_resolution preset = resolution_order[j];
                if (preset == effective.values[i])
                    selected = j;
                const char *label = definition->choices[preset];
                if (j < (int)SDL_arraysize(resolution_labels)) {
                    struct stream_size size = current_stream_size(preset);
                    snprintf(resolution_labels[j], sizeof(resolution_labels[j]), "%s (%d × %d)",
                             label, size.width, size.height);
                    label = resolution_labels[j];
                }
                choices[i][j] = (ap_option){ .label = label };
            }
        } else {
            for (int j = 0; j < count; ++j)
                choices[i][j] = (ap_option){ .label = definition->choices[j] };
        }
        if (i == STREAM_FRAME_RATE) {
            snprintf(auto_fps_label, sizeof(auto_fps_label), "Auto (%d FPS)", current_stream_fps(FRAME_RATE_AUTO));
            choices[i][FRAME_RATE_AUTO].label = auto_fps_label;
        }
        if (host) {
            choices[i][count] = (ap_option){ .label = "Default" };
            if (!host->settings.is_set[i])
                selected = count;
            ++count;
        }
        setting_rows[i] = row_count;
        items[row_count++] = (ap_options_item){ .label = definition->label, .type = AP_OPT_STANDARD,
                                               .options = choices[i], .option_count = count,
                                               .selected_option = selected,
                                               .subtitle = i == STREAM_DEDICATED_READER ? "experimental" : NULL };
        if (i == STREAM_BITRATE) {
            custom_row = row_count;
            items[row_count++] = (ap_options_item){ .label = "Set custom bitrate", .type = AP_OPT_CLICKABLE };
        }
    }
    int mouse_row = -1;
    if (!host) {
        mouse_row = row_count;
        items[row_count++] = (ap_options_item){ .label = "Mouse Mode", .type = AP_OPT_CLICKABLE };
    }
    int restore_row = row_count;
    items[row_count++] = (ap_options_item){ .label = "Restore defaults", .type = AP_OPT_CLICKABLE };
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK" },
        { .button = AP_BTN_START, .label = "SAVE", .is_confirm = true },
    };
    ap_options_list_opts options = {
        .title = host ? "PC Settings" : "Settings", .items = items, .item_count = row_count,
        .footer = footer, .footer_count = SDL_arraysize(footer), .confirm_button = AP_BTN_START,
    };
    bool restored = false;
    while (true) {
        snprintf(custom_label, sizeof(custom_label), "%u kbps (Custom)", custom_rate);
        ap_options_list_result choice;
        if (ap_options_list(&options, &choice) != AP_OK)
            return;
        if (choice.action != AP_ACTION_CONFIRMED && choice.action != AP_ACTION_SELECTED)
            return;

        options.initial_selected_index = choice.focused_index;
        options.visible_start_index = choice.visible_start_index;
        if (choice.action == AP_ACTION_SELECTED && choice.focused_index == mouse_row &&
            !edit_mouse_controls(&mouse_draft))
            continue;
        if (choice.action == AP_ACTION_SELECTED && choice.focused_index == restore_row) {
            struct stream_settings defaults = resolve_stream_settings(
                host ? &saved->defaults : &(struct stream_settings){0}, NULL);
            custom_rate = defaults.values[STREAM_BITRATE];
            for (int i = 0; i < STREAM_SETTING_COUNT; ++i) {
                if (setting_rows[i] < 0)
                    continue;
                ap_options_item *item = &items[setting_rows[i]];
                if (host)
                    item->selected_option = item->option_count - 1;
                else if (i == STREAM_RESOLUTION)
                    item->selected_option = 0;
                else if (i == STREAM_BITRATE)
                    item->selected_option = bitrate_option(custom_rate);
                else
                    item->selected_option = defaults.values[i];
            }
            restored = true;
            continue;
        }
        if (choice.action == AP_ACTION_SELECTED && choice.focused_index == custom_row) {
            char initial[12];
            snprintf(initial, sizeof(initial), "%u", custom_rate);
            ap_keyboard_result bitrate = {0};
            if (ap_keyboard(initial, "Bitrate in kbps", AP_KB_NUMERIC, &bitrate) != AP_OK)
                continue;
            if (!parse_bitrate(bitrate.text, &custom_rate)) {
                show_message("Enter a bitrate from 1,000 to 30,000 kbps.");
                continue;
            }
            items[setting_rows[STREAM_BITRATE]].selected_option = CUSTOM_BITRATE;
        }

        const struct stream_settings *existing = host ? &host->settings : &saved->defaults;
        struct stream_settings settings = {0};
        unsigned int edited_fields = 0;
        for (int i = 0; i < STREAM_SETTING_COUNT; ++i) {
            if (setting_rows[i] < 0)
                continue;
            const ap_options_item *item = &items[setting_rows[i]];
            int index = item->selected_option;
            bool is_set = !host || index != item->option_count - 1;
            unsigned int value = index;
            if (is_set && i == STREAM_RESOLUTION)
                value = resolution_order[index];
            if (is_set && i == STREAM_BITRATE)
                value = index == CUSTOM_BITRATE ? custom_rate : preset_rates[index];
            if (!host && restored)
                is_set = value != stream_setting_definitions[i].default_value;
            else if (!host && !existing->is_set[i] && value == effective.values[i])
                is_set = false;
            if (is_set == existing->is_set[i] && (!is_set || value == existing->values[i]))
                continue;
            edited_fields |= 1u << i;
            settings.is_set[i] = is_set;
            settings.values[i] = value;
        }

        bool mouse_changed = mouse_draft.pointer != mouse->pointer ||
                             mouse_draft.click_buttons != mouse->click_buttons ||
                             mouse_draft.swap_clicks != mouse->swap_clicks;
        const char *mouse_path = getenv("MOONLIGHT_MOUSE_CONTROLS_FILE");
        bool write_mouse = mouse_changed && path;
        char mouse_temp[PATH_MAX];
        if (write_mouse && !stage_mouse_controls(mouse_path, &mouse_draft, mouse_temp)) {
            show_message("Couldn't save Mouse Mode settings.");
            continue;
        }
        if (edited_fields && save_stream_settings(path, saved, host, &settings, edited_fields) < 0) {
            if (write_mouse)
                unlink(mouse_temp);
            show_message("Couldn't save streaming settings.");
            continue;
        }
        if (write_mouse && rename(mouse_temp, mouse_path) < 0) {
            unlink(mouse_temp);
            show_message(edited_fields ? "Streaming settings saved. Couldn't save Mouse Mode settings."
                                       : "Couldn't save Mouse Mode settings.");
            continue;
        }
        if (mouse_changed)
            *mouse = mouse_draft;
        return;
    }
}

struct host_menu {
    struct host_list *saved;
    const char *path;
    FILE *discovery_output;
    pid_t discovery_child;
};

static void start_host_label_discovery(struct host_menu *menu)
{
    for (int i = 0; i < menu->saved->count; ++i) {
        if (!host_label_is_placeholder(&menu->saved->entries[i]))
            continue;

        FILE *output = tmpfile();
        char *argv[] = { (char *)engine, "discover", NULL };
        pid_t child;
        if (output && fcntl(fileno(output), F_SETFD, FD_CLOEXEC) == 0 &&
            spawn_engine_group(argv, output, &child) == 0) {
            menu->discovery_output = output;
            menu->discovery_child = child;
        } else {
            if (output)
                fclose(output);
            fprintf(stderr, "Could not start PC name discovery.\n");
        }
        return;
    }
}

static bool poll_host_label_discovery(struct host_menu *menu)
{
    if (!menu->discovery_child)
        return false;

    int status;
    pid_t finished = waitpid(menu->discovery_child, &status, WNOHANG);
    if (finished == 0 || (finished < 0 && errno == EINTR)) {
        ap_request_frame_in(100);
        return false;
    }

    FILE *output = menu->discovery_output;
    menu->discovery_child = 0;
    menu->discovery_output = NULL;
    struct host_list discovered = {0};
    int updated = 0;
    if (finished > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
        fseek(output, 0, SEEK_SET) == 0 && read_discovery(output, &discovered) == 0)
        updated = refresh_host_labels(menu->path, menu->saved, &discovered);
    if (updated < 0)
        fprintf(stderr, "Could not save discovered PC names.\n");
    fclose(output);
    return updated > 0;
}

static void update_host_menu(ap_list_opts *options, int cursor, void *userdata)
{
    struct host_menu *menu = userdata;
    if (poll_host_label_discovery(menu))
        options->labels_changed = true;
    bool is_pc = cursor < menu->saved->count;
    options->footer_count = is_pc ? 3 : 2;
    options->secondary_action_button = is_pc ? AP_BTN_X : AP_BTN_NONE;
}

static int select_host_menu(struct host_menu *menu, const char *product_name, int selected, bool *customize)
{
    const struct host_list *saved = menu->saved;
    ap_list_item items[HOST_LIMIT + 2] = {0};
    for (int i = 0; i < saved->count; ++i)
        items[i].label = saved->entries[i].label;
    items[saved->count].label = "Add PC";
    items[saved->count + 1].label = "Settings";
    ap_status_bar_opts status = { .show_battery = true, .show_wifi = true };
    ap_footer_item footer[] = {
        { .button = AP_BTN_B, .label = "BACK", .is_confirm = true },
        { .button = AP_BTN_A, .label = "OPEN", .is_confirm = true },
        { .button = AP_BTN_X, .label = "CUSTOMIZE" },
    };
    ap_list_opts options = ap_list_default_opts(product_name, items, saved->count + 2);
    options.status_bar = &status;
    options.footer = footer;
    options.footer_update = update_host_menu;
    options.footer_update_userdata = menu;
    options.initial_index = selected;
    update_host_menu(&options, selected, menu);

    // Apostrophe uses its extra-large font for list titles.
    options.item_font = ap_get_font(AP_FONT_LARGE);
    TTF_Font *title_font = ap_get_font(AP_FONT_EXTRA_LARGE);
    ap__g.fonts[AP_FONT_EXTRA_LARGE] = options.item_font;
    ap_list_result choice;
    int result = ap_list(&options, &choice);
    ap__g.fonts[AP_FONT_EXTRA_LARGE] = title_font;
    if (result != AP_OK)
        return -1;
    *customize = choice.action == AP_ACTION_SECONDARY_TRIGGERED;
    return choice.selected_index;
}

static int prepare_hosts(const char *path, struct host_list *saved)
{
    int loaded = load_host_list(path, saved);
    if (loaded <= 0)
        return loaded;

    const char *legacy = getenv("MOONLIGHT_LEGACY_HOST");
    struct moonlight_host host = {0};
    if (!legacy || !legacy[0])
        return 0;
    if (!make_host(&host, legacy, DEFAULT_HOST_PORT, getenv("MOONLIGHT_LEGACY_LABEL")))
        return -1;
    return save_host(path, saved, &host) >= 0 ? 0 : -1;
}

static int check_apps(struct host_list *saved)
{
    if (saved->count == 0) {
        puts("No saved PCs yet.");
        return 0;
    }
    struct moonlight_host host = saved->entries[0];
    host.settings = resolve_stream_settings(&saved->defaults, &host.settings);
    struct app_catalog catalog = {.host = &host};
    int result = load_catalog(&catalog);
    printf("Saved PCs: %d. Host %s returned %d app(s).\n",
           saved->count, catalog.host->address, catalog.count);
    printf("Streaming settings: %u kbps, VSync %s, decoder %s, input before render %s, "
           "NV12 %s, dedicated reader %s, controller layout %s, resolution %s, frame rate %s, scaling %s, audio period %s, "
           "session on sleep %s.\n",
           catalog.host->settings.values[STREAM_BITRATE],
           catalog.host->settings.values[STREAM_VSYNC] ? "on" : "off",
           catalog.host->settings.values[STREAM_DECODER] ? "FFmpeg" : "auto",
           catalog.host->settings.values[STREAM_INPUT_BEFORE_RENDER] ? "on" : "off",
           catalog.host->settings.values[STREAM_NV12_UPLOAD] ? "on" : "off",
           dedicated_reader_enabled(&catalog.host->settings) ? "on" : "off",
           stream_setting_definitions[STREAM_CONTROLLER_LAYOUT].choices[
               catalog.host->settings.values[STREAM_CONTROLLER_LAYOUT]],
           stream_setting_definitions[STREAM_RESOLUTION].choices[host.settings.values[STREAM_RESOLUTION]],
           stream_setting_definitions[STREAM_FRAME_RATE].choices[host.settings.values[STREAM_FRAME_RATE]],
           stream_setting_definitions[STREAM_SCALING].choices[host.settings.values[STREAM_SCALING]],
           stream_setting_definitions[STREAM_AUDIO_PERIOD].choices[host.settings.values[STREAM_AUDIO_PERIOD]],
           stream_setting_definitions[STREAM_SESSION_ON_SLEEP].choices[
               host.settings.values[STREAM_SESSION_ON_SLEEP]]);
    for (int i = 0; i < catalog.count; ++i)
        puts(catalog.titles[i]);
    int status = result == 0 && catalog.count > 0 ? 0 : 1;
    free_catalog(&catalog);
    return status;
}

int main(int argc, char **argv)
{
    if (argc > 2)
        return 2;
    const char *mode = argc == 2 ? argv[1] : "";
    if (strcmp(mode, "--discover") == 0) {
        struct host_list found = {0};
        if (discover_hosts(&found) != 0)
            return 1;
        for (int i = 0; i < found.count; ++i)
            printf("%s\t%u\t%s\n", found.entries[i].address, found.entries[i].port, found.entries[i].label);
        return 0;
    }

    bool preview = strcmp(mode, "--preview") == 0;
    bool check = strcmp(mode, "--check") == 0;
    const char *path = preview ? NULL : getenv("MOONLIGHT_HOSTS");
    if ((!preview && !path) || (mode[0] && !preview && !check))
        return 2;

    struct host_list saved = {0};
    int prepared = 0;
    if (preview) {
        make_host(&saved.entries[0], "192.0.2.10", DEFAULT_HOST_PORT, "Streaming PC");
        saved.count = 1;
    } else {
        prepared = prepare_hosts(path, &saved);
    }
    if (prepared < 0)
        fprintf(stderr, "Could not load the saved PC list.\n");
    if (check)
        return prepared == 0 ? check_apps(&saved) : 1;

    const char *product_name = getenv("MOONLIGHT_PRODUCT_NAME");
    if (!product_name || !*product_name)
        product_name = "Moonlight Next";
    ap_config config = { .window_title = product_name, .is_nextui = true, .ignore_menu_button = true };
    if (!start_ui(&config))
        return 1;
    int exit_status = 0;
    int selected = 0;
    if (prepared < 0) {
        show_message("Couldn't load the saved PCs.");
        exit_status = 1;
    }
    struct host_menu menu = { .saved = &saved, .path = path };
    struct mouse_controls mouse = load_mouse_controls();
    if (!preview && exit_status == 0)
        start_host_label_discovery(&menu);
    bool customize;
    while (exit_status == 0 && (selected = select_host_menu(&menu, product_name, selected, &customize)) >= 0) {
        if (customize) {
            if (selected < saved.count)
                edit_stream_settings(path, &saved, &saved.entries[selected], &mouse);
        } else if (selected == saved.count) {
            int added = add_pc(path, &saved, preview);
            selected = added >= 0 ? added : saved.count;
        } else if (selected == saved.count + 1) {
            edit_stream_settings(path, &saved, NULL, &mouse);
            selected = saved.count + 1;
        } else {
            struct moonlight_host host = saved.entries[selected];
            host.settings = resolve_stream_settings(&saved.defaults, &host.settings);
            if (show_apps(&config, &host, preview) < 0)
                exit_status = 1;
        }
    }
    if (menu.discovery_child) {
        kill(-menu.discovery_child, SIGKILL);
        wait_for_child(menu.discovery_child);
        fclose(menu.discovery_output);
    }
    ap_quit();
    return exit_status;
}
