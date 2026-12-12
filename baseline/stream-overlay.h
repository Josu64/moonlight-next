#ifndef MOONLIGHT_STREAM_OVERLAY_H
#define MOONLIGHT_STREAM_OVERLAY_H

#include <stdbool.h>
#include <SDL.h>

enum stream_stats_position { STREAM_STATS_OFF, STREAM_STATS_TOP, STREAM_STATS_BOTTOM, STREAM_STATS_COUNT };

void stream_overlay_init(SDL_Renderer *renderer);
void stream_overlay_destroy(void);
bool stream_overlay_enabled(void);
bool stream_overlay_visible(void);
bool stream_overlay_mouse_mode(void);
int stream_overlay_mouse_speed_percent(void);
int stream_overlay_take_mouse_speed(void);
void stream_overlay_save_mouse_speed(int speed);
void stream_overlay_toggle(void);
void stream_overlay_open_keyboard(bool return_to_menu);
void stream_overlay_toggle_mouse(void);
void stream_overlay_show_hardware_indicator(bool brightness);
void stream_overlay_release_hardware_indicator(void);
bool stream_overlay_navigate(SDL_GameControllerButton button);
bool stream_overlay_needs_redraw(void);
Uint64 stream_overlay_status_tick(Uint64 now);
void stream_overlay_draw(void);
enum stream_stats_position stream_overlay_stats_position(void);
bool stream_overlay_update_stats(bool fps_known, unsigned received, unsigned presented,
                                 bool rtt_known, unsigned rtt,
                                 bool video_known, unsigned video_ms, bool unstable);
void stream_overlay_draw_stats(enum stream_stats_position position);

#endif
