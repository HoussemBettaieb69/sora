// Draws everything: space, planets, probe, trail, particles and text
#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "raylib.h"
#include "physics.h"
#include "textures.h"   // for the MOON body number

void LoadGraphics(void);
void UnloadGraphics(void);
void DrawSpace(float worldTime);
void DrawSun(void);
void DrawOrbit(Vector2 center, const Planet *p, Color color, float strength);
void DrawBody(int body, Vector2 pos, float radius, Color glow, float alpha);
void DrawShip(Vector2 pos, Vector2 heading);
void DrawPreview(probe p, const Planet *planets);
void ClearTrail(void);
void AddTrailPoint(Vector2 pos);
void DrawTrail(void);
void AddBurst(Vector2 pos, int count, float speed, Color color);
void AddBrakeFlame(Vector2 pos, Vector2 heading);
void DrawParticles(float dt);
void DrawLabel(const char *text, float x, float y, float size, Color color);
float LabelWidth(const char *text, float size);
void DrawPanel(float x, float y, float w, float h);

#endif
