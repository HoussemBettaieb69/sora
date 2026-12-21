// How the planets and the probe move
#ifndef PHYSICS_H
#define PHYSICS_H

#include <stdbool.h>
#include "raylib.h"

#define SCREEN_WIDTH 1080
#define SCREEN_HEIGHT 960
#define SUN_POS ((Vector2){ SCREEN_WIDTH / 2.0f, SCREEN_HEIGHT / 2.0f })

// ---- Values to change the feel of the game ----
#define SUN_RADIUS 35.0f
#define SUN_MASS 150.0f
#define GRAVITY 10000.0f        // strength of all gravity
#define PULL_POWER 3.2f         // launch speed per pixel of pull
#define BURN_POWER 230.0f       // how much speed the orbit burn can change
#define BRAKE_FUEL 200.0f       // total speed the brake can remove, per probe
#define BRAKE_RATE 300.0f       // how fast the brake removes it
#define LOST_DISTANCE 700.0f    // farther than this from the Sun, the probe is lost
#define STEP (1.0f / 240.0f)    // length of one physics step, in seconds

enum { MERCURY, VENUS, EARTH, MARS, JUPITER, SATURN, URANUS, NEPTUNE, PLANET_COUNT };
#define NO_PLANET (-1)

typedef struct {
    float distance;     // from the Sun
    float radius;
    float speed;        // radians per second around the Sun
    float angle;
    Color color;
    float mass;
    const char *name;
} Planet;

typedef struct {
    const char *name;
    float density;
    float maxTemperature;
    float heatRate;
    float durability;
} material;

typedef struct {
    Vector2 pos;
    Vector2 velocity;
    float mass;
    int material;       // index in the materials table
    bool launched;
    bool orbiting;
    int nearPlanet;     // planet whose gravity we are in, or NO_PLANET
    bool leftEarth;     // Earth's gravity is ignored until we get away from it
    bool burnUsed;      // only one orbit burn per probe
    float brakeFuel;    // speed the brake can still remove
    float swept;        // angle travelled around nearPlanet, in radians
    float entrySpeed;   // speed when we entered nearPlanet's gravity
} probe;

// What happened to the probe during one step
typedef enum {
    EV_NONE,
    EV_ENTER,   // entered a planet's gravity zone
    EV_FLYBY,   // left it again
    EV_ORBIT,   // went all the way around the planet
    EV_CRASH,   // hit the planet
    EV_SUN,     // hit the Sun
    EV_LOST     // flew too far away
} ProbeEvent;

// Planets
Vector2 OrbitPos(const Planet *p, Vector2 center);
Vector2 PlanetPos(const Planet *p);
Vector2 PlanetVel(const Planet *p);
float GravityZone(const Planet *p);
void MovePlanet(Planet *p);
void MovePlanets(Planet *planets);

// Probe
probe NoProbe(void);
probe LaunchProbe(const Planet *planets, Vector2 pull);
bool IsInFlight(const probe *p);
ProbeEvent StepProbe(probe *p, Planet *planets);
bool CanReachOrbit(const probe *p, const Planet *planets);
bool FireOrbitBurn(probe *p, const Planet *planets);
void BrakeProbe(probe *p, const Planet *planets);

#endif
