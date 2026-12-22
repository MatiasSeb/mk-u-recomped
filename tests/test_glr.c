// GPU renderer: a framebuffer drawn on the GPU and then used as a texture (the fighters' shadows), and one
// the game overwrites in VRAM (movies).
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "gpu/glr.h"
#include "win/gl_win.h"

enum { A = 0x040CE000, B = 0x04000000 };
static int fails;
uint8_t *g_mem;  // win.c maps guest memory; unused here

static void state(uint32_t fb, uint32_t serial) {
    GlrState s;
    memset(&s, 0, sizeof s);
    s.fb = fb;
    s.sx2 = 479;
    s.sy2 = 271;
    s.tex_serial = serial;
    s.tex_func = 3;  // replace, with the texture's alpha
    s.tex_rgba = 1;
    s.tex_clamp_u = s.tex_clamp_v = 1;
    glr_state(&s);
}

static void rect(float x0, float y0, float x1, float y1, uint32_t color) {
    static const int cx[6] = {0, 1, 0, 1, 1, 0}, cy[6] = {0, 0, 1, 0, 1, 1};
    GlrVtx *v = glr_vertices(GLR_TRIANGLES, 6);
    for (int i = 0; i < 6; i++) {
        v[i].x = (cx[i] ? x1 : x0) / 256.f - 1.f;
        v[i].y = (cy[i] ? y1 : y0) / 256.f - 1.f;
        v[i].z = 0.f;
        v[i].w = 1.f;
        v[i].u = (float)cx[i];
        v[i].v = (float)cy[i];
        memcpy(v[i].c, &color, 4);
    }
}

static uint32_t px[480 * 4 * 272 * 4];
static int scale;

static void expect(const char *what, uint32_t fb, int x, int y, uint32_t want) {
    if (!glr_read_fb(fb, px, &scale)) {
        printf("%s: no framebuffer\n", what);
        fails++;
        return;
    }
    uint32_t got = px[y * scale * 480 * scale + x * scale];
    for (int k = 0; k < 32; k += 8) {
        int d = (int)(got >> k & 255) - (int)(want >> k & 255);
        if (d < -1 || d > 1) {
            printf("%s (%dx) at %d,%d: got %08x, want %08x\n", what, scale, x, y, got, want);
            fails++;
            return;
        }
    }
}

static void run(int s) {
    glr_set_scale(s);
    // A: red on top, blue below; 64x64, and rubbish next to it that must not get in
    state(A, 0);
    rect(0, 0, 64, 32, 0xFF0000FF);
    rect(0, 32, 64, 64, 0xFFFF0000);
    rect(64, 0, 128, 128, 0xFF00FF00);
    glr_fb_texture(1000, A, 64, 64, 0, 0);
    glr_fb_texture(1001, A, 64, 64, 0, 1);
    // drawing on A after the copy must not change it
    state(A, 0);
    rect(0, 0, 64, 64, 0xFFFFFFFF);
    state(B, 1000);
    rect(100, 100, 228, 228, 0);
    state(B, 1001);
    rect(300, 100, 364, 164, 0);
    glr_list_end();
    glr_execute();
    expect("copy, top", B, 101, 101, 0xFF0000FF);
    expect("copy, bottom right", B, 226, 226, 0xFFFF0000);
    expect("565 read as 5551, red", B, 310, 110, 0x000000FF);
    expect("565 read as 5551, blue", B, 310, 150, 0xFFF70000);  // 0xF800: b = 30/31, a = 1
    expect("source", A, 10, 10, 0xFFFFFFFF);
    // the same texture again, updated
    glr_fb_texture(1000, A, 64, 64, 0, 0);
    state(B, 1000);
    rect(100, 100, 228, 228, 0);
    glr_list_end();
    glr_execute();
    expect("updated copy", B, 101, 101, 0xFFFFFFFF);
    glr_free_texture(1000);
    glr_free_texture(1001);
    glr_list_end();
    glr_execute();
}

// Movies are copied straight into the displayed framebuffer: what was drawn before must not cover them.
static void vram_newer(void) {
    state(A, 0);
    rect(0, 0, 64, 64, 0xFF0000FF);
    state(B, 0);
    rect(0, 0, 64, 64, 0xFF0000FF);
    glr_list_end();
    glr_execute();
    glr_fb_vram_newer(A);
    if (glr_read_fb(A, px, &scale) || glr_present(A, 0, 0, 64, 64)) {
        puts("overwritten in VRAM: the old drawing is still shown");
        fails++;
    }
    expect("another framebuffer", B, 10, 10, 0xFF0000FF);
    // drawn again: over the picture VRAM held
    static uint32_t movie[480 * 272];
    for (int i = 0; i < 480 * 272; i++) movie[i] = 0xFF00FF00;
    glr_fb_init(A, 480, 272, movie);
    state(A, 0);
    rect(0, 0, 32, 32, 0xFFFF0000);
    glr_list_end();
    glr_execute();
    expect("drawn over the movie", A, 10, 10, 0xFFFF0000);
    expect("movie", A, 50, 50, 0xFF00FF00);
}

int main(void) {
    SDL_SetMainReady();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_Window *w = NULL;
    if (!SDL_Init(SDL_INIT_VIDEO)) w = SDL_CreateWindow("t", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!w || !SDL_GL_CreateContext(w)) {
        printf("glr: skipped, no OpenGL 3.3 (%s)\n", SDL_GetError());
        return 0;
    }
    if (!gl_win_load() || !glr_init(0)) return 1;
    run(1);
    run(2);
    vram_newer();
    GLenum e = glGetError();
    if (e) {
        printf("GL error %x\n", e);
        fails++;
    }
    puts(fails ? "glr: FAILED" : "glr: ok");
    return fails != 0;
}
