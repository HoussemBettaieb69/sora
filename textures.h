// Images of the planets, the Sun and the background, generated at startup
#ifndef TEXTURES_H
#define TEXTURES_H

#include "raylib.h"
#include "physics.h"

#define BALL_SIZE 128           // width of a planet image, in pixels
#define BALL_EDGE 60.0f         // radius of the planet inside that image

// Bodies that have an image: the 8 planets (see physics.h), then these two
enum { MOON = PLANET_COUNT, SUN, BODY_COUNT };

typedef struct {
    Texture2D balls[BODY_COUNT];
    Texture2D shade;    // night side of a planet, drawn on top of it
    Texture2D glow;     // soft round light
    Texture2D ring;     // Saturn's ring seen from above
    Texture2D nebula;   // colored clouds in the background
} Textures;
extern Textures textures;

void LoadTextures(void);
void UnloadTextures(void);

#endif
