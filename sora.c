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
}probe;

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

    InitWindow(screenWidth, screenHeight, "Simple Solar System");
    SetTargetFPS(60);

    Planet planets[] = {
        { 70.0f,  5.0f,  2.4f, 0.0f, GRAY },       // Mercury
        { 110.0f, 8.0f,  1.8f, 1.0f, ORANGE },      // Venus
        { 155.0f, 9.0f,  1.4f, 2.0f, BLUE },       // Earth
        { 200.0f, 7.0f,  1.1f, 3.0f, RED },        // Mars
        { 270.0f, 20.0f, 0.6f, 4.0f, BEIGE },     // Jupiter
        { 345.0f, 17.0f, 0.4f, 5.0f, GOLD },       // Saturn
        { 405.0f, 12.0f, 0.3f, 0.5f, SKYBLUE },    // Uranus
        { 440.0f, 11.0f, 0.2f, 1.5f, DARKBLUE }    // Neptune
    };
    Planet moon = { 22.0f, 3.0f, 5.0f, 0.0f, LIGHTGRAY, 0.0f };
    int planetCount = sizeof(planets) / sizeof(planets[0]);

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();

        for (int i = 0; i < planetCount; i++) {
            planets[i].angle += planets[i].speed * dt;
        }
        moon.angle += moon.speed * dt;
        BeginDrawing();
        ClearBackground(BLACK);

        // Draw Sun
        DrawCircleV(center, 35.0f, YELLOW);
        //Draw astroid belt
        DrawRing(center, 228.0f, 232.0f, 0.0f, 360.0f, 64, Fade(DARKBROWN, 0.25f));
        //Draw kuiper belt
        DrawRing(center, 455.0f, 467.0f, 0.0f, 360.0f, 64, Fade(DARKGRAY, 0.25f));

        // Draw Orbits and Planets
        for (int i = 0; i < planetCount; i++) {
            DrawCircleLines((int)center.x, (int)center.y, planets[i].distance, DARKGRAY);

            float x = center.x + cosf(planets[i].angle) * planets[i].distance;
            float y = center.y + sinf(planets[i].angle) * planets[i].distance;
            DrawCircleV((Vector2){ x, y }, planets[i].radius, planets[i].color);
            if (i == 5) { //5 is saturn position in the planet list 
                DrawRing((Vector2){ x, y }, planets[i].radius+1.0f, planets[i].radius + 3.0f, 0.0f, 360.0f, 32, Fade(WHITE, 0.35f));
        }
            if (i == 2) {//2 is the earth position in the planet list
            // moon orbit circle follows Earth
            DrawCircleLines((int)x, (int)y, moon.distance, Fade(DARKGRAY, 0.5f));

            // moon = Earth's position + its own offset
            float mx = x + cosf(moon.angle) * moon.distance;
            float my = y + sinf(moon.angle) * moon.distance;
            DrawCircleV((Vector2){ mx, my }, moon.radius, moon.color);
        }
    }

        EndDrawing();
    }

    free(materials);
    CloseWindow();
    return 0;
}




