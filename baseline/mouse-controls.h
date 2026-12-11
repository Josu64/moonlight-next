#ifndef MOONLIGHT_MOUSE_CONTROLS_H
#define MOONLIGHT_MOUSE_CONTROLS_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

enum mouse_pointer { MOUSE_RIGHT_STICK, MOUSE_LEFT_STICK, MOUSE_DPAD };
enum mouse_click_buttons { MOUSE_SHOULDERS, MOUSE_FACE_BUTTONS };

struct mouse_controls {
    enum mouse_pointer pointer;
    enum mouse_click_buttons click_buttons;
    bool swap_clicks;
};

static inline struct mouse_controls load_mouse_controls(void)
{
    const char *path = getenv("MOONLIGHT_MOUSE_CONTROLS_FILE");
    FILE *input = path && *path ? fopen(path, "r") : NULL;
    if (!input)
        return (struct mouse_controls){0};

    unsigned int pointer, clicks, swap;
    char end;
    bool valid = fscanf(input, "v1\t%1u\t%1u\t%1u%c", &pointer, &clicks, &swap, &end) == 4 &&
                 end == '\n' && fgetc(input) == EOF && !ferror(input) &&
                 pointer <= MOUSE_DPAD && clicks <= MOUSE_FACE_BUTTONS &&
                 swap <= 1;
    fclose(input);
    return valid ? (struct mouse_controls){pointer, clicks, swap}
                 : (struct mouse_controls){0};
}

#endif
