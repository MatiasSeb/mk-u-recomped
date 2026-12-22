// The analog stick, through a virtual SDL gamepad: Konquest cannot be walked without it.
#define SDL_MAIN_HANDLED
#include "ui/input.h"

#include <cstdio>
#include <cstdlib>

extern "C" void web_persist(void) {}

static void check(bool ok, const char *what) {
    if (ok) return;
    fprintf(stderr, "FAIL: %s\n", what);
    exit(1);
}

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    check(SDL_Init(SDL_INIT_GAMECONTROLLER) == 0, SDL_GetError());
    int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                          SDL_CONTROLLER_BUTTON_MAX, 0);
    check(index >= 0, SDL_GetError());
    input_defaults();
    input_device_added(index);
    g_input.active_device = g_devices[0].guid;  // ignore whatever else is plugged in
    SDL_Joystick *joy = g_devices[0].joy;

    uint8_t x, y;
    auto push = [&](int ax, int ay) {
        SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, (Sint16)ax);
        SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTY, (Sint16)ay);
        SDL_GameControllerUpdate();
        input_stick(&x, &y);
    };
    int dz = g_input.axis_deadzone;
    push(0, 0);
    check(x == 128 && y == 128, "centred at rest");
    push(dz, -dz);
    check(x == 128 && y == 128, "nothing inside the deadzone");
    push(-32768, -32768);
    check(x == 0 && y == 0, "full up-left");
    push(32767, 32767);
    check(x == 255 && y == 255, "full down-right");
    check(input_poll() == 0, "the stick does not press the D-pad");
    push((dz + 32767) / 2, 0);
    check(x > 185 && x < 199 && y == 128, "half way past the deadzone is half speed");

    push(0, 0);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_DPAD_UP, 1);
    SDL_GameControllerUpdate();
    input_stick(&x, &y);
    check(input_poll() == 0x10 && x == 128 && y == 128, "the D-pad does not push the stick");
    puts("input: ok");
}
