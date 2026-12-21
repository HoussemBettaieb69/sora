// Draws everything: space, planets, probe, trail, particles and text
#include <stddef.h>
#include "graphics.h"
#include "helpers.h"
#include "textures.h"

#define STAR_COUNT 420
#define ROCK_COUNT 1300
#define TRAIL_LENGTH 160
#define PARTICLE_COUNT 400
#define PREVIEW_STEPS 2400      // longest previewed journey: 10 simulated seconds

typedef struct { Vector2 pos; float size, phase; Color color; } Star;
typedef struct { float distance, angle, speed, size; Color color; } Rock;
typedef struct { Vector2 pos, velocity; float life, maxLife, size; Color color; } Particle;

static Star stars[STAR_COUNT];
static Rock rocks[ROCK_COUNT];
static Font font;
static bool ownFont;            // false = raylib's built-in font

// When these two arrays are full, new entries replace the oldest ones
static Particle particles[PARTICLE_COUNT];
static int nextParticle;
static Vector2 trail[TRAIL_LENGTH];
static int trailCount;          // points added since launch

// ------------------------------------------------------- Loading at startup

static void PlaceStars(void) {
    for (int i = 0; i < STAR_COUNT; i++) {
        float r = Rand01();
        stars[i] = (Star){ { Rand01() * SCREEN_WIDTH, Rand01() * SCREEN_HEIGHT }, 0.5f + 1.3f * r * r * r * r, Rand01() * 6.28f,
                               Mix((Color){ 160, 190, 255, 255 }, (Color){ 255, 226, 190, 255 }, Rand01()) };
    }
}

// Half of the rocks go in the asteroid belt, half in the Kuiper belt
static void PlaceRocks(void) {
    for (int i = 0; i < ROCK_COUNT; i++) {
        bool kuiper = i >= ROCK_COUNT / 2;
        float middle = kuiper ? 461.0f : 230.0f, spread = kuiper ? 9.0f : 7.0f;
        rocks[i] = (Rock){ middle + (Rand01() + Rand01() - 1.0f) * spread, Rand01() * 2.0f * PI,
                               (kuiper ? 0.15f : 0.85f) * (0.9f + 0.2f * Rand01()), 0.7f + 1.1f * Rand01() * Rand01(),
                               kuiper ? Mix((Color){ 90, 110, 140, 255 }, (Color){ 170, 190, 210, 255 }, Rand01())
                                      : Mix((Color){ 110, 84, 60, 255 }, (Color){ 190, 160, 126, 255 }, Rand01()) };
    }
}

static void LoadTextFont(void) {
    const char *fontFile = "C:/Windows/Fonts/segoeui.ttf";
    font = GetFontDefault();
    if (FileExists(fontFile)) {
        Font loaded = LoadFontEx(fontFile, 48, NULL, 0);
        ownFont = loaded.texture.id != 0 && loaded.texture.id != font.texture.id;
        if (ownFont) {
            font = loaded;
            GenTextureMipmaps(&font.texture);
            SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }
}

void LoadGraphics(void) {
    LoadTextures();
    PlaceStars();
    PlaceRocks();
    LoadTextFont();
}

void UnloadGraphics(void) {
    UnloadTextures();
    if (ownFont) UnloadFont(font);
}

// ------------------------------------------------------------------- Text

void DrawLabel(const char *text, float x, float y, float size, Color color) {
    DrawTextEx(font, text, (Vector2){ x, y }, size, ownFont ? 0.0f : size / 10.0f, color);
}

float LabelWidth(const char *text, float size) {
    return MeasureTextEx(font, text, size, ownFont ? 0.0f : size / 10.0f).x;
}

void DrawPanel(float x, float y, float w, float h) {
    Rectangle r = { x, y, w, h };
    DrawRectangleRounded(r, 0.3f, 8, (Color){ 12, 18, 38, 190 });
}

// ---------------------------------------------------------- Space and planets

// Texture centered on pos, size pixels wide
static void DrawCentered(Texture2D t, Vector2 pos, float size, float degrees, Color tint) {
    DrawTexturePro(t, (Rectangle){ 0, 0, (float)t.width, (float)t.height }, (Rectangle){ pos.x, pos.y, size, size },
                   (Vector2){ size / 2, size / 2 }, degrees, tint);
}

// Additive blending: light adds up instead of covering what is behind
static void DrawGlow(Vector2 pos, float radius, Color color) {
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCentered(textures.glow, pos, radius * 2.0f, 0.0f, color);
    EndBlendMode();
}

// The ring is drawn in two halves: the back one before Saturn, the front one after
static void DrawSaturnRing(Vector2 pos, float radius, bool front) {
    float w = radius * 4.4f, h = w * 0.34f;
    DrawTexturePro(textures.ring, (Rectangle){ 0, front ? 128.0f : 0.0f, 256, 128 }, (Rectangle){ pos.x, pos.y, w, h / 2 },
                   (Vector2){ w / 2, front ? 0.0f : h / 2 }, -18.0f, WHITE);
}

// Planet, Moon or ghost planet, with its lit side turned towards the Sun
void DrawBody(int body, Vector2 pos, float radius, Color glow, float alpha) {
    float size = radius * BALL_SIZE / BALL_EDGE;
    if (alpha >= 1.0f) DrawGlow(pos, radius * 2.1f, Fade(glow, 0.40f));
    if (body == SATURN) DrawSaturnRing(pos, radius, false);
    DrawCentered(textures.balls[body], pos, size, body == URANUS ? 80.0f : 12.0f, Fade(WHITE, alpha));
    DrawCentered(textures.shade, pos, size, atan2f(SUN_POS.y - pos.y, SUN_POS.x - pos.x) * RAD2DEG, Fade(WHITE, alpha));
    if (body == SATURN) DrawSaturnRing(pos, radius, true);
}

// Orbit line, brightest just behind the planet
void DrawOrbit(Vector2 center, const Planet *p, Color color, float strength) {
    int segments = 48 + (int)(p->distance * 0.4f);
    float step = 2.0f * PI / segments;
    for (int i = 0; i < segments; i++) {
        float a = p->angle - i * step, t = 1.0f - (float)i / segments;
        Vector2 from = { center.x + cosf(a) * p->distance, center.y + sinf(a) * p->distance };
        Vector2 to = { center.x + cosf(a - step) * p->distance, center.y + sinf(a - step) * p->distance };
        DrawLineEx(from, to, 1.0f + 0.8f * t * t * t, Fade(color, strength * (0.22f + 0.6f * t * t * t)));
    }
}

// Background: nebula, twinkling stars and the two belts
void DrawSpace(float worldTime) {
    float time = (float)GetTime();
    DrawTexturePro(textures.nebula, (Rectangle){ 0, 0, (float)textures.nebula.width, (float)textures.nebula.height },
                   (Rectangle){ 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT }, (Vector2){ 0 }, 0.0f, (Color){ 135, 135, 135, 255 });
    for (int i = 0; i < STAR_COUNT; i++) {
        const Star *s = &stars[i];
        float twinkle = 0.65f + 0.35f * sinf(time * (0.8f + s->phase * 0.3f) + s->phase);
        if (s->size > 1.3f) DrawGlow(s->pos, s->size * 5.0f, Fade(s->color, 0.5f * twinkle));
        DrawCircleSector(s->pos, s->size, 0.0f, 360.0f, 8, Fade(s->color, twinkle));
    }
    // Asteroid belt and Kuiper belt: faint dust with rocks on top
    DrawRing(SUN_POS, 222.0f, 238.0f, 0.0f, 360.0f, 120, Fade(BROWN, 0.13f));
    DrawRing(SUN_POS, 451.0f, 471.0f, 0.0f, 360.0f, 160, Fade(SKYBLUE, 0.06f));
    for (int i = 0; i < ROCK_COUNT; i++) {
        const Rock *r = &rocks[i];
        float a = r->angle + r->speed * worldTime;
        Vector2 pos = { SUN_POS.x + cosf(a) * r->distance, SUN_POS.y + sinf(a) * r->distance };
        DrawCircleSector(pos, r->size, 0.0f, 360.0f, 6, Fade(r->color, 0.8f));
    }
}

void DrawSun(void) {
    float time = (float)GetTime();
    float pulse = 1.0f + 0.03f * sinf(time * 1.7f) + 0.02f * sinf(time * 2.9f);
    DrawGlow(SUN_POS, SUN_RADIUS * 7.5f * pulse, (Color){ 255, 120, 30, 70 });
    DrawGlow(SUN_POS, SUN_RADIUS * 3.6f * pulse, (Color){ 255, 150, 40, 190 });
    DrawGlow(SUN_POS, SUN_RADIUS * 2.2f, (Color){ 255, 210, 110, 255 });
    DrawCentered(textures.balls[SUN], SUN_POS, SUN_RADIUS * BALL_SIZE / BALL_EDGE, time * 3.0f, WHITE);
}

// -------------------------------------------------- Particles (small lights)

static void AddParticle(Vector2 pos, Vector2 velocity, float life, float size, Color color) {
    particles[nextParticle] = (Particle){ pos, velocity, life, life, size, color };
    nextParticle = (nextParticle + 1) % PARTICLE_COUNT;
}

// Particles flying out in every direction
void AddBurst(Vector2 pos, int count, float speed, Color color) {
    for (int i = 0; i < count; i++) {
        float a = Rand01() * 2.0f * PI, v = speed * (0.2f + 0.8f * Rand01());
        AddParticle(pos, (Vector2){ cosf(a) * v, sinf(a) * v }, 0.4f + 0.8f * Rand01(), 2.0f + 4.0f * Rand01(),
                    Mix(color, WHITE, 0.4f * Rand01()));
    }
}

// The brake is a small rocket that fires forward
void AddBrakeFlame(Vector2 pos, Vector2 heading) {
    Vector2 dir = VecScale(heading, 1.0f / fmaxf(VecLength(heading), 0.001f));
    for (int i = 0; i < 3; i++) {
        Vector2 spread = { (Rand01() - 0.5f) * 40.0f, (Rand01() - 0.5f) * 40.0f };
        AddParticle(VecAdd(pos, VecScale(dir, 6.0f)), VecAdd(VecScale(dir, 130.0f), spread), 0.25f, 2.5f, ORANGE);
    }
}

// Moves, fades and draws all the particles
void DrawParticles(float dt) {
    BeginBlendMode(BLEND_ADDITIVE);
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        Particle *p = &particles[i];
        if (p->life <= 0.0f) continue;
        p->life -= dt;
        p->pos = VecAdd(p->pos, VecScale(p->velocity, dt));
        float t = Saturate(p->life / p->maxLife);
        DrawCentered(textures.glow, p->pos, p->size * 4.0f * (0.5f + 0.5f * t), 0.0f, Fade(p->color, t));
    }
    EndBlendMode();
}

// ------------------------------------------------------------------ Probe

void ClearTrail(void) {
    trailCount = 0;
}

void AddTrailPoint(Vector2 pos) {
    trail[trailCount++ % TRAIL_LENGTH] = pos;
}

void DrawTrail(void) {
    int count = trailCount < TRAIL_LENGTH ? trailCount : TRAIL_LENGTH;
    for (int i = 1; i < count; i++) {
        Vector2 a = trail[(trailCount - i) % TRAIL_LENGTH];
        Vector2 b = trail[(trailCount - i - 1) % TRAIL_LENGTH];
        float t = 1.0f - (float)i / TRAIL_LENGTH;
        DrawLineEx(a, b, 0.6f + 1.8f * t, Fade((Color){ 110, 210, 255, 255 }, 0.7f * t * t));
    }
}

// Small spacecraft: gold body, two solar panels, a dish pointing forward
void DrawShip(Vector2 pos, Vector2 heading) {
    float deg = atan2f(heading.y, heading.x) * RAD2DEG;
    Vector2 f = VecScale(heading, 1.0f / fmaxf(VecLength(heading), 0.001f));
    Vector2 side = { -f.y, f.x };
    DrawGlow(pos, 16.0f, (Color){ 120, 200, 255, 130 });
    DrawLineEx(VecAdd(pos, VecScale(side, -8.0f)), VecAdd(pos, VecScale(side, 8.0f)), 1.0f, LIGHTGRAY);
    for (int s = -1; s <= 1; s += 2) {
        Vector2 panel = VecAdd(pos, VecScale(side, 6.5f * s));
        DrawRectanglePro((Rectangle){ panel.x, panel.y, 4, 6 }, (Vector2){ 2, 3 }, deg, (Color){ 60, 120, 230, 255 });
    }
    DrawRectanglePro((Rectangle){ pos.x, pos.y, 7, 5 }, (Vector2){ 3.5f, 2.5f }, deg, (Color){ 240, 200, 110, 255 });
    DrawCircleV(VecAdd(pos, VecScale(f, 4.0f)), 2.0f, WHITE);
}

// --------------------------------------------------------- Aiming preview

// Planet as it will be when the probe passes closest to it
static void DrawGhost(int number, int body, const Planet *p, Vector2 pos, Color color) {
    float zone = GravityZone(p);
    DrawBody(body, pos, p->radius, p->color, 0.6f);
    DrawCircleLinesV(pos, zone, Fade(color, 0.7f));
    DrawLabel(TextFormat("%d. %s", number, p->name), pos.x + zone + 5, pos.y - 10, 20, color);
}

static void DrawCross(Vector2 pos) {
    DrawLineEx((Vector2){ pos.x - 5, pos.y - 5 }, (Vector2){ pos.x + 5, pos.y + 5 }, 2.5f, RED);
    DrawLineEx((Vector2){ pos.x - 5, pos.y + 5 }, (Vector2){ pos.x + 5, pos.y - 5 }, 2.5f, RED);
}

// Flies an imaginary copy of the probe and planets into the future, and draws a dot
// every few steps. It uses the same StepProbe as the real flight, so they match.
// Dotted path of the whole journey if the player does nothing after launch.
// The color changes after every planet encounter.
void DrawPreview(probe p, const Planet *planets) {
    const Color legColors[] = { WHITE, { 110, 230, 150, 255 }, { 255, 200, 90, 255 }, { 240, 130, 230, 255 }, { 110, 200, 255, 255 } };
    const int colorCount = sizeof(legColors) / sizeof(legColors[0]);
    Planet future[PLANET_COUNT];
    for (int i = 0; i < PLANET_COUNT; i++) future[i] = planets[i];
    int encounters = 0;
    float closest = 0.0f;
    Vector2 ghost = { 0 };

    for (int s = 0; s < PREVIEW_STEPS; s++) {
        ProbeEvent ev = StepProbe(&p, future);
        bool crashed = ev == EV_CRASH || ev == EV_SUN;
        bool finished = crashed || ev == EV_ORBIT || ev == EV_LOST || s == PREVIEW_STEPS - 1;
        if (ev == EV_ENTER) {
            encounters++;
            closest = GravityZone(&future[p.nearPlanet]) * 2.0f;
        }
        Color color = legColors[encounters % colorCount];
        if (s % 6 == 0) DrawCircleV(p.pos, 1.7f, Fade(color, 1.0f - 0.7f * s / PREVIEW_STEPS));

        if (p.nearPlanet != NO_PLANET) {
            Vector2 planetPos = PlanetPos(&future[p.nearPlanet]);
            float d = VecDistance(p.pos, planetPos);
            if (d < closest) {
                closest = d;
                ghost = planetPos;
            }
            if (finished || ev == EV_FLYBY) {
                DrawGhost(encounters, p.nearPlanet, &planets[p.nearPlanet], ghost, color);
            }
            if (ev == EV_FLYBY) p.nearPlanet = NO_PLANET;
        }
        if (crashed) DrawCross(p.pos);
        if (finished) return;
    }
}
