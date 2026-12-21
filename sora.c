#include <stdio.h>
#include <stdlib.h>
#include "raylib.h"
#include <math.h>

typedef struct {
    float distance;
    float radius;
    float speed;
    float angle;
    Color color;
    float mass;
    const char *name;
} Planet;
typedef struct{
    const char *name;
    float density;
    float maxTemperature;
    float heatRate;
    float durability;
}material;
typedef struct {
    Vector2 pos;
    Vector2 velocity;
    float mass;
    int material ;
    bool launched;
    int nearPlanet;     // planet whose gravity we are in, -1 = only the Sun
    bool leftEarth;     // Earth's gravity is ignored until we get away from it
    bool burnUsed;      // one braking burn per probe
    float brakeFuel;    // speed the hand brake can still remove
    bool orbiting;
    float swept;        // angle travelled around nearPlanet (radians)
    float entrySpeed;   // speed when we entered nearPlanet's gravity
}probe;

typedef enum { EV_NONE, EV_ENTER, EV_FLYBY, EV_ORBIT, EV_CRASH, EV_SUN, EV_LOST } ProbeEvent;

// ---- Tuning ----
#define EARTH 2
#define PLANET_COUNT 8
#define SUN_RADIUS 35.0f
#define STEP (1.0f / 240.0f)    // fixed physics step, so the aim preview matches the real flight
#define GRAVITY 10000.0f
#define SUN_MASS 150.0f
#define MAX_PULL 130.0f         // pixels
#define MIN_PULL 12.0f          // shorter pulls cancel the shot
#define PULL_POWER 3.2f         // launch speed per pixel of pull
#define BURN_POWER 230.0f       // how much speed the braking burn can change
#define BRAKE_FUEL 200.0f       // total speed the hand brake can remove per probe
#define BRAKE_RATE 300.0f       // how fast it removes it
#define LOST_DISTANCE 700.0f
#define PREVIEW_STEPS 600

static Vector2 VecAdd(Vector2 a, Vector2 b) { return (Vector2){ a.x + b.x, a.y + b.y }; }
static Vector2 VecSub(Vector2 a, Vector2 b) { return (Vector2){ a.x - b.x, a.y - b.y }; }
static Vector2 VecScale(Vector2 v, float k) { return (Vector2){ v.x * k, v.y * k }; }
static float VecLength(Vector2 v) { return sqrtf(v.x * v.x + v.y * v.y); }
static float VecDistance(Vector2 a, Vector2 b) { return VecLength(VecSub(a, b)); }
// Signed angle from a to b
static float VecAngle(Vector2 a, Vector2 b) { return atan2f(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y); }
// Shortens v if it is longer than max
static Vector2 VecLimit(Vector2 v, float max) {
    float len = VecLength(v);
    return len > max ? VecScale(v, max / len) : v;
}

static Vector2 PlanetPos(const Planet *p, Vector2 center) {
    return (Vector2){ center.x + cosf(p->angle) * p->distance, center.y + sinf(p->angle) * p->distance };
}

static Vector2 PlanetVel(const Planet *p) {
    float v = p->speed * p->distance;
    return (Vector2){ -sinf(p->angle) * v, cosf(p->angle) * v };
}

// Radius of the zone where the planet's gravity takes over from the Sun's
static float GravityZone(const Planet *p) {
    return p->radius * 2.2f + 8.0f;
}

static Vector2 GravityAt(Vector2 offset, float mass) {
    float d = fmaxf(VecLength(offset), 1.0f);
    return VecScale(offset, -GRAVITY * mass / (d * d * d));
}

static void MovePlanets(Planet *planets) {
    for (int i = 0; i < PLANET_COUNT; i++) {
        planets[i].angle = fmodf(planets[i].angle + planets[i].speed * STEP, 2.0f * PI);
    }
}

// Advances the planets and the probe by one STEP.
// Inside a gravity zone the probe is simulated relative to the (moving) planet,
// which is what makes stable orbits and gravity-assist flybys work.
static ProbeEvent StepProbe(probe *p, Planet *planets, Vector2 center) {
    if (p->nearPlanet >= 0) {
        Planet *pl = &planets[p->nearPlanet];
        Vector2 rel = VecSub(p->pos, PlanetPos(pl, center));
        Vector2 vel = VecSub(p->velocity, PlanetVel(pl));
        Vector2 before = rel;
        vel = VecAdd(vel, VecScale(GravityAt(rel, pl->mass), STEP));
        rel = VecAdd(rel, VecScale(vel, STEP));

        MovePlanets(planets);
        p->pos = VecAdd(PlanetPos(pl, center), rel);
        p->velocity = VecAdd(PlanetVel(pl), vel);

        if (p->orbiting) return EV_NONE;
        if (VecLength(rel) < pl->radius) return EV_CRASH;
        p->swept += VecAngle(before, rel);
        if (fabsf(p->swept) >= 2.0f * PI) {
            p->orbiting = true;
            return EV_ORBIT;
        }
        if (VecLength(rel) > GravityZone(pl) * 1.05f) return EV_FLYBY; // caller clears nearPlanet
        return EV_NONE;
    }

    Vector2 rel = VecSub(p->pos, center);
    p->velocity = VecAdd(p->velocity, VecScale(GravityAt(rel, SUN_MASS), STEP));
    p->pos = VecAdd(p->pos, VecScale(p->velocity, STEP));
    MovePlanets(planets);

    float sunDistance = VecDistance(p->pos, center);
    if (sunDistance < SUN_RADIUS) return EV_SUN;
    if (sunDistance > LOST_DISTANCE) return EV_LOST;

    for (int i = 0; i < PLANET_COUNT; i++) {
        float d = VecDistance(p->pos, PlanetPos(&planets[i], center));
        if (i == EARTH && !p->leftEarth) {
            if (d > GravityZone(&planets[i]) * 1.05f) p->leftEarth = true;
            continue;
        }
        if (d < GravityZone(&planets[i])) {
            p->nearPlanet = i;
            p->swept = 0.0f;
            p->entrySpeed = VecLength(p->velocity);
            return EV_ENTER;
        }
    }
    return EV_NONE;
}

// Speed change needed to go into a circular orbit from where the probe is now
static Vector2 OrbitBurn(const probe *p, const Planet *planets, Vector2 center) {
    const Planet *pl = &planets[p->nearPlanet];
    Vector2 rel = VecSub(p->pos, PlanetPos(pl, center));
    Vector2 vel = VecSub(p->velocity, PlanetVel(pl));
    float d = VecLength(rel);
    float side = (rel.x * vel.y - rel.y * vel.x >= 0.0f) ? 1.0f : -1.0f; // keep turning the same way
    float speed = sqrtf(GRAVITY * pl->mass / d);
    Vector2 target = { -rel.y / d * speed * side, rel.x / d * speed * side };
    return VecSub(target, vel);
}

// Uses the braking burn. Returns true if it was strong enough to reach orbit.
static bool FireBurn(probe *p, const Planet *planets, Vector2 center) {
    Vector2 burn = OrbitBurn(p, planets, center);
    p->burnUsed = true;
    p->orbiting = VecLength(burn) <= BURN_POWER;
    p->velocity = VecAdd(p->velocity, VecLimit(burn, BURN_POWER));
    return p->orbiting;
}

// Auto orbit: true when this is a good moment to fire the burn by itself.
// It waits for the closest approach (lowest, most stable orbit) unless the
// probe is about to hit the planet, and only fires if the burn can reach orbit.
static bool AutoOrbitReady(const probe *p, const Planet *planets, Vector2 center) {
    if (p->nearPlanet < 0 || p->burnUsed || p->orbiting) return false;
    if (VecLength(OrbitBurn(p, planets, center)) > BURN_POWER) return false;
    const Planet *pl = &planets[p->nearPlanet];
    Vector2 rel = VecSub(p->pos, PlanetPos(pl, center));
    Vector2 vel = VecSub(p->velocity, PlanetVel(pl));
    bool climbing = rel.x * vel.x + rel.y * vel.y >= 0.0f;   // closest approach has passed
    bool aboutToHit = VecLength(rel) < pl->radius + 6.0f;
    return climbing || aboutToHit;
}

// Hand brake, one STEP. Near a planet it slows the probe relative to that planet.
static void BrakeProbe(probe *p, const Planet *planets) {
    Vector2 frame = { 0 };
    if (p->nearPlanet >= 0) frame = PlanetVel(&planets[p->nearPlanet]);
    Vector2 vel = VecSub(p->velocity, frame);
    float speed = VecLength(vel);
    float cut = fminf(fminf(BRAKE_RATE * STEP, p->brakeFuel), speed);
    if (cut <= 0.0f) return;
    p->brakeFuel -= cut;
    p->velocity = VecAdd(frame, VecScale(vel, (speed - cut) / speed));
}

// Probe leaving Earth's surface, flying opposite to the pull
static probe LaunchProbe(const Planet *planets, Vector2 center, Vector2 pull, const material *materials) {
    probe p = { 0 };
    Vector2 dir = VecScale(pull, -1.0f / fmaxf(VecLength(pull), 1.0f));
    p.pos = VecAdd(PlanetPos(&planets[EARTH], center), VecScale(dir, planets[EARTH].radius + 3.0f));
    p.velocity = VecScale(pull, -PULL_POWER);
    p.material = 0;
    p.mass = materials[p.material].density;
    p.launched = true;
    p.brakeFuel = BRAKE_FUEL;
    p.nearPlanet = -1;
    return p;
}

// ---- Graphics ----
// Everything is generated at startup, there are no image files to ship.
#define BALL_SIZE 128           // planet texture size
#define BALL_EDGE 60.0f         // planet radius inside that texture
#define STAR_COUNT 420
#define ROCK_COUNT 1300
#define TRAIL_LENGTH 160
#define PARTICLE_COUNT 400
enum { MOON_ART = PLANET_COUNT, SUN_ART, ART_COUNT };

typedef struct { Vector2 pos; float size, phase; Color color; } Star;
typedef struct { float distance, angle, speed, size; Color color; } Rock;
typedef struct { Vector2 pos, velocity; float life, maxLife, size; Color color; } Particle;

typedef struct {
    Texture2D balls[ART_COUNT];
    Texture2D shade;    // night side, lit from the right, rotated towards the Sun
    Texture2D glow;
    Texture2D ring;
    Texture2D nebula;
    Font font;
    bool ownFont;
    Star stars[STAR_COUNT];
    Rock rocks[ROCK_COUNT];
    Particle particles[PARTICLE_COUNT];
    int nextParticle;
    Vector2 trail[TRAIL_LENGTH];
    int trailCount;     // total points added since launch
} Art;
static Art art;

static float Saturate(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
static float Smooth(float a, float b, float x) {
    x = Saturate((x - a) / (b - a));
    return x * x * (3.0f - 2.0f * x);
}
static float Rand01(void) { return GetRandomValue(0, 10000) / 10000.0f; }
static Color Mix(Color a, Color b, float t) {
    t = Saturate(t);
    return (Color){ (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                    (unsigned char)(a.b + (b.b - a.b) * t), 255 };
}

static float Hash(int x, int y, int z) {
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + (unsigned int)z * 1440662683u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

static float Noise(float x, float y, float z) {
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float f[3] = { x - ix, y - iy, z - iz }, sum = 0.0f;
    for (int i = 0; i < 3; i++) f[i] = f[i] * f[i] * (3.0f - 2.0f * f[i]);
    for (int c = 0; c < 8; c++) {
        int a = c & 1, b = (c >> 1) & 1, d = c >> 2;
        sum += Hash(ix + a, iy + b, iz + d) * (a ? f[0] : 1 - f[0]) * (b ? f[1] : 1 - f[1]) * (d ? f[2] : 1 - f[2]);
    }
    return sum;
}

// Several layers of noise, result is around 0..1
static float Clouds(float x, float y, float z) {
    float sum = 0.0f, size = 0.5f;
    for (int i = 0; i < 5; i++) {
        sum += Noise(x, y, z) * size;
        x *= 2.0f; y *= 2.0f; z *= 2.0f; size *= 0.5f;
    }
    return sum;
}

// Surface color at a point of a unit sphere (z points to the viewer)
static Color SurfaceColor(int body, float x, float y, float z) {
    float o = body * 17.3f;     // different noise for each body
    float n = Clouds(x * 2.5f + o, y * 2.5f + o, z * 2.5f + o);
    float fine = Clouds(x * 6.0f + o, y * 6.0f, z * 6.0f + o);
    float lat = y + (n - 0.5f) * 0.12f;
    switch (body) {
        case 0: return Mix((Color){ 88, 82, 78, 255 }, (Color){ 196, 186, 174, 255 }, Smooth(0.25f, 0.7f, fine));
        case 1: {
            float swirl = Clouds(x * 1.5f + o + n, y * 5.0f + n * 2.0f, z * 1.5f);
            return Mix((Color){ 190, 108, 40, 255 }, (Color){ 255, 222, 150, 255 }, Smooth(0.25f, 0.7f, swirl));
        }
        case 2: {
            Color c = Mix((Color){ 12, 52, 130, 255 }, (Color){ 32, 110, 190, 255 }, n);
            Color land = Mix((Color){ 44, 120, 52, 255 }, (Color){ 170, 146, 88, 255 }, Smooth(0.4f, 0.65f, fine));
            c = Mix(c, land, Smooth(0.48f, 0.52f, n));
            c = Mix(c, WHITE, Smooth(0.80f, 0.90f, fabsf(lat)));
            return Mix(c, WHITE, 0.85f * Smooth(0.52f, 0.70f, Clouds(x * 3.0f + 40.0f, y * 5.0f, z * 3.0f)));
        }
        case 3: {
            Color c = Mix((Color){ 120, 48, 26, 255 }, (Color){ 226, 122, 70, 255 }, Smooth(0.3f, 0.65f, n));
            return Mix(c, (Color){ 250, 240, 235, 255 }, Smooth(0.86f, 0.93f, -lat));
        }
        case 4: {
            float band = 0.5f + 0.5f * sinf(lat * 19.0f + fine * 1.5f);
            Color c = Mix((Color){ 164, 110, 74, 255 }, (Color){ 244, 226, 196, 255 }, band);
            float sx = (x - 0.3f) / 0.24f, sy = (y - 0.36f) / 0.13f;     // the red spot
            return Mix((Color){ 200, 70, 40, 255 }, c, Smooth(0.6f, 1.1f, sx * sx + sy * sy));
        }
        case 5: return Mix((Color){ 200, 160, 98, 255 }, (Color){ 250, 228, 172, 255 }, 0.5f + 0.5f * sinf(lat * 15.0f + n));
        case 6: return Mix((Color){ 120, 200, 214, 255 }, (Color){ 190, 240, 240, 255 }, 0.5f + 0.4f * sinf(lat * 6.0f));
        case 7: {
            Color c = Mix((Color){ 28, 54, 170, 255 }, (Color){ 74, 124, 240, 255 }, 0.5f + 0.5f * sinf(lat * 9.0f + n * 3.0f));
            return Mix(c, WHITE, 0.7f * Smooth(0.60f, 0.75f, Clouds(x * 2.0f + o, y * 9.0f, z * 2.0f)));
        }
        case SUN_ART: {
            Color c = Mix((Color){ 255, 140, 20, 255 }, (Color){ 255, 244, 170, 255 }, Smooth(0.25f, 0.65f, fine));
            return Mix((Color){ 255, 120, 10, 255 }, c, Smooth(0.0f, 0.6f, z));
        }
        default: return Mix((Color){ 120, 120, 126, 255 }, (Color){ 224, 224, 220, 255 }, Smooth(0.3f, 0.65f, n));
    }
}

static Texture2D UploadImage(Image img) {
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}

// body < 0 makes the night-side overlay
static Texture2D MakeBall(int body) {
    Image img = GenImageColor(BALL_SIZE, BALL_SIZE, BLANK);
    for (int py = 0; py < BALL_SIZE; py++) {
        for (int px = 0; px < BALL_SIZE; px++) {
            float x = (px + 0.5f - BALL_SIZE / 2) / BALL_EDGE, y = (py + 0.5f - BALL_SIZE / 2) / BALL_EDGE;
            float d = sqrtf(x * x + y * y);
            float alpha = Saturate((1.0f - d) * BALL_EDGE + 0.5f);
            if (d > 1.0f) { x /= d; y /= d; }
            float z = sqrtf(fmaxf(0.0f, 1.0f - x * x - y * y));
            Color c = BLACK;
            if (body >= 0) c = SurfaceColor(body, x, y, z);
            else alpha *= 0.88f * (1.0f - Smooth(-0.15f, 0.75f, x * 0.8f + z * 0.6f));
            c.a = (unsigned char)(255.0f * alpha);
            ImageDrawPixel(&img, px, py, c);
        }
    }
    return UploadImage(img);
}

static void LoadArt(int width, int height) {
    for (int i = 0; i < ART_COUNT; i++) art.balls[i] = MakeBall(i);
    art.shade = MakeBall(-1);

    Image glow = GenImageColor(256, 256, BLANK);
    Image ring = GenImageColor(256, 256, BLANK);
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            float d = sqrtf((x - 127.5f) * (x - 127.5f) + (y - 127.5f) * (y - 127.5f)) / 127.5f;
            float g = Saturate(1.0f - d);
            ImageDrawPixel(&glow, x, y, (Color){ 255, 255, 255, (unsigned char)(255.0f * g * g * g) });
            // Saturn's ring: soft bands with one dark gap
            float a = Smooth(0.54f, 0.60f, d) * (1.0f - Smooth(0.94f, 0.99f, d));
            a *= 0.65f + 0.35f * Noise(d * 40.0f, 0.0f, 0.0f);
            a *= 1.0f - 0.85f * Smooth(0.03f, 0.01f, fabsf(d - 0.82f));
            ImageDrawPixel(&ring, x, y, (Color){ 236, 212, 164, (unsigned char)(235.0f * a) });
        }
    }
    art.glow = UploadImage(glow);
    art.ring = UploadImage(ring);

    int nw = width / 4, nh = height / 4;
    Image nebula = GenImageColor(nw, nh, BLACK);
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            float a = Smooth(0.42f, 0.85f, Clouds(x * 0.016f, y * 0.016f, 3.0f));
            float b = Smooth(0.45f, 0.85f, Clouds(x * 0.013f + 50.0f, y * 0.013f, 9.0f));
            ImageDrawPixel(&nebula, x, y, (Color){ (unsigned char)(5 + 75 * a), (unsigned char)(6 + 18 * a + 44 * b),
                                                   (unsigned char)(16 + 80 * a + 70 * b), 255 });
        }
    }
    art.nebula = UploadImage(nebula);

    for (int i = 0; i < STAR_COUNT; i++) {
        float r = Rand01();
        art.stars[i] = (Star){ { Rand01() * width, Rand01() * height }, 0.5f + 1.3f * r * r * r * r, Rand01() * 6.28f,
                               Mix((Color){ 160, 190, 255, 255 }, (Color){ 255, 226, 190, 255 }, Rand01()) };
    }
    for (int i = 0; i < ROCK_COUNT; i++) {
        bool kuiper = i >= ROCK_COUNT / 2;
        float middle = kuiper ? 461.0f : 230.0f, spread = kuiper ? 9.0f : 7.0f;
        art.rocks[i] = (Rock){ middle + (Rand01() + Rand01() - 1.0f) * spread, Rand01() * 2.0f * PI,
                               (kuiper ? 0.15f : 0.85f) * (0.9f + 0.2f * Rand01()), 0.7f + 1.1f * Rand01() * Rand01(),
                               kuiper ? Mix((Color){ 90, 110, 140, 255 }, (Color){ 170, 190, 210, 255 }, Rand01())
                                      : Mix((Color){ 110, 84, 60, 255 }, (Color){ 190, 160, 126, 255 }, Rand01()) };
    }

    const char *fontFile = "C:/Windows/Fonts/segoeui.ttf";
    art.font = GetFontDefault();
    if (FileExists(fontFile)) {
        Font font = LoadFontEx(fontFile, 48, NULL, 0);
        art.ownFont = font.texture.id != 0 && font.texture.id != art.font.texture.id;
        if (art.ownFont) {
            art.font = font;
            GenTextureMipmaps(&art.font.texture);
            SetTextureFilter(art.font.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }
}

static void UnloadArt(void) {
    for (int i = 0; i < ART_COUNT; i++) UnloadTexture(art.balls[i]);
    UnloadTexture(art.shade);
    UnloadTexture(art.glow);
    UnloadTexture(art.ring);
    UnloadTexture(art.nebula);
    if (art.ownFont) UnloadFont(art.font);
}

static void DrawLabel(const char *text, float x, float y, float size, Color color) {
    DrawTextEx(art.font, text, (Vector2){ x, y }, size, art.ownFont ? 0.0f : size / 10.0f, color);
}
static float LabelWidth(const char *text, float size) {
    return MeasureTextEx(art.font, text, size, art.ownFont ? 0.0f : size / 10.0f).x;
}
static void DrawPanel(float x, float y, float w, float h) {
    Rectangle r = { x, y, w, h };
    DrawRectangleRounded(r, 0.3f, 8, (Color){ 12, 18, 38, 190 });
}

// Texture centered on pos, size pixels wide
static void DrawCentered(Texture2D t, Vector2 pos, float size, float degrees, Color tint) {
    DrawTexturePro(t, (Rectangle){ 0, 0, (float)t.width, (float)t.height }, (Rectangle){ pos.x, pos.y, size, size },
                   (Vector2){ size / 2, size / 2 }, degrees, tint);
}
static void DrawGlow(Vector2 pos, float radius, Color color) {
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCentered(art.glow, pos, radius * 2.0f, 0.0f, color);
    EndBlendMode();
}

static void DrawSaturnRing(Vector2 pos, float radius, bool front) {
    float w = radius * 4.4f, h = w * 0.34f;
    DrawTexturePro(art.ring, (Rectangle){ 0, front ? 128.0f : 0.0f, 256, 128 }, (Rectangle){ pos.x, pos.y, w, h / 2 },
                   (Vector2){ w / 2, front ? 0.0f : h / 2 }, -18.0f, WHITE);
}

static void DrawBody(int body, Vector2 pos, float radius, Color glow, Vector2 sun, float alpha) {
    float size = radius * BALL_SIZE / BALL_EDGE;
    if (alpha >= 1.0f) DrawGlow(pos, radius * 2.1f, Fade(glow, 0.40f));
    if (body == 5) DrawSaturnRing(pos, radius, false);
    DrawCentered(art.balls[body], pos, size, body == 6 ? 80.0f : 12.0f, Fade(WHITE, alpha));
    DrawCentered(art.shade, pos, size, atan2f(sun.y - pos.y, sun.x - pos.x) * RAD2DEG, Fade(WHITE, alpha));
    if (body == 5) DrawSaturnRing(pos, radius, true);
}

// Orbit line, brightest just behind the planet
static void DrawOrbit(Vector2 center, const Planet *p, Color color, float strength) {
    int segments = 48 + (int)(p->distance * 0.4f);
    float step = 2.0f * PI / segments;
    for (int i = 0; i < segments; i++) {
        float a = p->angle - i * step, t = 1.0f - (float)i / segments;
        Vector2 from = { center.x + cosf(a) * p->distance, center.y + sinf(a) * p->distance };
        Vector2 to = { center.x + cosf(a - step) * p->distance, center.y + sinf(a - step) * p->distance };
        DrawLineEx(from, to, 1.0f + 0.8f * t * t * t, Fade(color, strength * (0.22f + 0.6f * t * t * t)));
    }
}

static void DrawSpace(int width, int height, Vector2 center, float worldTime) {
    float time = (float)GetTime();
    DrawTexturePro(art.nebula, (Rectangle){ 0, 0, (float)art.nebula.width, (float)art.nebula.height },
                   (Rectangle){ 0, 0, (float)width, (float)height }, (Vector2){ 0 }, 0.0f, (Color){ 135, 135, 135, 255 });
    for (int i = 0; i < STAR_COUNT; i++) {
        const Star *s = &art.stars[i];
        float twinkle = 0.65f + 0.35f * sinf(time * (0.8f + s->phase * 0.3f) + s->phase);
        if (s->size > 1.3f) DrawGlow(s->pos, s->size * 5.0f, Fade(s->color, 0.5f * twinkle));
        DrawCircleSector(s->pos, s->size, 0.0f, 360.0f, 8, Fade(s->color, twinkle));
    }
    // Asteroid belt and Kuiper belt: faint dust with rocks on top
    DrawRing(center, 222.0f, 238.0f, 0.0f, 360.0f, 120, Fade(BROWN, 0.13f));
    DrawRing(center, 451.0f, 471.0f, 0.0f, 360.0f, 160, Fade(SKYBLUE, 0.06f));
    for (int i = 0; i < ROCK_COUNT; i++) {
        const Rock *r = &art.rocks[i];
        float a = r->angle + r->speed * worldTime;
        Vector2 pos = { center.x + cosf(a) * r->distance, center.y + sinf(a) * r->distance };
        DrawCircleSector(pos, r->size, 0.0f, 360.0f, 6, Fade(r->color, 0.8f));
    }
}

static void DrawSun(Vector2 center) {
    float time = (float)GetTime();
    float pulse = 1.0f + 0.03f * sinf(time * 1.7f) + 0.02f * sinf(time * 2.9f);
    DrawGlow(center, SUN_RADIUS * 7.5f * pulse, (Color){ 255, 120, 30, 70 });
    DrawGlow(center, SUN_RADIUS * 3.6f * pulse, (Color){ 255, 150, 40, 190 });
    DrawGlow(center, SUN_RADIUS * 2.2f, (Color){ 255, 210, 110, 255 });
    DrawCentered(art.balls[SUN_ART], center, SUN_RADIUS * BALL_SIZE / BALL_EDGE, time * 3.0f, WHITE);
}

static void AddParticle(Vector2 pos, Vector2 velocity, float life, float size, Color color) {
    art.particles[art.nextParticle] = (Particle){ pos, velocity, life, life, size, color };
    art.nextParticle = (art.nextParticle + 1) % PARTICLE_COUNT;
}
static void AddBurst(Vector2 pos, int count, float speed, Color color) {
    for (int i = 0; i < count; i++) {
        float a = Rand01() * 2.0f * PI, v = speed * (0.2f + 0.8f * Rand01());
        AddParticle(pos, (Vector2){ cosf(a) * v, sinf(a) * v }, 0.4f + 0.8f * Rand01(), 2.0f + 4.0f * Rand01(),
                    Mix(color, WHITE, 0.4f * Rand01()));
    }
}
static void DrawParticles(float dt) {
    BeginBlendMode(BLEND_ADDITIVE);
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        Particle *p = &art.particles[i];
        if (p->life <= 0.0f) continue;
        p->life -= dt;
        p->pos = VecAdd(p->pos, VecScale(p->velocity, dt));
        float t = Saturate(p->life / p->maxLife);
        DrawCentered(art.glow, p->pos, p->size * 4.0f * (0.5f + 0.5f * t), 0.0f, Fade(p->color, t));
    }
    EndBlendMode();
}

static void AddTrailPoint(Vector2 pos) {
    art.trail[art.trailCount++ % TRAIL_LENGTH] = pos;
}
static void DrawTrail(void) {
    int count = art.trailCount < TRAIL_LENGTH ? art.trailCount : TRAIL_LENGTH;
    for (int i = 1; i < count; i++) {
        Vector2 a = art.trail[(art.trailCount - i) % TRAIL_LENGTH];
        Vector2 b = art.trail[(art.trailCount - i - 1) % TRAIL_LENGTH];
        float t = 1.0f - (float)i / TRAIL_LENGTH;
        DrawLineEx(a, b, 0.6f + 1.8f * t, Fade((Color){ 110, 210, 255, 255 }, 0.7f * t * t));
    }
}

// Small spacecraft: gold body, two solar panels, a dish pointing forward
static void DrawShip(Vector2 pos, Vector2 heading) {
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

// Dotted path of the shot, up to the end of the first planet encounter
static void DrawPreview(probe p, const Planet *planets, Vector2 center) {
    Planet future[PLANET_COUNT];
    for (int i = 0; i < PLANET_COUNT; i++) future[i] = planets[i];
    Vector2 ghost = { 0 };

    for (int s = 0; s < PREVIEW_STEPS; s++) {
        ProbeEvent ev = StepProbe(&p, future, center);
        Vector2 dot = p.pos;
        if (p.nearPlanet >= 0) {
            Planet *pl = &future[p.nearPlanet];
            if (ev == EV_ENTER) {
                // Show where the planet will be when the probe gets there
                ghost = PlanetPos(pl, center);
                DrawBody(p.nearPlanet, ghost, pl->radius, pl->color, center, 0.55f);
                DrawCircleLinesV(ghost, GravityZone(pl), Fade(GREEN, 0.7f));
                DrawLabel(pl->name, ghost.x + GravityZone(pl) + 5, ghost.y - 10, 20, GREEN);
            }
            // Drawn relative to the ghost, so the bend around the planet is visible
            dot = VecAdd(ghost, VecSub(p.pos, PlanetPos(pl, center)));
        }
        if (ev == EV_CRASH || ev == EV_SUN) {
            DrawLineEx((Vector2){ dot.x - 5, dot.y - 5 }, (Vector2){ dot.x + 5, dot.y + 5 }, 2.5f, RED);
            DrawLineEx((Vector2){ dot.x - 5, dot.y + 5 }, (Vector2){ dot.x + 5, dot.y - 5 }, 2.5f, RED);
            return;
        }
        if (s % 6 == 0) DrawCircleV(dot, 1.7f, Fade(WHITE, 1.0f - 0.7f * s / PREVIEW_STEPS));
        if (ev == EV_FLYBY || ev == EV_ORBIT || ev == EV_LOST) return;
    }
}

int main(void) {
    material *materials = malloc(6*sizeof(material));
    materials[0] = (material){ "Aluminum alloy", 1.0f,  300.0f, 1.00f, 4.0f };
    materials[1] = (material){ "Titanium alloy", 1.7f,  600.0f, 0.75f, 8.0f };
    materials[2] = (material){ "Stainless steel",2.5f,  700.0f, 0.90f, 9.0f };
    materials[3] = (material){ "Tungsten",       3.5f, 1200.0f, 0.80f, 9.0f };
    materials[4] = (material){ "Ceramic",        1.3f, 1000.0f, 0.35f, 3.0f };
    materials[5] = (material){ "Carbon-carbon",  1.5f, 1100.0f, 0.50f, 6.0f };
    const int screenWidth = 1080;
    const int screenHeight = 960;
    
    Vector2 center = { screenWidth / 2.0f, screenHeight / 2.0f };

    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(screenWidth, screenHeight, "Simple Solar System");
    SetTargetFPS(60);
    LoadArt(screenWidth, screenHeight);

    Planet planets[] = {
        { 70.0f,  5.0f,  2.4f, 0.0f, GRAY, 6.0f, "Mercury" },
        { 110.0f, 8.0f,  1.8f, 1.0f, ORANGE, 14.0f, "Venus" },
        { 155.0f, 9.0f,  1.4f, 2.0f, BLUE, 16.0f, "Earth" },
        { 200.0f, 7.0f,  1.1f, 3.0f, RED, 9.0f, "Mars" },
        { 270.0f, 20.0f, 0.6f, 4.0f, BEIGE, 70.0f, "Jupiter" },
        { 345.0f, 17.0f, 0.4f, 5.0f, GOLD, 50.0f, "Saturn" },
        { 405.0f, 12.0f, 0.3f, 0.5f, SKYBLUE, 28.0f, "Uranus" },
        { 440.0f, 11.0f, 0.2f, 1.5f, DARKBLUE, 28.0f, "Neptune" }
    };
    Planet moon = { 22.0f, 3.0f, 5.0f, 0.0f, LIGHTGRAY, 0.0f, "Moon" };
    int planetCount = PLANET_COUNT;

    probe ship = { 0 };
    ship.nearPlanet = -1;
    bool aiming = false;
    Vector2 pressPos = { 0 };
    float accumulator = 0.0f;
    float timeScale = 1.0f;
    float worldTime = 0.0f;     // simulated seconds, moves the asteroids
    bool flybyDone[PLANET_COUNT] = { false };
    bool orbitDone[PLANET_COUNT] = { false };
    char message[128] = "";
    float messageTime = 0.0f;
    bool autoOrbit = false;     // A: fire the orbit burn automatically

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();

        // ---- Input ----
        bool inFlight = ship.launched && !ship.orbiting;
        bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        bool braking = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        Vector2 pull = { 0 };

        if (IsKeyPressed(KEY_A)) {
            autoOrbit = !autoOrbit;
            snprintf(message, sizeof(message), "Auto orbit %s", autoOrbit ? "ON" : "OFF");
            messageTime = 1.5f;
        }
        if (IsKeyPressed(KEY_R)) {
            ship = (probe){ .nearPlanet = -1 };
            aiming = false;
        } else if (inFlight) {
            if ((click || IsKeyPressed(KEY_SPACE)) && ship.nearPlanet >= 0 && !ship.burnUsed) {
                const char *name = planets[ship.nearPlanet].name;
                messageTime = 3.0f;
                AddBurst(ship.pos, 40, 90.0f, ORANGE);
                if (FireBurn(&ship, planets, center)) {
                    orbitDone[ship.nearPlanet] = true;
                    snprintf(message, sizeof(message), "In orbit around %s!", name);
                } else {
                    snprintf(message, sizeof(message), "Too fast to orbit %s - burn wasted", name);
                }
            }
        } else if (click) {
            aiming = true;
            pressPos = GetMousePosition();
        }

        if (aiming) {
            pull = VecLimit(VecSub(GetMousePosition(), pressPos), MAX_PULL);
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                aiming = false;
            } else if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                aiming = false;
                if (VecLength(pull) >= MIN_PULL) {
                    ship = LaunchProbe(planets, center, pull, materials);
                    messageTime = 0.0f;
                    art.trailCount = 0;
                    AddBurst(ship.pos, 25, 60.0f, SKYBLUE);
                }
            }
        }

        // ---- Simulation ----
        // Time stops while aiming and slows down in flight, even more close to a planet
        inFlight = ship.launched && !ship.orbiting;
        float targetScale = !inFlight ? 1.0f : (ship.nearPlanet >= 0 ? 0.15f : 0.35f);
        timeScale = aiming ? 0.0f : timeScale + (targetScale - timeScale) * fminf(dt * 12.0f, 1.0f);
        accumulator += fminf(dt, 0.1f) * timeScale;
        while (accumulator >= STEP) {
            accumulator -= STEP;
            worldTime += STEP;
            moon.angle = fmodf(moon.angle + moon.speed * STEP, 2.0f * PI);
            if (!ship.launched) {
                MovePlanets(planets);
                continue;
            }

            if (braking && !ship.orbiting) BrakeProbe(&ship, planets);
            if (autoOrbit && AutoOrbitReady(&ship, planets, center)) {
                FireBurn(&ship, planets, center);
                orbitDone[ship.nearPlanet] = true;
                AddBurst(ship.pos, 40, 90.0f, ORANGE);
                snprintf(message, sizeof(message), "Auto orbit around %s!", planets[ship.nearPlanet].name);
                messageTime = 3.0f;
            }
            ProbeEvent ev = StepProbe(&ship, planets, center);
            AddTrailPoint(ship.pos);
            if (ev == EV_NONE || ev == EV_ENTER) continue;

            const char *name = ship.nearPlanet >= 0 ? planets[ship.nearPlanet].name : "";
            messageTime = 3.0f;
            switch (ev) {
                case EV_FLYBY:
                    flybyDone[ship.nearPlanet] = true;
                    snprintf(message, sizeof(message), "Flyby of %s! Speed %+.0f", name,
                             VecLength(ship.velocity) - ship.entrySpeed);
                    ship.nearPlanet = -1;
                    break;
                case EV_ORBIT:
                    orbitDone[ship.nearPlanet] = true;
                    snprintf(message, sizeof(message), "In orbit around %s!", name);
                    break;
                case EV_CRASH: snprintf(message, sizeof(message), "Crashed into %s", name); break;
                case EV_SUN:   snprintf(message, sizeof(message), "Burned up in the Sun"); break;
                default:       snprintf(message, sizeof(message), "Probe lost in deep space"); break;
            }
            if (ev == EV_CRASH || ev == EV_SUN || ev == EV_LOST) {
                if (ev != EV_LOST) AddBurst(ship.pos, 90, 120.0f, ORANGE);
                ship = (probe){ .nearPlanet = -1 };
            }
        }
        inFlight = ship.launched && !ship.orbiting;
        messageTime -= dt;

        BeginDrawing();
        ClearBackground(BLACK);

        // ---- Solar system ----
        DrawSpace(screenWidth, screenHeight, center, worldTime);
        for (int i = 0; i < planetCount; i++) DrawOrbit(center, &planets[i], planets[i].color, 0.75f);
        DrawSun(center);
        for (int i = 0; i < planetCount; i++) {
            Vector2 pos = PlanetPos(&planets[i], center);
            DrawBody(i, pos, planets[i].radius, planets[i].color, center, 1.0f);
            if (i == EARTH) {
                // moon = Earth's position + its own offset
                DrawOrbit(pos, &moon, LIGHTGRAY, 0.5f);
                DrawBody(MOON_ART, PlanetPos(&moon, pos), moon.radius, moon.color, center, 1.0f);
            }
        }

        // ---- Probe ----
        Vector2 earthPos = PlanetPos(&planets[EARTH], center);
        if (aiming) {
            Vector2 pulled = VecAdd(earthPos, pull);
            float power = VecLength(pull) / MAX_PULL;
            Color bandColor = Mix((Color){ 90, 220, 140, 255 }, (Color){ 255, 80, 60, 255 }, power);
            if (power > 0.02f) {
                // Two elastic bands from the sides of Earth to the probe
                Vector2 side = VecScale((Vector2){ -pull.y, pull.x }, planets[EARTH].radius / VecLength(pull));
                DrawLineEx(VecAdd(earthPos, side), pulled, 2.5f, bandColor);
                DrawLineEx(VecSub(earthPos, side), pulled, 2.5f, bandColor);
            }
            if (VecLength(pull) >= MIN_PULL) {
                DrawPreview(LaunchProbe(planets, center, pull, materials), planets, center);
                DrawLabel(TextFormat("%.0f%%", 100.0f * power), pulled.x + 14, pulled.y - 10, 20, bandColor);
            }
            DrawShip(pulled, power > 0.02f ? VecScale(pull, -1.0f) : (Vector2){ 0, -1 });
        } else if (ship.launched) {
            Vector2 heading = ship.velocity;
            if (ship.nearPlanet >= 0) heading = VecSub(heading, PlanetVel(&planets[ship.nearPlanet]));
            if (inFlight && ship.nearPlanet >= 0) {
                // Green ring = a burn right now reaches orbit
                Planet *pl = &planets[ship.nearPlanet];
                bool canOrbit = !ship.burnUsed && VecLength(OrbitBurn(&ship, planets, center)) <= BURN_POWER;
                Color ringColor = canOrbit ? GREEN : RED;
                DrawCircleV(PlanetPos(pl, center), GravityZone(pl), Fade(ringColor, 0.12f));
                DrawCircleLinesV(PlanetPos(pl, center), GravityZone(pl), ringColor);
            }
            DrawTrail();
            if (inFlight && braking && ship.brakeFuel > 0.0f) {
                // Retro rocket fires forward
                Vector2 dir = VecScale(heading, 1.0f / fmaxf(VecLength(heading), 0.001f));
                for (int i = 0; i < 3; i++) {
                    Vector2 spread = { (Rand01() - 0.5f) * 40.0f, (Rand01() - 0.5f) * 40.0f };
                    AddParticle(VecAdd(ship.pos, VecScale(dir, 6.0f)), VecAdd(VecScale(dir, 130.0f), spread),
                                0.25f, 2.5f, ORANGE);
                }
            }
            DrawShip(ship.pos, heading);
        }
        DrawParticles(dt);

        // ---- HUD ----
        int flybys = 0, orbits = 0;
        for (int i = 0; i < planetCount; i++) {
            flybys += flybyDone[i];
            orbits += orbitDone[i];
        }
        DrawPanel(12, 12, 150, inFlight ? 124 : 98);
        DrawLabel(TextFormat("Flybys  %d/%d", flybys, planetCount), 26, 18, 24, WHITE);
        DrawLabel(TextFormat("Orbits  %d/%d", orbits, planetCount), 26, 46, 24, WHITE);
        DrawLabel(autoOrbit ? "Auto orbit  ON" : "Auto orbit  OFF", 26, 76, 20, autoOrbit ? GREEN : GRAY);
        if (inFlight) {
            DrawLabel("Brake", 26, 102, 20, LIGHTGRAY);
            DrawRectangleRounded((Rectangle){ 76, 108, 74, 10 }, 1.0f, 6, (Color){ 60, 66, 90, 255 });
            if (ship.brakeFuel > 1.0f) {
                DrawRectangleRounded((Rectangle){ 76, 108, 74.0f * ship.brakeFuel / BRAKE_FUEL, 10 }, 1.0f, 6, ORANGE);
            }
        }
        const char *help = "Hold left mouse, pull back, release to launch - A: auto orbit";
        if (aiming) help = "Release to launch - right click to cancel";
        else if (inFlight && ship.nearPlanet >= 0 && !ship.burnUsed && autoOrbit) help = "Auto orbit will fire when it can - hold S: brake";
        else if (inFlight && ship.nearPlanet >= 0 && !ship.burnUsed) help = "SPACE or click on green: orbit. Do nothing: flyby. Hold S: brake";
        else if (inFlight) help = "Hold S or Down: brake - R: new probe";
        DrawPanel(12, screenHeight - 42, LabelWidth(help, 20) + 28, 30);
        DrawLabel(help, 26, screenHeight - 37, 20, LIGHTGRAY);
        if (messageTime > 0.0f) {
            float w = LabelWidth(message, 32), fade = Saturate(messageTime * 2.0f);
            DrawRectangleRounded((Rectangle){ (screenWidth - w) / 2 - 20, 14, w + 40, 44 }, 0.4f, 8,
                                 Fade((Color){ 12, 18, 38, 255 }, 0.85f * fade));
            DrawLabel(message, (screenWidth - w) / 2, 20, 32, Fade((Color){ 255, 224, 110, 255 }, fade));
        }

        EndDrawing();
    }

    UnloadArt();
    free(materials);
    CloseWindow();
    return 0;
}




