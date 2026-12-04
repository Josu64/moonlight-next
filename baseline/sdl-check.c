#include <SDL.h>
#include <stdio.h>

int main(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    SDL_DisplayMode mode;
    if (SDL_GetCurrentDisplayMode(0, &mode) != 0) {
        fprintf(stderr, "SDL_GetCurrentDisplayMode: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    printf("driver=%s mode=%dx%d refresh=%d controllers=%d\n",
           SDL_GetCurrentVideoDriver(), mode.w, mode.h, mode.refresh_rate,
           SDL_NumJoysticks());
    for (int index = 0; index < SDL_NumJoysticks(); ++index) {
        char guid[33];
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof(guid));
        printf("joystick=%s guid=%s mapped=%s\n", SDL_JoystickNameForIndex(index), guid,
               SDL_IsGameController(index) ? "yes" : "no");
    }
    SDL_Quit();
    return 0;
}
