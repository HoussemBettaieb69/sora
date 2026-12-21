// How the planets and the probe move.
//
// Main idea: only one body pulls the probe at a time.
//   - Far from every planet, the Sun pulls it.
//   - Inside a planet's "gravity zone", only that planet pulls it.
// Real mission planners use the same simplification ("patched conics").
#include "physics.h"
#include "helpers.h"

// The probe has to go a little past the edge of a zone to leave it,
// otherwise it could flicker in and out.
#define ZONE_EXIT 1.05f

static const material materials[] = {
    // name, density, max temperature, heat rate, durability
    { "Aluminum alloy",  1.0f, 300.0f,  1.00f, 4.0f },
    { "Titanium alloy",  1.7f, 600.0f,  0.75f, 8.0f },
    { "Stainless steel", 2.5f, 700.0f,  0.90f, 9.0f },
    { "Tungsten",        3.5f, 1200.0f, 0.80f, 9.0f },
    { "Ceramic",         1.3f, 1000.0f, 0.35f, 3.0f },
    { "Carbon-carbon",   1.5f, 1100.0f, 0.50f, 6.0f },
};

// ---------------------------------------------------------------- Planets

// Point on a circle around center: turns the angle into x and y
Vector2 OrbitPos(const Planet *p, Vector2 center) {
    return (Vector2){ center.x + cosf(p->angle) * p->distance, center.y + sinf(p->angle) * p->distance };
}

Vector2 PlanetPos(const Planet *p) {
    return OrbitPos(p, SUN_POS);
}

// A planet on a circle always moves at a right angle to the line towards the Sun
Vector2 PlanetVel(const Planet *p) {
    float v = p->speed * p->distance;
    return (Vector2){ -sinf(p->angle) * v, cosf(p->angle) * v };
}

// Radius of the zone where the planet's gravity replaces the Sun's
float GravityZone(const Planet *p) {
    return p->radius * 2.2f + 8.0f;
}

void MovePlanet(Planet *p) {
    p->angle = fmodf(p->angle + p->speed * STEP, 2.0f * PI);
}

void MovePlanets(Planet *planets) {
    for (int i = 0; i < PLANET_COUNT; i++) MovePlanet(&planets[i]);
}

// ----------------------------------------------------------------- Flight

// Newton's law: the pull is GRAVITY * mass / distance^2, towards the body.
// offset goes from the body to the probe. Dividing by d^3 instead of d^2
// also turns offset into a direction of length 1.
static Vector2 GravityAt(Vector2 offset, float mass) {
    float d = fmaxf(VecLength(offset), 1.0f);
    return VecScale(offset, -GRAVITY * mass / (d * d * d));
}

// One step of movement: gravity changes the velocity, velocity changes the position
static void ApplyGravity(Vector2 *pos, Vector2 *velocity, Vector2 offset, float mass) {
    *velocity = VecAdd(*velocity, VecScale(GravityAt(offset, mass), STEP));
    *pos = VecAdd(*pos, VecScale(*velocity, STEP));
}

// Position and velocity of the probe as seen from the planet it is near
static void RelativeToPlanet(const probe *p, const Planet *planet, Vector2 *offset, Vector2 *velocity) {
    *offset = VecSub(p->pos, PlanetPos(planet));
    *velocity = VecSub(p->velocity, PlanetVel(planet));
}

// Inside a gravity zone we simulate the probe as seen from the planet, then add
// the planet's own movement back. The planet carries the probe along, so orbits
// are stable, and a flyby can speed the probe up or slow it down (gravity assist).
static ProbeEvent StepNearPlanet(probe *p, Planet *planets) {
    Planet *planet = &planets[p->nearPlanet];
    Vector2 offset, velocity;
    RelativeToPlanet(p, planet, &offset, &velocity);
    Vector2 before = offset;
    ApplyGravity(&offset, &velocity, offset, planet->mass);

    MovePlanets(planets);
    p->pos = VecAdd(PlanetPos(planet), offset);
    p->velocity = VecAdd(PlanetVel(planet), velocity);

    if (p->orbiting) return EV_NONE;
    if (VecLength(offset) < planet->radius) return EV_CRASH;

    p->swept += VecAngle(before, offset);
    if (fabsf(p->swept) >= 2.0f * PI) {     // a full turn: it is in orbit
        p->orbiting = true;
        return EV_ORBIT;
    }
    if (VecLength(offset) > GravityZone(planet) * ZONE_EXIT) return EV_FLYBY;
    return EV_NONE;
}

// Checks if the probe has just entered a planet's gravity zone
static ProbeEvent CheckGravityZones(probe *p, const Planet *planets) {
    for (int i = 0; i < PLANET_COUNT; i++) {
        float distance = VecDistance(p->pos, PlanetPos(&planets[i]));
        float zone = GravityZone(&planets[i]);

        if (i == EARTH && !p->leftEarth) {
            if (distance > zone * ZONE_EXIT) p->leftEarth = true;
            continue;
        }
        if (distance < zone) {
            p->nearPlanet = i;
            p->swept = 0.0f;
            p->entrySpeed = VecLength(p->velocity);
            return EV_ENTER;
        }
    }
    return EV_NONE;
}

static ProbeEvent StepAroundSun(probe *p, Planet *planets) {
    Vector2 offset = VecSub(p->pos, SUN_POS);
    ApplyGravity(&p->pos, &p->velocity, offset, SUN_MASS);
    MovePlanets(planets);

    float sunDistance = VecDistance(p->pos, SUN_POS);
    if (sunDistance < SUN_RADIUS) return EV_SUN;
    if (sunDistance > LOST_DISTANCE) return EV_LOST;
    return CheckGravityZones(p, planets);
}

// Moves the planets and the probe forward by one STEP and says what happened.
// After EV_FLYBY the caller must set nearPlanet back to NO_PLANET.
ProbeEvent StepProbe(probe *p, Planet *planets) {
    if (p->nearPlanet != NO_PLANET) return StepNearPlanet(p, planets);
    return StepAroundSun(p, planets);
}

// --------------------------------------------------------- Probe controls

probe NoProbe(void) {
    return (probe){ .nearPlanet = NO_PLANET };
}

bool IsInFlight(const probe *p) {
    return p->launched && !p->orbiting;
}

// New probe on Earth's surface, flying opposite to the pull. Longer pull = faster.
probe LaunchProbe(const Planet *planets, Vector2 pull) {
    const Planet *earth = &planets[EARTH];
    Vector2 direction = VecScale(pull, -1.0f / fmaxf(VecLength(pull), 1.0f));

    probe p = NoProbe();
    p.pos = VecAdd(PlanetPos(earth), VecScale(direction, earth->radius + 3.0f));
    p.velocity = VecScale(pull, -PULL_POWER);
    p.material = 0;
    p.mass = materials[p.material].density;
    p.launched = true;
    p.brakeFuel = BRAKE_FUEL;
    return p;
}

// Change of velocity needed to be in a circular orbit from here.
// A circular orbit needs the speed sqrt(GRAVITY * mass / distance),
// at a right angle to the line between the planet and the probe.
static Vector2 OrbitBurn(const probe *p, const Planet *planets) {
    const Planet *planet = &planets[p->nearPlanet];
    Vector2 offset, velocity;
    RelativeToPlanet(p, planet, &offset, &velocity);

    float d = VecLength(offset);
    float speed = sqrtf(GRAVITY * planet->mass / d);
    // Keep turning the same way around the planet: +1 or -1
    float side = (offset.x * velocity.y - offset.y * velocity.x >= 0.0f) ? 1.0f : -1.0f;
    Vector2 target = { -offset.y / d * speed * side, offset.x / d * speed * side };
    return VecSub(target, velocity);
}

bool CanReachOrbit(const probe *p, const Planet *planets) {
    return !p->burnUsed && VecLength(OrbitBurn(p, planets)) <= BURN_POWER;
}

// Uses the only burn. Returns true if it was strong enough to reach orbit.
bool FireOrbitBurn(probe *p, const Planet *planets) {
    Vector2 burn = OrbitBurn(p, planets);
    p->orbiting = CanReachOrbit(p, planets);
    p->burnUsed = true;
    p->velocity = VecAdd(p->velocity, VecLimit(burn, BURN_POWER));
    return p->orbiting;
}

// Brakes for one STEP. Near a planet, it slows the probe relative to that planet.
void BrakeProbe(probe *p, const Planet *planets) {
    Vector2 reference = { 0 };
    if (p->nearPlanet != NO_PLANET) reference = PlanetVel(&planets[p->nearPlanet]);

    Vector2 velocity = VecSub(p->velocity, reference);
    float speed = VecLength(velocity);
    float cut = fminf(fminf(BRAKE_RATE * STEP, p->brakeFuel), speed);
    if (cut <= 0.0f) return;

    p->brakeFuel -= cut;
    p->velocity = VecAdd(reference, VecScale(velocity, (speed - cut) / speed));
}
