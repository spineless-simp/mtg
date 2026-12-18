#include <SDL3/SDL.h>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#define REQUIRE(expr) do { if (!(expr)) { std::fprintf(stderr, "%s failed at %d: %s\n", #expr, __LINE__, SDL_GetError()); return 1; } } while(false)
int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    int count = 0;
    SDL_free(SDL_GetGamepads(&count));
    std::printf("SDL %d video=%s gamepads before test=%d\n", SDL_GetVersion(), SDL_GetCurrentVideoDriver(), count);
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = "Table probe";
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    auto id = SDL_AttachVirtualJoystick(&desc);
    REQUIRE(id);
    auto pad = SDL_OpenGamepad(id);
    REQUIRE(pad);
    auto joy = SDL_GetGamepadJoystick(pad);
    REQUIRE(joy);
    for (bool down : {true,false}) {
        REQUIRE(SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, down));
        REQUIRE(SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, down ? 24576 : 0));
        SDL_UpdateJoysticks();
        bool button = false, axis = false;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == (down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP)
                && ev.gbutton.which == id && ev.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) button = true;
            if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && ev.gaxis.which == id
                && ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX && ev.gaxis.value == (down ? 24576 : 0)) axis = true;
        }
        REQUIRE(axis && button);
        REQUIRE(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) == down);
    }
    SDL_CloseGamepad(pad);
    REQUIRE(SDL_DetachVirtualJoystick(id));
    std::puts("PASS virtual south press/release and left stick excursion/return");
    for (auto [w,h] : {std::pair{1280,800},std::pair{1920,1080}}) {
        auto window = SDL_CreateWindow("Hidden shape probe", w,h, SDL_WINDOW_HIDDEN);
        REQUIRE(window);
        auto renderer = SDL_CreateRenderer(window,nullptr);
        REQUIRE(renderer);
        if (SDL_GL_GetCurrentContext()) {
            auto query = reinterpret_cast<const char *(*)(unsigned)>(SDL_GL_GetProcAddress("glGetString"));
            if (query) std::printf("GL renderer %s version %s\n",query(0x1F01),query(0x1F02));
        }
        std::vector<double> times;
        for (int frame=-30;frame<240;frame++) {
            auto begin = SDL_GetTicksNS();
            SDL_PumpEvents();
            SDL_SetRenderDrawColor(renderer,15,40,32,255);
            REQUIRE(SDL_RenderClear(renderer));
            for (int i=0;i<60;++i) {
                SDL_FRect card{(i%12+0.05f)*w/12, (i/12+0.05f)*h/5 + float(std::sin(frame*.05+i)*4), w*.073f,h*.18f};
                SDL_SetRenderDrawColor(renderer,230,220,190,255);
                REQUIRE(SDL_RenderFillRect(renderer,&card));
                SDL_SetRenderDrawColor(renderer,120,80,30,255);
                REQUIRE(SDL_RenderRect(renderer,&card));
            }
            SDL_Rect sample{w/2,h/2,1,1};
            auto pixel = SDL_RenderReadPixels(renderer,&sample);
            REQUIRE(pixel);
            SDL_DestroySurface(pixel);
            REQUIRE(SDL_RenderPresent(renderer));
            if(frame>=0) times.push_back((SDL_GetTicksNS()-begin)/1e6);
        }
        std::sort(times.begin(),times.end());
        std::printf("%dx%d %s 240 frames mean=%.3f ms p95=%.3f ms p99=%.3f ms worst=%.3f ms\n",w,h,SDL_GetRendererName(renderer),std::accumulate(times.begin(),times.end(),0.)/times.size(),times[227],times[237],times.back());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
    }
    SDL_Quit();
}
