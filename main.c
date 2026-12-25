/* HATCHERY - loads firmwares onto a Behringer JT-4000 Micro from a TrimUI Brick Pro. This file: window and buttons.
 * D-pad scroll   A choose, send   B back   X get new ones   Y the workshop (shop.c) */
#include <SDL.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "app.h"
#include "gfx.h"
#include "jt.h"
#include "log.h"
#include "shop.h"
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
    case SDL_CONTROLLER_BUTTON_X: return B_Y;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return B_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return B_RIGHT;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return B_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return B_R1;
    case SDL_CONTROLLER_BUTTON_BACK: return B_SELECT;
    case SDL_CONTROLLER_BUTTON_START: return B_START;
    }
    return -1;
}
static int key_btn(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN;
    case SDLK_RETURN: return B_A; case SDLK_ESCAPE: return B_B; case SDLK_x: return B_X;
    case SDLK_y: return B_Y; case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT; case SDLK_1: return B_L1; case SDLK_2: return B_R1;
    case SDLK_3: return B_L2; case SDLK_4: return B_R2; case SDLK_s: return B_SELECT; case SDLK_p: return B_START;
    }
    return -1;
}

/* the workshop's sound. The speaker is only open while you're in there */
static SDL_AudioDeviceID speaker;
static void sound(void *u, Uint8 *out, int bytes) { (void)u; ws_audio((int16_t *)out, bytes / 2); }
static void listen(int on)
{
    static int tried;
    if (!on) { if (speaker) { SDL_CloseAudioDevice(speaker); speaker = 0; } tried = 0; return; }
    if (speaker || tried) return;
    tried = 1;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO)) { nlog("sound: %s", SDL_GetError()); ws_silent(1); return; }
    SDL_AudioSpec want = { .freq = 32000, .format = AUDIO_S16SYS, .channels = 1, .samples = 1024, .callback = sound }, got;
    speaker = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    nlog("sound: %s", speaker ? SDL_GetCurrentAudioDriver() : SDL_GetError());
    ws_silent(!speaker);
    if (speaker) SDL_PauseAudioDevice(speaker, 0);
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
    int settled = 0, down = -1, trig[2] = { 0, 0 };
    double again = 0;
    while ((app_open() && !stop) || jt_busy()) {        /* whatever happens, a send is seen through to its end */
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int b = -1;
            if (e.type == SDL_QUIT) stop = 1;
            else if (e.type == SDL_CONTROLLERBUTTONDOWN) b = pad_btn(e.cbutton.button);
            else if (e.type == SDL_CONTROLLERAXISMOTION && e.caxis.axis >= SDL_CONTROLLER_AXIS_TRIGGERLEFT && e.caxis.axis <= SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                int r = e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT, on = e.caxis.value > 12000;
                if (on && !trig[r]) b = r ? B_R2 : B_L2;
                if (!on && trig[r]) down = -1;
                trig[r] = on;
            }
            else if (e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_JOYBUTTONUP || e.type == SDL_KEYUP || (e.type == SDL_JOYHATMOTION && !e.jhat.value)) down = -1;
            else if (e.type == SDL_JOYBUTTONDOWN && !SDL_IsGameController(e.jbutton.which)) b = e.jbutton.button == 1 ? B_A : e.jbutton.button == 0 ? B_B : e.jbutton.button == 3 ? B_X : e.jbutton.button == 2 ? B_Y : -1;
            else if (e.type == SDL_JOYHATMOTION && !SDL_IsGameController(e.jhat.which)) b = e.jhat.value & SDL_HAT_UP ? B_UP : e.jhat.value & SDL_HAT_DOWN ? B_DOWN : e.jhat.value & SDL_HAT_LEFT ? B_LEFT : e.jhat.value & SDL_HAT_RIGHT ? B_RIGHT : -1;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) b = key_btn(e.key.keysym.sym);
            if (b >= 0 && now_s() - last > .08) { last = now_s(); app_press(b); down = b; again = last + .4; }
        }
        if (down >= 0 && now_s() > again && app_repeats(down)) { again = now_s() + .07; app_press(down); }
        listen(app_screen() == S_SHOP);
        if (!settled && now_s() - began > 2) { settled = 1; unlink("trying"); }      /* a new version that gets this far is fine (see launch.sh) */
        app_tick();
        app_draw();
        SDL_UpdateTexture(tex, NULL, px, SW * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(40);
    }
    listen(0);
    if (app_screen() == S_SHOP) ws_save();
    nlog("closed");
    nlog_close();
    SDL_Quit();
    return 0;
}
