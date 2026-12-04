#include "stream-overlay.h"

#include <Limelight.h>
#include <SDL_ttf.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum overlay_view { OVERLAY_HIDDEN, OVERLAY_MENU, OVERLAY_KEYBOARD };
enum menu_item { MENU_CONTINUE, MENU_MOUSE, MENU_MOUSE_SPEED, MENU_KEYBOARD, MENU_END, MENU_COUNT };
enum prompt_item { PROMPT_BACK, PROMPT_OKAY, PROMPT_CHANGE, PROMPT_COUNT };
enum { KEY_COLS = 10, KEY_ROWS = 5 };

static const char *const menu_items[MENU_COUNT] = {
    "Continue", "Mouse Mode", "Mouse Speed", "Keyboard", "End Session",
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
    struct label title, clock, battery, mouse_value, mouse_speed_value, items[KEY_ROWS * KEY_COLS];
    struct { struct label key, caption; } prompts[PROMPT_COUNT];
    Uint64 next_clock_ms, next_battery_ms;
    char clock_text[24];
    const char *last_title;
    enum overlay_view view;
    enum mouse_speed mouse_speed;
    int selection, column, row, battery_percent, title_max_width;
    bool mouse, mouse_speed_dirty, shift, dirty, ttf_started, clock_24h;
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

void stream_overlay_init(SDL_Renderer *renderer)
{
    const char *font = getenv("MOONLIGHT_OVERLAY_FONT");
    const char *theme = getenv("MOONLIGHT_OVERLAY_COLORS");
    const char *size = getenv("MOONLIGHT_OVERLAY_FONT_SIZE");
    unsigned text, highlight, selected, background, accent;
    int font_size = size ? atoi(size) : 0;
    if (!font || !theme || font_size < 8 || font_size > 72 ||
        sscanf(theme, "%6x %6x %6x %6x %6x", &text, &highlight, &selected, &background, &accent) != 5)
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
    overlay.battery_percent = -1;
    overlay.mouse_speed = load_mouse_speed();
    const char *clock_24h = getenv("MOONLIGHT_OVERLAY_CLOCK_24H");
    overlay.clock_24h = !clock_24h || strcmp(clock_24h, "0") != 0;
}

void stream_overlay_destroy(void)
{
    SDL_DestroyTexture(overlay.title.texture);
    SDL_DestroyTexture(overlay.clock.texture);
    SDL_DestroyTexture(overlay.battery.texture);
    SDL_DestroyTexture(overlay.mouse_value.texture);
    SDL_DestroyTexture(overlay.mouse_speed_value.texture);
    for (int i = 0; i < PROMPT_COUNT; ++i) {
        SDL_DestroyTexture(overlay.prompts[i].key.texture);
        SDL_DestroyTexture(overlay.prompts[i].caption.texture);
    }
    for (int i = 0; i < SDL_arraysize(overlay.items); ++i)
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

Uint64 stream_overlay_status_tick(Uint64 now)
{
    if (!stream_overlay_visible())
        return 0;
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
    return overlay.next_clock_ms;
}

void stream_overlay_toggle(void)
{
    overlay.view = stream_overlay_visible() ? OVERLAY_HIDDEN : OVERLAY_MENU;
    overlay.selection = MENU_CONTINUE;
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
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        if (overlay.selection == MENU_MOUSE)
            stream_overlay_toggle_mouse();
        else if (overlay.selection == MENU_MOUSE_SPEED) {
            int change = button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 1 : -1;
            overlay.mouse_speed = (overlay.mouse_speed + change + MOUSE_SPEED_COUNT) % MOUSE_SPEED_COUNT;
            overlay.mouse_speed_dirty = true;
        }
        break;
    case SDL_CONTROLLER_BUTTON_B:
        overlay.view = OVERLAY_HIDDEN;
        break;
    case SDL_CONTROLLER_BUTTON_A:
        switch (overlay.selection) {
        case MENU_CONTINUE:
        case MENU_MOUSE:
        case MENU_MOUSE_SPEED:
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

static void draw_menu(int width, int height, int pad)
{
    int row_height = height / 10;
    int row_step = height / 8;
    for (int i = 0; i < MENU_COUNT; ++i) {
        struct label *label = &overlay.items[i];
        bool selected = i == overlay.selection;
        SDL_Color color = selected ? overlay.highlighted_text : overlay.text;
        int label_width = prepare_label(label, overlay.font, menu_items[i], color);
        SDL_Rect row = { pad, pad + row_step * (i + 1) + pad / 2, width - 2 * pad, row_height };
        int right_pad = pad / 2;
        if (i == MENU_MOUSE || i == MENU_MOUSE_SPEED) {
            const char *value = i == MENU_MOUSE ? (overlay.mouse ? "On" : "Off") :
                                mouse_speeds[overlay.mouse_speed].label;
            char arrows[24];
            if (selected) {
                draw_pill(row, overlay.background);
                snprintf(arrows, sizeof(arrows), "< %s >", value);
                value = arrows;
            }
            struct label *value_label = i == MENU_MOUSE ? &overlay.mouse_value : &overlay.mouse_speed_value;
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
    int status_w = draw_status(width - pad, pad, header_h, pad / 2);
    int title_w = width - 2 * pad - status_w - (status_w ? pad / 2 : 0);
    draw_title(title && *title ? title : "Moonlight", pad, pad, header_h, title_w, pad / 2);

    if (overlay.view == OVERLAY_KEYBOARD)
        draw_keyboard(width, height, pad);
    else
        draw_menu(width, height, pad);

    int footer_h = height / 11;
    int footer_y = height - pad - footer_h;
    int okay_w = draw_prompt(PROMPT_OKAY, width - pad, footer_y, footer_h, true);
    draw_prompt(PROMPT_BACK, width - pad - okay_w - pad / 3, footer_y, footer_h, true);
    if (overlay.view == OVERLAY_MENU &&
        (overlay.selection == MENU_MOUSE || overlay.selection == MENU_MOUSE_SPEED))
        draw_prompt(PROMPT_CHANGE, pad, footer_y, footer_h, false);

    draw_color(previous_color);
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
}
