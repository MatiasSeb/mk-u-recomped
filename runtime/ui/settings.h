// Picture and sound settings, shared by the game (F1) and the launcher: one key=value per line in ms0/tkdr-video.cfg,
// which RecompLauncher edits too (recomplauncher.json). Files from v0.1.0 hold everything in one line.
#pragma once
#include <stdio.h>
#include <string.h>

typedef struct {
    int scale;       // internal resolution, 1-4 times 480x272
    int gpu;         // 0 = software renderer
    int fullscreen;
    int display;     // monitor the window opens on, 0 = the main one
    int width;       // window width; the height follows the PSP picture
    int volume;      // 0-100
    int fps;         // counter on screen (F2)
} Settings;

#define SETTINGS_FILE "ms0/tkdr-video.cfg"
#define SETTINGS_DEFAULTS {1, 1, 0, 0, 960, 100, 0}

static inline int settings_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Missing file or keys (files from before a setting existed) keep what `s` already holds.
static inline void settings_load(Settings *s, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char w[64];
    while (fscanf(f, "%63s", w) == 1) {
        char *eq = strchr(w, '=');
        int v;
        if (!eq || sscanf(eq + 1, "%d", &v) != 1) continue;
        *eq = 0;
        if (!strcmp(w, "scale")) s->scale = settings_clamp(v, 1, 4);
        else if (!strcmp(w, "gpu")) s->gpu = v != 0;
        else if (!strcmp(w, "fullscreen")) s->fullscreen = v != 0;
        else if (!strcmp(w, "display")) s->display = settings_clamp(v, 0, 15);
        else if (!strcmp(w, "width")) s->width = settings_clamp(v, 480, 7680);
        else if (!strcmp(w, "volume")) s->volume = settings_clamp(v, 0, 100);
        else if (!strcmp(w, "fps")) s->fps = v != 0;
    }
    fclose(f);
}

static inline int settings_save(const Settings *s, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "scale=%d\ngpu=%d\nfullscreen=%d\ndisplay=%d\nwidth=%d\nvolume=%d\nfps=%d\n", s->scale, s->gpu, s->fullscreen,
            s->display, s->width, s->volume, s->fps);
    return fclose(f) == 0;
}
