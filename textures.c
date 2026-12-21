// Generates every image with math, so the game needs no image files.
//
// Main idea: "noise" is randomness that changes smoothly from place to place.
// Mixing two colors with it gives natural patterns: land and sea, clouds, dust.
#include "textures.h"
#include "helpers.h"

#define NIGHT_SIDE (-1)

Textures textures;

// ------------------------------------------------------------------ Noise

// Random-looking number from 0 to 1, always the same for the same x, y, z
static float Hash(int x, int y, int z) {
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + (unsigned int)z * 1440662683u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

// Smooth noise: blends the random values at the 8 corners of the cube around the point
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

// Big shapes plus smaller and smaller details, result is around 0..1
static float Clouds(float x, float y, float z) {
    float sum = 0.0f, size = 0.5f;
    for (int i = 0; i < 5; i++) {
        sum += Noise(x, y, z) * size;
        x *= 2.0f; y *= 2.0f; z *= 2.0f; size *= 0.5f;
    }
    return sum;
}

// ----------------------------------------------------------------- Images

// Surface color at a point of a unit sphere (z points to the viewer)
static Color SurfaceColor(int body, float x, float y, float z) {
    float o = body * 17.3f;     // different noise for each body
    float n = Clouds(x * 2.5f + o, y * 2.5f + o, z * 2.5f + o);
    float fine = Clouds(x * 6.0f + o, y * 6.0f, z * 6.0f + o);
    float lat = y + (n - 0.5f) * 0.12f;
    switch (body) {
        case MERCURY: return Mix((Color){ 88, 82, 78, 255 }, (Color){ 196, 186, 174, 255 }, Smooth(0.25f, 0.7f, fine));
        case VENUS: {
            float swirl = Clouds(x * 1.5f + o + n, y * 5.0f + n * 2.0f, z * 1.5f);
            return Mix((Color){ 190, 108, 40, 255 }, (Color){ 255, 222, 150, 255 }, Smooth(0.25f, 0.7f, swirl));
        }
        case EARTH: {
            Color c = Mix((Color){ 12, 52, 130, 255 }, (Color){ 32, 110, 190, 255 }, n);
            Color land = Mix((Color){ 44, 120, 52, 255 }, (Color){ 170, 146, 88, 255 }, Smooth(0.4f, 0.65f, fine));
            c = Mix(c, land, Smooth(0.48f, 0.52f, n));
            c = Mix(c, WHITE, Smooth(0.80f, 0.90f, fabsf(lat)));
            return Mix(c, WHITE, 0.85f * Smooth(0.52f, 0.70f, Clouds(x * 3.0f + 40.0f, y * 5.0f, z * 3.0f)));
        }
        case MARS: {
            Color c = Mix((Color){ 120, 48, 26, 255 }, (Color){ 226, 122, 70, 255 }, Smooth(0.3f, 0.65f, n));
            return Mix(c, (Color){ 250, 240, 235, 255 }, Smooth(0.86f, 0.93f, -lat));
        }
        case JUPITER: {
            float band = 0.5f + 0.5f * sinf(lat * 19.0f + fine * 1.5f);
            Color c = Mix((Color){ 164, 110, 74, 255 }, (Color){ 244, 226, 196, 255 }, band);
            float sx = (x - 0.3f) / 0.24f, sy = (y - 0.36f) / 0.13f;     // the red spot
            return Mix((Color){ 200, 70, 40, 255 }, c, Smooth(0.6f, 1.1f, sx * sx + sy * sy));
        }
        case SATURN: return Mix((Color){ 200, 160, 98, 255 }, (Color){ 250, 228, 172, 255 }, 0.5f + 0.5f * sinf(lat * 15.0f + n));
        case URANUS: return Mix((Color){ 120, 200, 214, 255 }, (Color){ 190, 240, 240, 255 }, 0.5f + 0.4f * sinf(lat * 6.0f));
        case NEPTUNE: {
            Color c = Mix((Color){ 28, 54, 170, 255 }, (Color){ 74, 124, 240, 255 }, 0.5f + 0.5f * sinf(lat * 9.0f + n * 3.0f));
            return Mix(c, WHITE, 0.7f * Smooth(0.60f, 0.75f, Clouds(x * 2.0f + o, y * 9.0f, z * 2.0f)));
        }
        case SUN: {
            Color c = Mix((Color){ 255, 140, 20, 255 }, (Color){ 255, 244, 170, 255 }, Smooth(0.25f, 0.65f, fine));
            return Mix((Color){ 255, 120, 10, 255 }, c, Smooth(0.0f, 0.6f, z));
        }
        default: // the Moon
            return Mix((Color){ 120, 120, 126, 255 }, (Color){ 224, 224, 220, 255 }, Smooth(0.3f, 0.65f, n));
    }
}

// Sends an image to the graphics card, ready to be drawn at any size
static Texture2D UploadImage(Image img) {
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}

// Paints a ball pixel by pixel. For each pixel we find the point (x, y, z) of
// the sphere behind it, then ask SurfaceColor for its color.
// body = NIGHT_SIDE makes the shadow instead, for a light coming from the right.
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
            if (body != NIGHT_SIDE) c = SurfaceColor(body, x, y, z);
            else alpha *= 0.88f * (1.0f - Smooth(-0.15f, 0.75f, x * 0.8f + z * 0.6f));
            c.a = (unsigned char)(255.0f * alpha);
            ImageDrawPixel(&img, px, py, c);
        }
    }
    return UploadImage(img);
}

static void MakeGlowAndRing(void) {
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
    textures.glow = UploadImage(glow);
    textures.ring = UploadImage(ring);
}

static void MakeNebula(void) {
    // Small image, stretched to the screen: clouds are blurry anyway
    int nw = SCREEN_WIDTH / 4, nh = SCREEN_HEIGHT / 4;
    Image nebula = GenImageColor(nw, nh, BLACK);
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            float a = Smooth(0.42f, 0.85f, Clouds(x * 0.016f, y * 0.016f, 3.0f));
            float b = Smooth(0.45f, 0.85f, Clouds(x * 0.013f + 50.0f, y * 0.013f, 9.0f));
            ImageDrawPixel(&nebula, x, y, (Color){ (unsigned char)(5 + 75 * a), (unsigned char)(6 + 18 * a + 44 * b),
                                                   (unsigned char)(16 + 80 * a + 70 * b), 255 });
        }
    }
    textures.nebula = UploadImage(nebula);
}

void LoadTextures(void) {
    for (int i = 0; i < BODY_COUNT; i++) textures.balls[i] = MakeBall(i);
    textures.shade = MakeBall(NIGHT_SIDE);
    MakeGlowAndRing();
    MakeNebula();
}

void UnloadTextures(void) {
    for (int i = 0; i < BODY_COUNT; i++) UnloadTexture(textures.balls[i]);
    UnloadTexture(textures.shade);
    UnloadTexture(textures.glow);
    UnloadTexture(textures.ring);
    UnloadTexture(textures.nebula);
}
