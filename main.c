/* HATCHERY - loads firmwares onto a Behringer JT-4000 Micro from a TrimUI Brick Pro. This file: window and buttons.
 * D-pad scroll   A choose, send   B back   X get new ones */
#include <SDL.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "app.h"
#include "gfx.h"
#include "jt.h"
#include "log.h"
#include "version.h"

static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }

/* the Brick's pad, the same as in ROLL (A is the right-hand button), and a keyboard for the computer */
static int pad_btn(int s)
{
    switch (s) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return B_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return B_DOWN;
    case SDL_CONTROLLER_BUTTON_A: return B_B;
    case SDL_CONTROLLER_BUTTON_B: return B_A;
    case SDL_CONTROLLER_BUTTON_Y: return B_X;
    }
    return -1;
}
static int key_btn(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN;
    case SDLK_RETURN: return B_A; case SDLK_ESCAPE: return B_B; case SDLK_x: return B_X;
    }
    return -1;
}

int main(void)
{
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal); signal(SIGHUP, on_signal);
    signal(SIGPIPE, SIG_IGN);
    nlog_open("hatchery-log.txt");
    nlog("HATCHERY %s", VERSION);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) { nlog("SDL_Init: %s", SDL_GetError()); return 1; }
    SDL_Window *win = SDL_CreateWindow("HATCHERY", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, SW, SH, SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) win = SDL_CreateWindow("HATCHERY", 0, 0, SW, SH, 0);
    if (!win) { nlog("window: %s", SDL_GetError()); return 1; }
    SDL_ShowCursor(SDL_DISABLE);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SW, SH) : NULL;
    px = malloc(SW * SH * 4);
    if (!ren || !tex || !px) { nlog("picture: %s", SDL_GetError()); return 1; }
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
        else SDL_JoystickOpen(i);
    }
    app_start("firmwares");
    double last = -10, began = now_s();
    int settled = 0;
    while ((app_open() && !stop) || jt_busy()) {        /* whatever happens, a send is seen through to its end */
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int b = -1;
            if (e.type == SDL_QUIT) stop = 1;
            else if (e.type == SDL_CONTROLLERBUTTONDOWN) b = pad_btn(e.cbutton.button);
            else if (e.type == SDL_JOYBUTTONDOWN && !SDL_IsGameController(e.jbutton.which)) b = e.jbutton.button == 1 ? B_A : e.jbutton.button == 0 ? B_B : e.jbutton.button == 3 ? B_X : -1;
            else if (e.type == SDL_JOYHATMOTION && !SDL_IsGameController(e.jhat.which)) b = e.jhat.value & SDL_HAT_UP ? B_UP : e.jhat.value & SDL_HAT_DOWN ? B_DOWN : -1;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) b = key_btn(e.key.keysym.sym);
            if (b >= 0 && now_s() - last > .08) { last = now_s(); app_press(b); }
        }
        if (!settled && now_s() - began > 2) { settled = 1; unlink("trying"); }      /* a new version that gets this far is fine (see launch.sh) */
        app_tick();
        app_draw();
        SDL_UpdateTexture(tex, NULL, px, SW * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(40);
    }
    nlog("closed");
    nlog_close();
    SDL_Quit();
    return 0;
}
