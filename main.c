// Flappy Bird (SDL2 + SDL_ttf) — single file, centered text (no overlap)
//
// Features: multiple pipes, scoring, states, restart, VSYNC, tuned physics,
//           real text HUD ("FLAPPY C", "GAME OVER", numeric score/best).
#define SDL_MAIN_HANDLED

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------- Types ----------
typedef struct { float x, y, w, h; } RectF;
typedef enum { STATE_MENU, STATE_PLAYING, STATE_GAMEOVER } GameState;
typedef struct { RectF top, bot; float gap, center; bool scored; } PipePair;

// ---------- Constants ----------
#define PIPE_COUNT      5
#define PIPE_SPACING    300.0f
#define PIPE_WIDTH      60.0f
#define SCREEN_W        480
#define SCREEN_H        640
#define FONT_PATH       "DejaVuSans.ttf" // place a TTF next to the binary

// World tuning
static const float gravity      = 1000.0f;   // px/s^2
static const float flap_imp     = -400.0f;   // px/s
static const float pipe_speed   = -200.0f;   // px/s (left)
static const float gap_min      = 120.0f;    // min vertical gap
static const float gap_max      = 160.0f;    // max vertical gap
static const float top_overdraw = 700.0f;    // tall top pipe for seamless look

// ---------- Helpers ----------
static inline float frand(float a, float b){ return a + (float)rand()/RAND_MAX*(b-a); }
static bool aabb(SDL_Rect a, SDL_Rect b){
    return !(a.x+a.w <= b.x || b.x+b.w <= a.x || a.y+a.h <= b.y || b.y+b.h <= a.y);
}

// text render helper
static SDL_Rect renderText(SDL_Renderer* r, TTF_Font* font, const char* msg, SDL_Color col, int x, int y) {
    SDL_Rect dst = {0,0,0,0};
    if (!font || !msg || !*msg) return dst;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, msg, col);
    if (!surf) return dst;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(r, surf);
    if (!tex) { SDL_FreeSurface(surf); return dst; }
    dst.x = x; dst.y = y; dst.w = surf->w; dst.h = surf->h;
    SDL_FreeSurface(surf);
    SDL_RenderCopy(r, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
    return dst;
}

// measure text without rendering (prevents overlap/double-draw hacks)
static int textSize(TTF_Font* font, const char* s, int* w, int* h) {
    if (!font || !s) return -1;
    return TTF_SizeUTF8(font, s, w, h);
}

// forward decl
static void init_pair(int i, float x, PipePair* pipesArr);

// pipe init
static void init_pair(int i, float x, PipePair* pipesArr) {
    float gap    = frand(gap_min, gap_max);
    float center = frand(160.0f, SCREEN_H - 160.0f);
    float top_h  = center - gap*0.5f;
    float bot_y  = center + gap*0.5f;
    float bot_h  = SCREEN_H - bot_y;

    pipesArr[i].gap = gap;
    pipesArr[i].center = center;
    pipesArr[i].scored = false;

    pipesArr[i].top.x = x;
    pipesArr[i].top.y = -(top_overdraw - top_h);
    pipesArr[i].top.w = PIPE_WIDTH;
    pipesArr[i].top.h = top_overdraw;

    pipesArr[i].bot.x = x;
    pipesArr[i].bot.y = bot_y;
    pipesArr[i].bot.w = PIPE_WIDTH;
    pipesArr[i].bot.h = bot_h;
}

// ---------- Main ----------
int main(int argc, char* argv[])
{
    // SDL init
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) return 1;
    if (TTF_Init() != 0) { SDL_Quit(); return 1; }

    SDL_Window* win = SDL_CreateWindow("Flappy C",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN);
    SDL_Renderer* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!r){ SDL_DestroyWindow(win); TTF_Quit(); SDL_Quit(); return 1; }

    // Fonts
    TTF_Font* fontHUD   = TTF_OpenFont(FONT_PATH, 24);
    TTF_Font* fontTitle = TTF_OpenFont(FONT_PATH, 38);
    if (!fontHUD || !fontTitle) {
        fprintf(stderr, "Warning: failed to load %s, text will not render.\n", FONT_PATH);
    }

    // RNG
    srand((unsigned)time(NULL));

    // Bird
    RectF bird = { SCREEN_W*0.25f, SCREEN_H*0.5f, 34.0f, 24.0f };
    float vy = 0.0f;

    // Pipes
    PipePair pipes[PIPE_COUNT];
    for (int i=0; i<PIPE_COUNT; ++i) {
        float start_x = (float)SCREEN_W + i * PIPE_SPACING + 200.0f;
        init_pair(i, start_x, pipes);
    }

    // State
    GameState state = STATE_MENU;
    int score = 0, best = 0;

    // Timing
    Uint64 prev = SDL_GetPerformanceCounter();
    bool running = true;

    while (running) {
        // Input
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_ESCAPE) running = false;
                if (e.key.keysym.sym == SDLK_SPACE) {
                    if (state == STATE_MENU) {
                        bird.x = SCREEN_W*0.25f; bird.y = SCREEN_H*0.5f; vy = 0;
                        score = 0;
                        for (int i=0;i<PIPE_COUNT;i++){
                            float start_x = (float)SCREEN_W + i * PIPE_SPACING + 200.0f;
                            init_pair(i, start_x, pipes);
                        }
                        state = STATE_PLAYING;
                    } else if (state == STATE_PLAYING) {
                        vy = flap_imp;
                    } else if (state == STATE_GAMEOVER) {
                        bird.x = SCREEN_W*0.25f; bird.y = SCREEN_H*0.5f; vy = 0;
                        score = 0;
                        for (int i=0;i<PIPE_COUNT;i++){
                            float start_x = (float)SCREEN_W + i * PIPE_SPACING + 200.0f;
                            init_pair(i, start_x, pipes);
                        }
                        state = STATE_PLAYING;
                    }
                }
            }
        }

        // Timestep
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)(now - prev) / (float)SDL_GetPerformanceFrequency();
        if (dt > 0.033f) dt = 0.033f; // clamp (~30 FPS)
        prev = now;

        // Update
        if (state == STATE_PLAYING) {
            // bird
            vy += gravity * dt;
            bird.y += vy * dt;

            // pipes move
            for (int i=0;i<PIPE_COUNT;i++) {
                pipes[i].top.x += pipe_speed * dt;
                pipes[i].bot.x += pipe_speed * dt;
            }

            // scoring + recycle
            for (int i=0;i<PIPE_COUNT;i++) {
                float pipe_mid = pipes[i].top.x + PIPE_WIDTH * 0.5f;
                if (!pipes[i].scored && pipe_mid < bird.x) {
                    pipes[i].scored = true;
                    score++;
                }
                if (pipes[i].top.x + PIPE_WIDTH < 0) {
                    float far = pipes[0].top.x;
                    for (int j=1;j<PIPE_COUNT;j++) if (pipes[j].top.x > far) far = pipes[j].top.x;
                    init_pair(i, far + PIPE_SPACING, pipes);
                }
            }

            // collisions
            if (bird.y < 0 || bird.y + bird.h > SCREEN_H) {
                state = STATE_GAMEOVER;
                if (score > best) best = score;
            } else {
                SDL_Rect b = { (int)bird.x, (int)bird.y, (int)bird.w, (int)bird.h };
                for (int i=0;i<PIPE_COUNT;i++) {
                    SDL_Rect t = { (int)pipes[i].top.x, (int)pipes[i].top.y, (int)pipes[i].top.w, (int)pipes[i].top.h };
                    SDL_Rect d = { (int)pipes[i].bot.x, (int)pipes[i].bot.y, (int)pipes[i].bot.w, (int)pipes[i].bot.h };
                    if (aabb(b, t) || aabb(b, d)) {
                        state = STATE_GAMEOVER;
                        if (score > best) best = score;
                        break;
                    }
                }
            }
        }

        // Render
        SDL_SetRenderDrawColor(r, 25, 25, 35, 255); SDL_RenderClear(r);

        // background & ground
        SDL_SetRenderDrawColor(r, 30, 30, 45, 255);
        SDL_Rect sky = {0, 0, SCREEN_W, SCREEN_H/2}; SDL_RenderFillRect(r, &sky);
        SDL_SetRenderDrawColor(r, 45, 40, 30, 255);
        SDL_Rect ground = {0, SCREEN_H-40, SCREEN_W, 40}; SDL_RenderFillRect(r, &ground);

        // pipes
        SDL_SetRenderDrawColor(r, 80, 200, 120, 255);
        for (int i=0;i<PIPE_COUNT;i++) {
            SDL_Rect t = { (int)pipes[i].top.x, (int)pipes[i].top.y, (int)pipes[i].top.w, (int)pipes[i].top.h };
            SDL_Rect d = { (int)pipes[i].bot.x, (int)pipes[i].bot.y, (int)pipes[i].bot.w, (int)pipes[i].bot.h };
            SDL_RenderFillRect(r, &t);
            SDL_RenderFillRect(r, &d);
        }

        // bird
        SDL_SetRenderDrawColor(r, 240, 220, 70, 255);
        SDL_Rect bb = { (int)bird.x, (int)bird.y, (int)bird.w, (int)bird.h };
        SDL_RenderFillRect(r, &bb);

        // HUD text: Score & Best (measured -> drawn once)
        if (fontHUD) {
            char buf[64];
            SDL_Color light = {220,220,240,255};
            int w, h;

            snprintf(buf, sizeof(buf), "Score: %d", score);
            textSize(fontHUD, buf, &w, &h);
            renderText(r, fontHUD, buf, light, 10, 8);

            snprintf(buf, sizeof(buf), "Best: %d", best);
            textSize(fontHUD, buf, &w, &h);
            renderText(r, fontHUD, buf, light, SCREEN_W - w - 10, 8);
        }

        // Overlays with centered text (measured -> drawn once)
        if (state != STATE_PLAYING && fontTitle && fontHUD) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 0, 0, 0, 120);
            SDL_Rect overlay = {0,0,SCREEN_W,SCREEN_H};
            SDL_RenderFillRect(r, &overlay);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);

            SDL_SetRenderDrawColor(r, 60, 60, 80, 255);
            SDL_Rect box = { SCREEN_W/2 - 170, SCREEN_H/2 - 90, 340, 180 };
            SDL_RenderFillRect(r, &box);

            SDL_Color white = {240,240,255,255};
            SDL_Color gray  = {200,200,220,255};

            if (state == STATE_MENU) {
                const char* title = "FLAPPY C";
                const char* hint  = "Press SPACE to start";
                int tw, th, hw, hh;

                textSize(fontTitle, title, &tw, &th);
                textSize(fontHUD,   hint,  &hw, &hh);

                renderText(r, fontTitle, title, white, (SCREEN_W - tw)/2, SCREEN_H/2 - 60);
                renderText(r, fontHUD,   hint,  gray,  (SCREEN_W - hw)/2, SCREEN_H/2 + 10);
            } else if (state == STATE_GAMEOVER) {
                const char* title = "GAME OVER";
                char scoreline[64];
                snprintf(scoreline, sizeof(scoreline), "Score: %d   Best: %d", score, best);
                const char* hint = "Press SPACE to retry";
                int tw, th, sw, sh, hw, hh;

                textSize(fontTitle, title, &tw, &th);
                textSize(fontHUD, scoreline, &sw, &sh);
                textSize(fontHUD, hint, &hw, &hh);

                renderText(r, fontTitle, title, white, (SCREEN_W - tw)/2, SCREEN_H/2 - 60);
                renderText(r, fontHUD, scoreline, gray, (SCREEN_W - sw)/2, SCREEN_H/2 + 5);
                renderText(r, fontHUD, hint, gray, (SCREEN_W - hw)/2, SCREEN_H/2 + 40);
            }
        }

        SDL_RenderPresent(r);
    }

    if (fontHUD)   TTF_CloseFont(fontHUD);
    if (fontTitle) TTF_CloseFont(fontTitle);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
