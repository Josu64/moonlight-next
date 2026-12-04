#include "stream-overlay.h"

#include <Limelight.h>
#include <SDL_ttf.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum overlay_view { OVERLAY_HIDDEN, OVERLAY_MENU, OVERLAY_KEYBOARD, OVERLAY_END };
enum { KEY_COLS = 10, KEY_ROWS = 5 };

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
    SDL_Color text, highlight, highlighted_text, background;
    struct label title, footer, items[KEY_ROWS * KEY_COLS];
    enum overlay_view view;
    int selection, column, row;
    bool mouse, shift, dirty, ttf_started;
} overlay;

static SDL_Color rgb(unsigned value)
{
    return (SDL_Color){ value >> 16, value >> 8, value, 255 };
}

void stream_overlay_init(SDL_Renderer *renderer)
{
    const char *font = getenv("MOONLIGHT_OVERLAY_FONT");
    const char *theme = getenv("MOONLIGHT_OVERLAY_COLORS");
    const char *size = getenv("MOONLIGHT_OVERLAY_FONT_SIZE");
    unsigned text, highlight, selected, background;
    int font_size = size ? atoi(size) : 0;
    if (!font || !theme || font_size < 8 || font_size > 72 ||
        sscanf(theme, "%6x %6x %6x %6x", &text, &highlight, &selected, &background) != 4)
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
    overlay.background.a = 155;
}

void stream_overlay_destroy(void)
{
    SDL_DestroyTexture(overlay.title.texture);
    SDL_DestroyTexture(overlay.footer.texture);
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
bool stream_overlay_needs_redraw(void) { return overlay.dirty; }

void stream_overlay_toggle(void)
{
    overlay.view = stream_overlay_visible() ? OVERLAY_HIDDEN : OVERLAY_MENU;
    overlay.selection = 0;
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

// Returns true only when the end-session confirmation is accepted.
bool stream_overlay_navigate(SDL_GameControllerButton button)
{
    if (overlay.view == OVERLAY_KEYBOARD) {
        navigate_keyboard(button);
        return false;
    }
    int count = overlay.view == OVERLAY_END ? 2 : 4;
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        overlay.selection = (overlay.selection + count - 1) % count;
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        overlay.selection = (overlay.selection + 1) % count;
        break;
    case SDL_CONTROLLER_BUTTON_B:
        if (overlay.view == OVERLAY_END) {
            overlay.view = OVERLAY_MENU;
            overlay.selection = 3;
        } else {
            overlay.view = OVERLAY_HIDDEN;
        }
        break;
    case SDL_CONTROLLER_BUTTON_A:
        if (overlay.view == OVERLAY_END) {
            if (overlay.selection == 1)
                return true;
            overlay.view = OVERLAY_MENU;
            overlay.selection = 3;
        } else {
            switch (overlay.selection) {
            case 0: overlay.view = OVERLAY_HIDDEN; break;
            case 1: stream_overlay_toggle_mouse(); overlay.view = OVERLAY_HIDDEN; break;
            case 2:
                overlay.view = OVERLAY_KEYBOARD;
                overlay.row = 1;
                overlay.column = 0;
                overlay.shift = false;
                break;
            case 3: overlay.view = OVERLAY_END; overlay.selection = 0; break;
            }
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

static void draw_pill(SDL_Rect rect)
{
    int radius = rect.h / 2;
    draw_color(overlay.highlight);
    SDL_Rect center = { rect.x + radius, rect.y, rect.w - radius * 2, rect.h };
    SDL_RenderFillRect(overlay.renderer, &center);
    for (int y = 0; y < rect.h; ++y) {
        float dy = y + 0.5f - radius;
        int edge = (int)sqrtf(radius * radius - dy * dy);
        int left = rect.x + radius;
        int right = rect.x + rect.w - radius - 1;
        SDL_RenderDrawLine(overlay.renderer, left - edge, rect.y + y, left, rect.y + y);
        SDL_RenderDrawLine(overlay.renderer, right, rect.y + y, right + edge, rect.y + y);
    }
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
    if (!label->texture)
        return;
    int width = SDL_min(label->w, area.w);
    SDL_Rect source = { 0, 0, width, label->h };
    SDL_Rect output = { area.x + (centered ? (area.w - width) / 2 : 0),
        area.y + (area.h - label->h) / 2, width, label->h };
    SDL_RenderCopy(overlay.renderer, label->texture, &source, &output);
}

static void draw_menu(int width, int height, int pad)
{
    const char *items[] = { "Continue", overlay.mouse ? "Mouse Mode: On" : "Mouse Mode: Off",
                            "Keyboard", "End Session" };
    const char *confirm[] = { "Cancel", "End Session" };
    bool ending = overlay.view == OVERLAY_END;
    int row_height = height / 10;
    for (int i = 0; i < (ending ? 2 : 4); ++i) {
        struct label *label = &overlay.items[i];
        bool selected = i == overlay.selection;
        SDL_Color color = selected ? overlay.highlighted_text : overlay.text;
        int label_width = prepare_label(label, overlay.font, ending ? confirm[i] : items[i], color);
        SDL_Rect row = { pad, pad + row_height * (i + 1), width - 2 * pad, row_height };
        if (selected) {
            SDL_Rect pill = { row.x, row.y + 2, SDL_min(row.w, label_width + pad), row.h - 4 };
            draw_pill(pill);
        }
        row.x += pad / 2;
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
                draw_pill(key);
            prepare_label(label, y == KEY_ROWS - 1 ? overlay.small_font : overlay.font,
                          text, selected ? overlay.highlighted_text : overlay.text);
            draw_label(label, key, true);
        }
    }
}

void stream_overlay_draw(void)
{
    overlay.dirty = false;
    if (!stream_overlay_visible())
        return;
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
    draw_color(overlay.background);
    SDL_RenderFillRect(renderer, NULL);

    const char *title = overlay.view == OVERLAY_KEYBOARD ? "Keyboard" :
                        overlay.view == OVERLAY_END ? "End the session on the PC?" :
                        getenv("MOONLIGHT_OVERLAY_APP");
    int pad = height / 20;
    int row_height = height / 10;
    prepare_label(&overlay.title, overlay.font, title && *title ? title : "Moonlight", overlay.text);
    draw_label(&overlay.title, (SDL_Rect){ pad, pad, width - 2 * pad, row_height }, false);
    prepare_label(&overlay.footer, overlay.small_font, "B Back     A OK", overlay.text);
    draw_label(&overlay.footer, (SDL_Rect){ width - pad - overlay.footer.w,
        height - pad - row_height, overlay.footer.w, row_height }, false);
    if (overlay.view == OVERLAY_KEYBOARD)
        draw_keyboard(width, height, pad);
    else
        draw_menu(width, height, pad);

    draw_color(previous_color);
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
}
