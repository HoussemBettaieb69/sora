// Small math functions used by the other files
#ifndef HELPERS_H
#define HELPERS_H

#include <math.h>
#include "raylib.h"

// ---- Vectors (a position, a velocity or a direction) ----
static inline Vector2 VecAdd(Vector2 a, Vector2 b) { return (Vector2){ a.x + b.x, a.y + b.y }; }
static inline Vector2 VecSub(Vector2 a, Vector2 b) { return (Vector2){ a.x - b.x, a.y - b.y }; }
static inline Vector2 VecScale(Vector2 v, float k) { return (Vector2){ v.x * k, v.y * k }; }
static inline float VecLength(Vector2 v) { return sqrtf(v.x * v.x + v.y * v.y); }
static inline float VecDistance(Vector2 a, Vector2 b) { return VecLength(VecSub(a, b)); }
// Signed angle from a to b
static inline float VecAngle(Vector2 a, Vector2 b) { return atan2f(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y); }
// Shortens v if it is longer than max
static inline Vector2 VecLimit(Vector2 v, float max) {
    float len = VecLength(v);
    return len > max ? VecScale(v, max / len) : v;
}

// ---- Numbers and colors ----
// Keeps x between 0 and 1
static inline float Saturate(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
// Goes smoothly from 0 (when x is a) to 1 (when x is b)
static inline float Smooth(float a, float b, float x) {
    x = Saturate((x - a) / (b - a));
    return x * x * (3.0f - 2.0f * x);
}
// Random number between 0 and 1
static inline float Rand01(void) { return GetRandomValue(0, 10000) / 10000.0f; }
// Blends two colors: t = 0 gives a, t = 1 gives b
static inline Color Mix(Color a, Color b, float t) {
    t = Saturate(t);
    return (Color){ (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                    (unsigned char)(a.b + (b.b - a.b) * t), 255 };
}

#endif
