#ifndef MOONLIGHT_STREAM_OVERLAY_H
#define MOONLIGHT_STREAM_OVERLAY_H

#include <stdbool.h>
#include <SDL.h>

void stream_overlay_init(SDL_Renderer *renderer);
void stream_overlay_destroy(void);
bool stream_overlay_enabled(void);
bool stream_overlay_visible(void);
bool stream_overlay_mouse_mode(void);
int stream_overlay_mouse_speed_percent(void);
int stream_overlay_take_mouse_speed(void);
void stream_overlay_save_mouse_speed(int speed);
void stream_overlay_toggle(void);
void stream_overlay_toggle_mouse(void);
bool stream_overlay_navigate(SDL_GameControllerButton button);
bool stream_overlay_needs_redraw(void);
Uint64 stream_overlay_status_tick(Uint64 now);
void stream_overlay_draw(void);

#endif
