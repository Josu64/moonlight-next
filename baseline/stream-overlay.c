#include "stream-overlay.h"

#include <Limelight.h>
#include <SDL_ttf.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum overlay_view { OVERLAY_HIDDEN, OVERLAY_MENU, OVERLAY_KEYBOARD };
enum menu_item { MENU_CONTINUE, MENU_MOUSE, MENU_MOUSE_SPEED, MENU_STATS, MENU_KEYBOARD, MENU_END, MENU_COUNT };
enum prompt_item { PROMPT_BACK, PROMPT_OKAY, PROMPT_CHANGE, PROMPT_COUNT };
enum { KEY_COLS = 10, KEY_ROWS = 5 };
enum hardware_indicator { INDICATOR_HIDDEN, INDICATOR_VOLUME, INDICATOR_BRIGHTNESS };
enum { INDICATOR_WIDTH = 248, INDICATOR_HEIGHT = 60, INDICATOR_TRACK = 160,
       INDICATOR_LINGER_MS = 500, INDICATOR_POLL_MS = 40 };

/* SettingsV1 of NextUI H700 at 39a06de. InitSettings() also writes hardware settings. */
struct nextui_settings_v1 {
    int32_t version, brightness, color_temperature, headphones, speaker;
    int32_t contrast, saturation, exposure, reserved[2], jack, audio_sink;
    int32_t display_calibration[4];
};

static const char *const menu_items[MENU_COUNT] = {
    "Continue", "Mouse Mode", "Mouse Speed", "Stream Stats", "Keyboard", "End Session",
};

static const char *const stats_positions[] = {
    [STREAM_STATS_OFF] = "Off",
    [STREAM_STATS_TOP] = "Top",
    [STREAM_STATS_BOTTOM] = "Bottom",
};

enum mouse_speed { MOUSE_SPEED_SLOW, MOUSE_SPEED_MEDIUM, MOUSE_SPEED_FAST, MOUSE_SPEED_COUNT };
static const struct {
    const char *label;
    int percent;
} mouse_speeds[MOUSE_SPEED_COUNT] = {
    [MOUSE_SPEED_SLOW] = { "Slow", 25 },
    [MOUSE_SPEED_MEDIUM] = { "Medium", 55 },
    [MOUSE_SPEED_FAST] = { "Fast", 100 },
};

static const char *const keys[KEY_ROWS][KEY_COLS] = {
    { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" },
    { "q", "w", "e", "r", "t", "y", "u", "i", "o", "p" },
    { "a", "s", "d", "f", "g", "h", "j", "k", "l", "'" },
    { "z", "x", "c", "v", "b", "n", "m", ",", ".", "/" },
    { "Shift", "Space", "Backspace", "Enter", "Esc" },
};

struct label {
    char text[256];
    SDL_Color color;
    SDL_Texture *texture;
    int w, h;
};

static struct {
    SDL_Renderer *renderer;
    TTF_Font *font, *small_font;
    SDL_Color text, highlight, highlighted_text, background, accent;
    SDL_Color indicator_track;
    SDL_Texture *indicator_icons;
    const volatile struct nextui_settings_v1 *hardware_settings;
    enum hardware_indicator indicator;
    int indicator_value, indicator_sink;
    Uint64 indicator_poll_at, indicator_hide_at;
    bool indicator_held;
    struct label title, clock, battery, mouse_value, mouse_speed_value, items[KEY_ROWS * KEY_COLS];
    struct label stats_position_value, stats_value, stats_warning;
    struct { struct label key, caption; } prompts[PROMPT_COUNT];
    Uint64 next_clock_ms, next_battery_ms;
    char clock_text[24];
    char stats_text[64];
    const char *last_title;
    enum overlay_view view;
    enum mouse_speed mouse_speed;
    enum stream_stats_position stats_position;
    int selection, first_visible_row, column, row, battery_percent, title_max_width;
    bool mouse, mouse_speed_dirty, stats_unstable, shift, dirty, ttf_started, clock_24h;
} overlay;

static SDL_Color rgb(unsigned value)
{
    return (SDL_Color){ value >> 16, value >> 8, value, 255 };
}

static enum mouse_speed load_mouse_speed(void)
{
    const char *path = getenv("MOONLIGHT_MOUSE_SPEED_FILE");
    if (!path || !*path)
        return MOUSE_SPEED_MEDIUM;
    FILE *input = fopen(path, "r");
    if (!input)
        return MOUSE_SPEED_MEDIUM;
    char value[16];
    bool read = fgets(value, sizeof(value), input) && fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (read) {
        value[strcspn(value, "\r\n")] = '\0';
        for (int i = 0; i < MOUSE_SPEED_COUNT; ++i) {
            if (strcmp(value, mouse_speeds[i].label) == 0)
                return i;
        }
    }
    return MOUSE_SPEED_MEDIUM;
}

int stream_overlay_take_mouse_speed(void)
{
    if (!overlay.mouse_speed_dirty)
        return -1;
    overlay.mouse_speed_dirty = false;
    return overlay.mouse_speed;
}

void stream_overlay_save_mouse_speed(int speed)
{
    if (speed < 0 || speed >= MOUSE_SPEED_COUNT)
        return;
    const char *path = getenv("MOONLIGHT_MOUSE_SPEED_FILE");
    if (!path || !*path)
        return;

    char temporary[PATH_MAX];
    int length = snprintf(temporary, sizeof(temporary), "%s.XXXXXX", path);
    int fd = length >= 0 && (size_t)length < sizeof(temporary) ? mkstemp(temporary) : -1;
    if (fd >= 0) {
        FILE *output = fdopen(fd, "w");
        if (output) {
            bool written = fprintf(output, "%s\n", mouse_speeds[speed].label) > 0 &&
                           fflush(output) == 0 && fsync(fd) == 0;
            if (fclose(output) == 0 && written && rename(temporary, path) == 0)
                return;
        } else {
            close(fd);
        }
        unlink(temporary);
    }
    fprintf(stderr, "Could not save Mouse Speed. The selection applies for this stream.\n");
}

static void load_hardware_indicator(SDL_Color icon_color)
{
    const char *system = getenv("SYSTEM_PATH");
    char path[PATH_MAX];
    if (!system || !*system)
        return;
    int length = snprintf(path, sizeof(path), "%s/../res/assets@2x.png", system);
    if (length < 0 || (size_t)length >= sizeof(path))
        return;

    int fd = shm_open("/SharedSettings", O_RDONLY, 0);
    if (fd < 0)
        return;
    struct stat info;
    void *settings = MAP_FAILED;
    if (fstat(fd, &info) == 0 && info.st_size == sizeof(struct nextui_settings_v1))
        settings = mmap(NULL, sizeof(struct nextui_settings_v1), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (settings == MAP_FAILED)
        return;

    if (((const volatile struct nextui_settings_v1 *)settings)->version == 1) {
        void *image = SDL_LoadObject("libSDL2_image-2.0.so.0");
        if (image) {
            SDL_Texture *(*load_texture)(SDL_Renderer *, const char *) = SDL_LoadFunction(image, "IMG_LoadTexture");
            if (load_texture)
                overlay.indicator_icons = load_texture(overlay.renderer, path);
            SDL_UnloadObject(image);
        }
    }
    int width, height;
    if (overlay.indicator_icons && SDL_QueryTexture(overlay.indicator_icons, NULL, NULL, &width, &height) == 0 &&
        width == 256 && height == 256) {
        overlay.hardware_settings = settings;
        SDL_SetTextureColorMod(overlay.indicator_icons, icon_color.r, icon_color.g, icon_color.b);
    } else {
        SDL_DestroyTexture(overlay.indicator_icons);
        overlay.indicator_icons = NULL;
        munmap(settings, sizeof(struct nextui_settings_v1));
    }
}

void stream_overlay_init(SDL_Renderer *renderer)
{
    const char *font = getenv("MOONLIGHT_OVERLAY_FONT");
    const char *theme = getenv("MOONLIGHT_OVERLAY_COLORS");
    const char *size = getenv("MOONLIGHT_OVERLAY_FONT_SIZE");
    unsigned text, highlight, selected, background, accent, track, icon;
    int font_size = size ? atoi(size) : 0;
    if (!font || !theme || font_size < 8 || font_size > 72)
        return;
    int color_count = sscanf(theme, "%6x %6x %6x %6x %6x %6x %6x", &text, &highlight, &selected,
                             &background, &accent, &track, &icon);
    if (color_count < 5)
        return;
    if (TTF_Init() != 0) {
        fprintf(stderr, "Stream menu font initialization failed: %s\n", TTF_GetError());
        return;
    }
    overlay.ttf_started = true;
    overlay.font = TTF_OpenFont(font, font_size);
    overlay.small_font = TTF_OpenFont(font, SDL_max(8, font_size * 3 / 4));
    if (!overlay.font || !overlay.small_font) {
        fprintf(stderr, "Stream menu font could not be opened: %s\n", TTF_GetError());
        stream_overlay_destroy();
        return;
    }
    overlay.renderer = renderer;
    overlay.text = rgb(text);
    overlay.highlight = rgb(highlight);
    overlay.highlighted_text = rgb(selected);
    overlay.background = rgb(background);
    overlay.accent = rgb(accent);
    if (color_count == 7) {
        overlay.indicator_track = rgb(track);
        load_hardware_indicator(rgb(icon));
    }
    overlay.battery_percent = -1;
    overlay.mouse_speed = load_mouse_speed();
    const char *clock_24h = getenv("MOONLIGHT_OVERLAY_CLOCK_24H");
    overlay.clock_24h = !clock_24h || strcmp(clock_24h, "0") != 0;
}

void stream_overlay_destroy(void)
{
    SDL_DestroyTexture(overlay.indicator_icons);
    if (overlay.hardware_settings)
        munmap((void *)overlay.hardware_settings, sizeof(struct nextui_settings_v1));
    SDL_DestroyTexture(overlay.title.texture);
    SDL_DestroyTexture(overlay.clock.texture);
    SDL_DestroyTexture(overlay.battery.texture);
    SDL_DestroyTexture(overlay.mouse_value.texture);
    SDL_DestroyTexture(overlay.mouse_speed_value.texture);
    SDL_DestroyTexture(overlay.stats_position_value.texture);
    SDL_DestroyTexture(overlay.stats_value.texture);
    SDL_DestroyTexture(overlay.stats_warning.texture);
    for (int i = 0; i < PROMPT_COUNT; ++i) {
        SDL_DestroyTexture(overlay.prompts[i].key.texture);
        SDL_DestroyTexture(overlay.prompts[i].caption.texture);
    }
    for (size_t i = 0; i < SDL_arraysize(overlay.items); ++i)
        SDL_DestroyTexture(overlay.items[i].texture);
    if (overlay.font)
        TTF_CloseFont(overlay.font);
    if (overlay.small_font)
        TTF_CloseFont(overlay.small_font);
    if (overlay.ttf_started)
        TTF_Quit();
    memset(&overlay, 0, sizeof(overlay));
}

bool stream_overlay_enabled(void) { return overlay.renderer != NULL; }
bool stream_overlay_visible(void) { return overlay.view != OVERLAY_HIDDEN; }
bool stream_overlay_mouse_mode(void) { return overlay.mouse; }
int stream_overlay_mouse_speed_percent(void) { return mouse_speeds[overlay.mouse_speed].percent; }
bool stream_overlay_needs_redraw(void) { return overlay.dirty; }
enum stream_stats_position stream_overlay_stats_position(void) { return overlay.stats_position; }

bool stream_overlay_update_stats(bool fps_known, unsigned received, unsigned presented,
                                 bool rtt_known, unsigned rtt, bool unstable)
{
    char fps[24] = "--/--";
    char latency[16] = "--";
    char text[sizeof(overlay.stats_text)];
    if (fps_known)
        snprintf(fps, sizeof(fps), "%u/%u", received, presented);
    if (rtt_known)
        snprintf(latency, sizeof(latency), "%u", rtt);
    snprintf(text, sizeof(text), "%s FPS · %sms RTT", fps, latency);
    if (overlay.stats_unstable == unstable && strcmp(overlay.stats_text, text) == 0)
        return false;
    overlay.stats_unstable = unstable;
    strcpy(overlay.stats_text, text);
    return true;
}

static int battery_percent(void)
{
    int percent = -1;
    SDL_GetPowerInfo(NULL, &percent);
    if (percent >= 0 && percent <= 100)
        return percent;

    // NextUI exposes the H700's AXP2202 capacity even when SDL reports no percentage.
    FILE *capacity = fopen("/sys/class/power_supply/axp2202-battery/capacity", "r");
    if (!capacity)
        return -1;
    if (fscanf(capacity, "%d", &percent) != 1)
        percent = -1;
    fclose(capacity);
    return percent >= 0 && percent <= 100 ? percent : -1;
}

static Uint64 hardware_indicator_tick(Uint64 now)
{
    if (overlay.indicator == INDICATOR_HIDDEN)
        return 0;
    if (!overlay.indicator_held && now >= overlay.indicator_hide_at) {
        overlay.indicator = INDICATOR_HIDDEN;
        overlay.dirty = true;
        return 0;
    }
    if (now >= overlay.indicator_poll_at) {
        const volatile struct nextui_settings_v1 *settings = overlay.hardware_settings;
        int sink = settings->audio_sink;
        bool headphones = settings->jack || sink != 0;
        bool brightness = overlay.indicator == INDICATOR_BRIGHTNESS;
        int level = brightness ? settings->brightness :
                    (headphones ? settings->headphones : settings->speaker);
        int value = SDL_clamp(level, 0, brightness ? 10 : 20);
        if (overlay.indicator_value != value || overlay.indicator_sink != sink)
            overlay.dirty = true;
        overlay.indicator_value = value;
        overlay.indicator_sink = sink;
        overlay.indicator_poll_at = now + INDICATOR_POLL_MS;
    }
    return overlay.indicator_held ? overlay.indicator_poll_at :
           SDL_min(overlay.indicator_poll_at, overlay.indicator_hide_at);
}

void stream_overlay_show_hardware_indicator(bool brightness)
{
    if (!overlay.hardware_settings)
        return;
    overlay.indicator = brightness ? INDICATOR_BRIGHTNESS : INDICATOR_VOLUME;
    overlay.indicator_held = true;
    overlay.indicator_poll_at = 0;
    overlay.dirty = true;
    hardware_indicator_tick(SDL_GetTicks64());
}

void stream_overlay_release_hardware_indicator(void)
{
    if (overlay.indicator_held) {
        overlay.indicator_held = false;
        overlay.indicator_hide_at = SDL_GetTicks64() + INDICATOR_LINGER_MS;
    }
}

Uint64 stream_overlay_status_tick(Uint64 now)
{
    Uint64 indicator_tick = hardware_indicator_tick(now);
    if (!stream_overlay_visible())
        return indicator_tick;
    if (now >= overlay.next_clock_ms) {
        char clock[sizeof(overlay.clock_text)] = "";
        time_t current = time(NULL);
        struct tm local;
        if (localtime_r(&current, &local))
            strftime(clock, sizeof(clock), overlay.clock_24h ? "%H:%M" : "%I:%M %p", &local);
        const char *formatted = !overlay.clock_24h && clock[0] == '0' ? clock + 1 : clock;
        if (strcmp(overlay.clock_text, formatted) != 0) {
            strcpy(overlay.clock_text, formatted);
            overlay.dirty = true;
        }
        overlay.next_clock_ms = now + 1000;
    }
    if (now >= overlay.next_battery_ms) {
        int percent = battery_percent();
        if (percent != overlay.battery_percent) {
            overlay.battery_percent = percent;
            overlay.dirty = true;
        }
        overlay.next_battery_ms = now + 10000;
    }
    return indicator_tick ? SDL_min(indicator_tick, overlay.next_clock_ms) : overlay.next_clock_ms;
}

void stream_overlay_toggle(void)
{
    overlay.view = stream_overlay_visible() ? OVERLAY_HIDDEN : OVERLAY_MENU;
    overlay.selection = MENU_CONTINUE;
    overlay.first_visible_row = 0;
    overlay.next_clock_ms = 0;
    overlay.dirty = true;
}

void stream_overlay_toggle_mouse(void)
{
    overlay.mouse = !overlay.mouse;
    overlay.dirty = stream_overlay_visible() || overlay.dirty;
    printf("Stream mouse mode: %s\n", overlay.mouse ? "on" : "off");
}

static void send_key(short vk)
{
    LiSendKeyboardEvent(0x8000 | vk, KEY_ACTION_DOWN, 0);
    LiSendKeyboardEvent(0x8000 | vk, KEY_ACTION_UP, 0);
}

static int keyboard_columns(void)
{
    return overlay.row == KEY_ROWS - 1 ? 5 : KEY_COLS;
}

static char keyboard_character(char key)
{
    return overlay.shift && key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key;
}

static void navigate_keyboard(SDL_GameControllerButton button)
{
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        overlay.row = (overlay.row + KEY_ROWS - 1) % KEY_ROWS;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        overlay.row = (overlay.row + 1) % KEY_ROWS;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        overlay.column = (overlay.column + keyboard_columns() - 1) % keyboard_columns();
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        overlay.column = (overlay.column + 1) % keyboard_columns();
        break;
    case SDL_CONTROLLER_BUTTON_B:
        overlay.view = OVERLAY_MENU;
        break;
    case SDL_CONTROLLER_BUTTON_A:
        if (overlay.row != KEY_ROWS - 1) {
            char ch = keyboard_character(keys[overlay.row][overlay.column][0]);
            LiSendUtf8TextEvent(&ch, 1);
        } else {
            switch (overlay.column) {
            case 0: overlay.shift = !overlay.shift; break;
            case 1: LiSendUtf8TextEvent(" ", 1); break;
            case 2: send_key(0x08); break;
            case 3: send_key(0x0d); overlay.view = OVERLAY_HIDDEN; break;
            case 4: send_key(0x1b); overlay.view = OVERLAY_HIDDEN; break;
            }
        }
        break;
    default:
        return;
    }
    overlay.column = SDL_min(overlay.column, keyboard_columns() - 1);
    overlay.dirty = true;
}

// Returns true when the selected action ends the session.
bool stream_overlay_navigate(SDL_GameControllerButton button)
{
    if (overlay.view == OVERLAY_KEYBOARD) {
        navigate_keyboard(button);
        return false;
    }
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        overlay.selection = (overlay.selection + MENU_COUNT - 1) % MENU_COUNT;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        overlay.selection = (overlay.selection + 1) % MENU_COUNT;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: {
        int change = button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 1 : -1;
        if (overlay.selection == MENU_MOUSE)
            stream_overlay_toggle_mouse();
        else if (overlay.selection == MENU_MOUSE_SPEED) {
            overlay.mouse_speed = (overlay.mouse_speed + change + MOUSE_SPEED_COUNT) % MOUSE_SPEED_COUNT;
            overlay.mouse_speed_dirty = true;
        } else if (overlay.selection == MENU_STATS) {
            overlay.stats_position = (overlay.stats_position + change + STREAM_STATS_COUNT) % STREAM_STATS_COUNT;
        }
        break;
    }
    case SDL_CONTROLLER_BUTTON_B:
        overlay.view = OVERLAY_HIDDEN;
        break;
    case SDL_CONTROLLER_BUTTON_A:
        switch (overlay.selection) {
        case MENU_CONTINUE:
        case MENU_MOUSE:
        case MENU_MOUSE_SPEED:
        case MENU_STATS:
            overlay.view = OVERLAY_HIDDEN;
            break;
        case MENU_KEYBOARD:
            overlay.view = OVERLAY_KEYBOARD;
            overlay.row = 1;
            overlay.column = 0;
            overlay.shift = false;
            break;
        case MENU_END: return true;
        }
        break;
    default:
        return false;
    }
    overlay.dirty = true;
    return false;
}

static void draw_color(SDL_Color color)
{
    SDL_SetRenderDrawColor(overlay.renderer, color.r, color.g, color.b, color.a);
}

static void draw_pill(SDL_Rect rect, SDL_Color color)
{
    if (rect.w <= 0 || rect.h <= 0)
        return;
    int radius = SDL_min(rect.w, rect.h) / 2;
    SDL_Rect rows[rect.h];
    for (int y = 0; y < rect.h; ++y) {
        float dy = SDL_max(0.0f, radius - SDL_min(y, rect.h - 1 - y) - 0.5f);
        int inset = radius - (int)sqrtf(radius * radius - dy * dy);
        rows[y] = (SDL_Rect){ rect.x + inset, rect.y + y, rect.w - inset * 2, 1 };
    }
    draw_color(color);
    SDL_RenderFillRects(overlay.renderer, rows, rect.h);
}

static void draw_hardware_indicator(void)
{
    if (overlay.indicator == INDICATOR_HIDDEN)
        return;

    SDL_Renderer *renderer = overlay.renderer;
    int width, height;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0)
        return;
    int pad = height >= 720 ? 10 : 20;
    int y = stream_overlay_visible() ? height / 20 : pad;
    if (!stream_overlay_visible() && overlay.stats_position == STREAM_STATS_TOP)
        y += TTF_FontHeight(overlay.small_font) + 4 * SDL_max(3, height / 96);
    int x = width - pad - INDICATOR_WIDTH;
    if (x < 0 || y + INDICATOR_HEIGHT > height)
        return;

    bool brightness = overlay.indicator == INDICATOR_BRIGHTNESS;
    int value = overlay.indicator_value;
    /* Native brightness, speaker, mute, and Bluetooth glyphs in assets@2x.png. */
    SDL_Rect icon = { 2, 170, 38, 38 };
    if (!brightness) {
        if (overlay.indicator_sink == 1)
            icon = (SDL_Rect){ value ? 106 : 132, 208, 24, 24 };
        else
            icon = (SDL_Rect){ 42, 170, value ? 38 : 20, 38 };
    }
    SDL_Rect destination = { x + (INDICATOR_HEIGHT - icon.w) / 2,
                             y + (INDICATOR_HEIGHT - icon.h) / 2, icon.w, icon.h };
    SDL_Rect track = { x + INDICATOR_HEIGHT, y + (INDICATOR_HEIGHT - 8) / 2, INDICATOR_TRACK, 8 };
    SDL_Color previous_color;
    SDL_GetRenderDrawColor(renderer, &previous_color.r, &previous_color.g, &previous_color.b, &previous_color.a);
    draw_pill((SDL_Rect){ x, y, INDICATOR_WIDTH, INDICATOR_HEIGHT }, overlay.accent);
    draw_pill(track, overlay.indicator_track);
    track.w = INDICATOR_TRACK * value / (brightness ? 10 : 20);
    draw_pill(track, overlay.highlight);
    SDL_RenderCopy(renderer, overlay.indicator_icons, &icon, &destination);
    draw_color(previous_color);
}

static int prepare_label(struct label *label, TTF_Font *font, const char *text, SDL_Color color)
{
    char clipped[sizeof(label->text)];
    size_t length = SDL_min(strlen(text), sizeof(clipped) - 1);
    // A host title can be multibyte. Do not truncate within a UTF-8 code point.
    while (length && ((unsigned char)text[length] & 0xc0) == 0x80)
        --length;
    memcpy(clipped, text, length);
    clipped[length] = '\0';
    if (label->texture && strcmp(label->text, clipped) == 0 &&
        memcmp(&label->color, &color, sizeof(color)) == 0)
        return label->w;
    SDL_DestroyTexture(label->texture);
    label->texture = NULL;
    label->w = label->h = 0;
    memcpy(label->text, clipped, length + 1);
    label->color = color;
    SDL_Surface *surface = TTF_RenderUTF8_Blended(font, clipped, color);
    if (!surface)
        return 0;
    label->texture = SDL_CreateTextureFromSurface(overlay.renderer, surface);
    label->w = surface->w;
    label->h = surface->h;
    SDL_FreeSurface(surface);
    return label->w;
}

static void draw_label(const struct label *label, SDL_Rect area, bool centered)
{
    if (!label->texture || area.w <= 0)
        return;
    int width = SDL_min(label->w, area.w);
    SDL_Rect source = { 0, 0, width, label->h };
    SDL_Rect output = { area.x + (centered ? (area.w - width) / 2 : 0),
        area.y + (area.h - label->h) / 2, width, label->h };
    SDL_RenderCopy(overlay.renderer, label->texture, &source, &output);
}

void stream_overlay_draw_stats(enum stream_stats_position position)
{
    if (position == STREAM_STATS_OFF)
        return;

    SDL_Renderer *renderer = overlay.renderer;
    int width, height;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0)
        return;

    struct label *stats = &overlay.stats_value;
    struct label *warning = &overlay.stats_warning;
    const char *text = overlay.stats_text[0] ? overlay.stats_text : "--/-- FPS · --ms RTT";
    int stats_width = prepare_label(stats, overlay.small_font, text, rgb(0xffffff));
    if (!stats_width)
        return;
    int warning_width = overlay.stats_unstable
        ? prepare_label(warning, overlay.small_font, " · Unstable", rgb(0xffc466)) : 0;
    int pad = SDL_max(3, height / 96);
    int margin = 2 * pad;
    int strip_width = SDL_min(width - 2 * margin, stats_width + warning_width + 2 * pad);
    int strip_height = stats->h + 2 * pad;
    if (strip_width <= 2 * pad || height < strip_height + 2 * margin)
        return;
    SDL_Rect strip = { (width - strip_width) / 2,
        position == STREAM_STATS_TOP ? margin : height - margin - strip_height, strip_width, strip_height };

    SDL_Color previous_color;
    SDL_BlendMode previous_blend;
    SDL_GetRenderDrawColor(renderer, &previous_color.r, &previous_color.g, &previous_color.b, &previous_color.a);
    SDL_GetRenderDrawBlendMode(renderer, &previous_blend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    draw_color((SDL_Color){ 0, 0, 0, 179 });
    SDL_RenderFillRect(renderer, &strip);
    int available = strip.w - 2 * pad;
    draw_label(stats, (SDL_Rect){ strip.x + pad, strip.y, SDL_min(stats_width, available), strip.h }, false);
    if (warning_width)
        draw_label(warning, (SDL_Rect){ strip.x + pad + stats_width, strip.y, available - stats_width, strip.h }, false);
    draw_color(previous_color);
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
}

static void draw_menu(int width, int height, int pad, int footer_y)
{
    int row_height = height / 10;
    int row_step = SDL_max(1, height / 8);
    int first_row_y = pad + row_step + pad / 2;
    int available_height = footer_y - pad / 2 - first_row_y;
    int visible_rows = SDL_clamp(1 + (available_height - row_height) / row_step, 1, MENU_COUNT);
    int first = SDL_clamp(overlay.first_visible_row, overlay.selection - visible_rows + 1, overlay.selection);
    first = SDL_clamp(first, 0, MENU_COUNT - visible_rows);
    overlay.first_visible_row = first;

    for (int i = first; i < first + visible_rows; ++i) {
        struct label *label = &overlay.items[i];
        bool selected = i == overlay.selection;
        SDL_Color color = selected ? overlay.highlighted_text : overlay.text;
        int label_width = prepare_label(label, overlay.font, menu_items[i], color);
        SDL_Rect row = { pad, first_row_y + row_step * (i - first), width - 2 * pad, row_height };
        int right_pad = pad / 2;
        if (i == MENU_MOUSE || i == MENU_MOUSE_SPEED || i == MENU_STATS) {
            const char *value = stats_positions[overlay.stats_position];
            struct label *value_label = &overlay.stats_position_value;
            if (i == MENU_MOUSE) {
                value = overlay.mouse ? "On" : "Off";
                value_label = &overlay.mouse_value;
            } else if (i == MENU_MOUSE_SPEED) {
                value = mouse_speeds[overlay.mouse_speed].label;
                value_label = &overlay.mouse_speed_value;
            }
            char arrows[24];
            if (selected) {
                draw_pill(row, overlay.background);
                snprintf(arrows, sizeof(arrows), "< %s >", value);
                value = arrows;
            }
            int value_w = prepare_label(value_label, overlay.small_font, value, overlay.text);
            draw_label(value_label, (SDL_Rect){ row.x + row.w - right_pad - value_w,
                row.y, value_w, row.h }, false);
            row.w -= value_w + pad;
        }
        if (selected) {
            SDL_Rect pill = { row.x, row.y, SDL_min(row.w, label_width + pad), row.h };
            draw_pill(pill, overlay.highlight);
        }
        row.x += right_pad;
        row.w -= pad;
        draw_label(label, row, false);
    }

    if (visible_rows < MENU_COUNT) {
        int track_height = (visible_rows - 1) * row_step + row_height;
        SDL_Rect scrollbar = { width - pad / 2, first_row_y, SDL_max(2, pad / 6), track_height };
        draw_pill(scrollbar, overlay.background);
        scrollbar.h = track_height * visible_rows / MENU_COUNT;
        scrollbar.y += (track_height - scrollbar.h) * first / (MENU_COUNT - visible_rows);
        SDL_Color thumb = overlay.text;
        thumb.a = 170;
        draw_pill(scrollbar, thumb);
    }
}

static void draw_keyboard(int width, int height, int pad)
{
    int row_height = height / 11;
    int top = height - 6 * row_height - pad;
    for (int y = 0; y < KEY_ROWS; ++y) {
        int columns = y == KEY_ROWS - 1 ? 5 : KEY_COLS;
        int step = (width - 2 * pad) / columns;
        for (int x = 0; x < columns; ++x) {
            struct label *label = &overlay.items[y * KEY_COLS + x];
            char character[] = { keyboard_character(keys[y][x][0]), '\0' };
            const char *text = y == KEY_ROWS - 1 ? keys[y][x] : character;
            bool selected = x == overlay.column && y == overlay.row;
            SDL_Rect key = { pad + x * step + 3, top + y * row_height + 2, step - 6, row_height - 4 };
            if (selected)
                draw_pill(key, overlay.highlight);
            prepare_label(label, y == KEY_ROWS - 1 ? overlay.small_font : overlay.font,
                          text, selected ? overlay.highlighted_text : overlay.text);
            draw_label(label, key, true);
        }
    }
}

static int draw_status(int right, int y, int height, int inset)
{
    int clock_w = 0, battery_w = 0;
    int battery_percent = overlay.battery_percent;
    const int icon_w = height / 2;
    const int icon_gap = inset / 2;
    if (overlay.clock_text[0])
        clock_w = prepare_label(&overlay.clock, overlay.small_font, overlay.clock_text, overlay.text);
    if (battery_percent >= 0 && battery_percent <= 100) {
        char percent[8];
        snprintf(percent, sizeof(percent), "%d%%", battery_percent);
        battery_w = prepare_label(&overlay.battery, overlay.small_font, percent, overlay.text)
                    + icon_w + icon_gap;
    }
    if (!clock_w && !battery_w)
        return 0;

    int width = 2 * inset + clock_w + battery_w + (clock_w && battery_w ? inset : 0);
    int x = right - width + inset;
    draw_pill((SDL_Rect){ right - width, y, width, height }, overlay.background);
    if (battery_w) {
        int icon_h = height / 4;
        SDL_Rect shell = { x, y + (height - icon_h) / 2, icon_w - 3, icon_h };
        SDL_Rect cap = { x + shell.w, shell.y + icon_h / 4, 3, icon_h / 2 };
        SDL_Rect fill = { x + 2, shell.y + 2, (shell.w - 4) * battery_percent / 100, icon_h - 4 };
        draw_color(overlay.text);
        SDL_RenderDrawRect(overlay.renderer, &shell);
        SDL_RenderFillRect(overlay.renderer, &cap);
        if (fill.w > 0)
            SDL_RenderFillRect(overlay.renderer, &fill);
        draw_label(&overlay.battery, (SDL_Rect){ x + icon_w + icon_gap, y,
            battery_w - icon_w - icon_gap, height }, false);
        x += battery_w + inset;
    }
    if (clock_w)
        draw_label(&overlay.clock, (SDL_Rect){ x, y, clock_w, height }, false);
    return width;
}

static void draw_title(const char *title, int x, int y, int height, int width, int inset)
{
    int max_text = width - 2 * inset;
    if (max_text <= 0)
        return;
    if (overlay.last_title != title || overlay.title_max_width != max_text) {
        char fitted[sizeof(overlay.title.text)];
        size_t length = SDL_min(strlen(title), sizeof(fitted) - 4);
        while (true) {
            while (length && ((unsigned char)title[length] & 0xc0) == 0x80)
                --length;
            snprintf(fitted, sizeof(fitted), "%.*s%s", (int)length, title, title[length] ? "..." : "");
            int measured = 0;
            if (TTF_SizeUTF8(overlay.font, fitted, &measured, NULL) != 0 ||
                measured <= max_text || length == 0)
                break;
            --length;
        }
        prepare_label(&overlay.title, overlay.font, fitted, overlay.text);
        overlay.last_title = title;
        overlay.title_max_width = max_text;
    }

    int title_w = SDL_min(overlay.title.w, max_text) + 2 * inset;
    const int border = 2;
    draw_pill((SDL_Rect){ x, y, title_w, height }, overlay.accent);
    draw_pill((SDL_Rect){ x + border, y + border, title_w - 2 * border,
        height - 2 * border }, overlay.background);
    draw_label(&overlay.title, (SDL_Rect){ x + inset, y, title_w - 2 * inset, height }, false);
}

static int draw_prompt(enum prompt_item prompt, int anchor, int y, int height, bool right)
{
    static const char *const glyphs[PROMPT_COUNT] = { "B", "A", "< >" };
    static const char *const captions[PROMPT_COUNT] = { "BACK", "OKAY", "CHANGE" };
    struct label *key = &overlay.prompts[prompt].key;
    struct label *caption = &overlay.prompts[prompt].caption;
    int glyph_w = prepare_label(key, overlay.small_font, glyphs[prompt], overlay.highlighted_text);
    int text_w = prepare_label(caption, overlay.small_font, captions[prompt], overlay.text);
    int gap = height / 7;
    int badge_h = height - 2 * gap;
    int badge_w = SDL_max(badge_h, glyph_w + gap);
    int width = badge_w + text_w + 4 * gap;
    int x = right ? anchor - width : anchor;
    draw_pill((SDL_Rect){ x, y, width, height }, overlay.background);
    SDL_Rect badge = { x + gap, y + gap, badge_w, badge_h };
    draw_pill(badge, overlay.highlight);
    draw_label(key, badge, true);
    draw_label(caption, (SDL_Rect){ x + badge_w + 2 * gap, y, text_w, height }, false);
    return width;
}

void stream_overlay_draw(void)
{
    if (!stream_overlay_visible()) {
        overlay.dirty = false;
        draw_hardware_indicator();
        return;
    }
    stream_overlay_status_tick(SDL_GetTicks64());
    overlay.dirty = false;
    SDL_Renderer *renderer = overlay.renderer;
    int width, height;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0)
        return;
    SDL_Color previous_color;
    SDL_BlendMode previous_blend;
    SDL_GetRenderDrawColor(renderer, &previous_color.r, &previous_color.g,
                           &previous_color.b, &previous_color.a);
    SDL_GetRenderDrawBlendMode(renderer, &previous_blend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_Color shade = overlay.background;
    shade.a = 155;
    draw_color(shade);
    SDL_RenderFillRect(renderer, NULL);

    const char *title = overlay.view == OVERLAY_KEYBOARD ? "Keyboard" : getenv("MOONLIGHT_OVERLAY_APP");
    int pad = height / 20;
    int header_h = height / 10;
    int status_w = overlay.indicator != INDICATOR_HIDDEN ? INDICATOR_WIDTH :
                   draw_status(width - pad, pad, header_h, pad / 2);
    int title_w = width - 2 * pad - status_w - (status_w ? pad / 2 : 0);
    draw_title(title && *title ? title : "Moonlight", pad, pad, header_h, title_w, pad / 2);

    int footer_h = height / 11;
    int footer_y = height - pad - footer_h;
    if (overlay.view == OVERLAY_KEYBOARD)
        draw_keyboard(width, height, pad);
    else
        draw_menu(width, height, pad, footer_y);

    int okay_w = draw_prompt(PROMPT_OKAY, width - pad, footer_y, footer_h, true);
    draw_prompt(PROMPT_BACK, width - pad - okay_w - pad / 3, footer_y, footer_h, true);
    if (overlay.view == OVERLAY_MENU &&
        (overlay.selection == MENU_MOUSE || overlay.selection == MENU_MOUSE_SPEED || overlay.selection == MENU_STATS))
        draw_prompt(PROMPT_CHANGE, pad, footer_y, footer_h, false);

    draw_color(previous_color);
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
    draw_hardware_indicator();
}
