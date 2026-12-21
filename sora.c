// Solar system game: pull back like a slingshot to launch a probe from Earth,
// then fly past a planet (flyby) or brake into orbit around it.
//
// How the project is organised:
//   sora.c      the game: main loop, player input, score, text on screen
//   physics.c   how planets and the probe move (gravity, launch, brakes, orbit)
//   graphics.c  drawing: planets, probe, trail, particles, aiming preview
//   textures.c  generates the planet, Sun and nebula images at startup
//   helpers.h   small math functions used everywhere
//
// Every frame does the same three things: HandleInput, UpdateGame, DrawGame.
#include <stdio.h>
#include "raylib.h"
#include "helpers.h"
#include "physics.h"
#include "graphics.h"

#define MAX_PULL 130.0f         // longest slingshot pull, in pixels
#define MIN_PULL 12.0f          // shorter pulls cancel the shot
#define MESSAGE_SECONDS 3.0f

// Speed of time in each situation (1 = normal)
#define TIME_NORMAL 1.0f
#define TIME_FLYING 0.35f
#define TIME_NEAR_PLANET 0.15f

// Everything the game needs to remember between two frames
typedef struct {
    Planet planets[PLANET_COUNT];
    Planet moon;                // its "distance" is measured from Earth
    probe ship;

    // Player input
    bool aiming;
    bool braking;
    Vector2 pressPos;           // where the mouse was pressed
    Vector2 pull;               // slingshot pull: from pressPos to the mouse

    // Time
    float timeScale;
    float accumulator;          // time waiting to be simulated
    float worldTime;            // total simulated time, moves the asteroids

    // Score and message
    bool flybyDone[PLANET_COUNT];
    bool orbitDone[PLANET_COUNT];
    char message[128];
    float messageTime;          // seconds left on screen
} Game;

static Game NewGame(void) {
    Game game = {
        .planets = {
            // distance, radius, speed, start angle, color, mass, name
            [MERCURY] = { 70.0f,  5.0f,  2.4f, 0.0f, GRAY,     6.0f,  "Mercury" },
            [VENUS]   = { 110.0f, 8.0f,  1.8f, 1.0f, ORANGE,   14.0f, "Venus" },
            [EARTH]   = { 155.0f, 9.0f,  1.4f, 2.0f, BLUE,     16.0f, "Earth" },
            [MARS]    = { 200.0f, 7.0f,  1.1f, 3.0f, RED,      9.0f,  "Mars" },
            [JUPITER] = { 270.0f, 20.0f, 0.6f, 4.0f, BEIGE,    70.0f, "Jupiter" },
            [SATURN]  = { 345.0f, 17.0f, 0.4f, 5.0f, GOLD,     50.0f, "Saturn" },
            [URANUS]  = { 405.0f, 12.0f, 0.3f, 0.5f, SKYBLUE,  28.0f, "Uranus" },
            [NEPTUNE] = { 440.0f, 11.0f, 0.2f, 1.5f, DARKBLUE, 28.0f, "Neptune" },
        },
        .moon = { 22.0f, 3.0f, 5.0f, 0.0f, LIGHTGRAY, 0.0f, "Moon" },
        .ship = NoProbe(),
        .timeScale = TIME_NORMAL,
    };
    return game;
}

static void ShowMessage(Game *game, const char *text) {
    snprintf(game->message, sizeof(game->message), "%s", text);
    game->messageTime = MESSAGE_SECONDS;
}

// ---------------------------------------------------------------- 1. INPUT

// The player asked for the orbit burn. It only works near a planet, once per probe.
static void TryOrbitBurn(Game *game) {
    probe *ship = &game->ship;
    if (ship->nearPlanet == NO_PLANET || ship->burnUsed) return;

    const char *name = game->planets[ship->nearPlanet].name;
    AddBurst(ship->pos, 40, 90.0f, ORANGE);
    if (FireOrbitBurn(ship, game->planets)) {
        game->orbitDone[ship->nearPlanet] = true;
        ShowMessage(game, TextFormat("In orbit around %s!", name));
    } else {
        ShowMessage(game, TextFormat("Too fast to orbit %s - burn wasted", name));
    }
}

// Follows the mouse while aiming, launches when the button is released
static void UpdateAiming(Game *game) {
    game->pull = VecLimit(VecSub(GetMousePosition(), game->pressPos), MAX_PULL);

    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        game->aiming = false;
    } else if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        game->aiming = false;
        if (VecLength(game->pull) >= MIN_PULL) {
            game->ship = LaunchProbe(game->planets, game->pull);
            game->messageTime = 0.0f;
            ClearTrail();
            AddBurst(game->ship.pos, 25, 60.0f, SKYBLUE);
        }
    }
}

static void HandleInput(Game *game) {
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    game->braking = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);

    if (IsKeyPressed(KEY_R)) {
        game->ship = NoProbe();
        game->aiming = false;
    } else if (IsInFlight(&game->ship)) {
        if (click || IsKeyPressed(KEY_SPACE)) TryOrbitBurn(game);
    } else if (click) {
        game->aiming = true;
        game->pressPos = GetMousePosition();
    }

    if (game->aiming) UpdateAiming(game);
}

// --------------------------------------------------------------- 2. UPDATE

// Reacts to what the physics says happened to the probe
static void HandleProbeEvent(Game *game, ProbeEvent event) {
    probe *ship = &game->ship;
    int planet = ship->nearPlanet;
    const char *name = planet == NO_PLANET ? "" : game->planets[planet].name;

    switch (event) {
        case EV_NONE:
        case EV_ENTER:
            break;
        case EV_FLYBY:
            game->flybyDone[planet] = true;
            ShowMessage(game, TextFormat("Flyby of %s! Speed %+.0f", name,
                                         VecLength(ship->velocity) - ship->entrySpeed));
            ship->nearPlanet = NO_PLANET;
            break;
        case EV_ORBIT:
            game->orbitDone[planet] = true;
            ShowMessage(game, TextFormat("In orbit around %s!", name));
            break;
        case EV_CRASH:
            ShowMessage(game, TextFormat("Crashed into %s", name));
            AddBurst(ship->pos, 90, 120.0f, ORANGE);
            *ship = NoProbe();
            break;
        case EV_SUN:
            ShowMessage(game, "Burned up in the Sun");
            AddBurst(ship->pos, 90, 120.0f, ORANGE);
            *ship = NoProbe();
            break;
        case EV_LOST:
            ShowMessage(game, "Probe lost in deep space");
            *ship = NoProbe();
            break;
    }
}

// Time stops while aiming, and slows down in flight so the player can react
static void UpdateTimeScale(Game *game, float dt) {
    if (game->aiming) {
        game->timeScale = 0.0f;
        return;
    }
    float target = TIME_NORMAL;
    if (IsInFlight(&game->ship)) {
        target = game->ship.nearPlanet == NO_PLANET ? TIME_FLYING : TIME_NEAR_PLANET;
    }
    game->timeScale += (target - game->timeScale) * fminf(dt * 12.0f, 1.0f);   // smooth change
}

// Moves everything forward by one small physics step
static void StepWorld(Game *game) {
    game->worldTime += STEP;
    MovePlanet(&game->moon);

    if (!game->ship.launched) {
        MovePlanets(game->planets);
        return;
    }
    if (game->braking && !game->ship.orbiting) BrakeProbe(&game->ship, game->planets);
    ProbeEvent event = StepProbe(&game->ship, game->planets);   // also moves the planets
    AddTrailPoint(game->ship.pos);
    HandleProbeEvent(game, event);
}

// Frames can be short or long, but physics always advances in equal steps.
// That keeps it stable, and makes the aiming preview match the real flight.
static void UpdateGame(Game *game, float dt) {
    UpdateTimeScale(game, dt);
    game->accumulator += fminf(dt, 0.1f) * game->timeScale;
    while (game->accumulator >= STEP) {
        game->accumulator -= STEP;
        StepWorld(game);
    }
    game->messageTime -= dt;
}

// ----------------------------------------------------------------- 3. DRAW

static void DrawSolarSystem(const Game *game) {
    DrawSpace(game->worldTime);
    for (int i = 0; i < PLANET_COUNT; i++) {
        DrawOrbit(SUN_POS, &game->planets[i], game->planets[i].color, 0.75f);
    }
    DrawSun();
    for (int i = 0; i < PLANET_COUNT; i++) {
        const Planet *planet = &game->planets[i];
        Vector2 pos = PlanetPos(planet);
        DrawBody(i, pos, planet->radius, planet->color, 1.0f);
        if (i == EARTH) {
            DrawOrbit(pos, &game->moon, LIGHTGRAY, 0.5f);
            DrawBody(MOON, OrbitPos(&game->moon, pos), game->moon.radius, game->moon.color, 1.0f);
        }
    }
}

static void DrawSlingshot(const Game *game) {
    const Planet *earth = &game->planets[EARTH];
    Vector2 earthPos = PlanetPos(earth);
    Vector2 pulled = VecAdd(earthPos, game->pull);
    float length = VecLength(game->pull);
    float power = length / MAX_PULL;    // 0 to 1
    Color bandColor = Mix((Color){ 90, 220, 140, 255 }, (Color){ 255, 80, 60, 255 }, power);
    Vector2 heading = { 0, -1 };

    if (power > 0.02f) {
        // Two elastic bands from the sides of Earth to the probe
        Vector2 side = VecScale((Vector2){ -game->pull.y, game->pull.x }, earth->radius / length);
        DrawLineEx(VecAdd(earthPos, side), pulled, 2.5f, bandColor);
        DrawLineEx(VecSub(earthPos, side), pulled, 2.5f, bandColor);
        heading = VecScale(game->pull, -1.0f);
    }
    if (length >= MIN_PULL) {
        DrawPreview(LaunchProbe(game->planets, game->pull), game->planets);
        DrawLabel(TextFormat("%.0f%%", 100.0f * power), pulled.x + 14, pulled.y - 10, 20, bandColor);
    }
    DrawShip(pulled, heading);
}

static void DrawLaunchedProbe(const Game *game) {
    const probe *ship = &game->ship;
    Vector2 heading = ship->velocity;

    if (ship->nearPlanet != NO_PLANET) {
        const Planet *planet = &game->planets[ship->nearPlanet];
        heading = VecSub(heading, PlanetVel(planet));
        if (IsInFlight(ship)) {
            // Green ring = an orbit burn right now would work
            Color ringColor = CanReachOrbit(ship, game->planets) ? GREEN : RED;
            DrawCircleV(PlanetPos(planet), GravityZone(planet), Fade(ringColor, 0.12f));
            DrawCircleLinesV(PlanetPos(planet), GravityZone(planet), ringColor);
        }
    }
    DrawTrail();
    if (IsInFlight(ship) && game->braking && ship->brakeFuel > 0.0f) AddBrakeFlame(ship->pos, heading);
    DrawShip(ship->pos, heading);
}

static void DrawScore(const Game *game) {
    bool inFlight = IsInFlight(&game->ship);
    int flybys = 0, orbits = 0;
    for (int i = 0; i < PLANET_COUNT; i++) {
        flybys += game->flybyDone[i];
        orbits += game->orbitDone[i];
    }
    DrawPanel(12, 12, 150, inFlight ? 98 : 68);
    DrawLabel(TextFormat("Flybys  %d/%d", flybys, PLANET_COUNT), 26, 18, 24, WHITE);
    DrawLabel(TextFormat("Orbits  %d/%d", orbits, PLANET_COUNT), 26, 46, 24, WHITE);

    if (inFlight) {
        float fuel = game->ship.brakeFuel;
        DrawLabel("Brake", 26, 78, 20, LIGHTGRAY);
        DrawRectangleRounded((Rectangle){ 76, 84, 74, 10 }, 1.0f, 6, (Color){ 60, 66, 90, 255 });
        if (fuel > 1.0f) DrawRectangleRounded((Rectangle){ 76, 84, 74.0f * fuel / BRAKE_FUEL, 10 }, 1.0f, 6, ORANGE);
    }
}

static void DrawHelp(const Game *game) {
    const probe *ship = &game->ship;
    const char *help = "Hold left mouse, pull back, release to launch";
    if (game->aiming) {
        help = "Release to launch - right click to cancel";
    } else if (IsInFlight(ship)) {
        bool canBurn = ship->nearPlanet != NO_PLANET && !ship->burnUsed;
        help = canBurn ? "SPACE or click on green: orbit. Do nothing: flyby. Hold S: brake"
                       : "Hold S or Down: brake - R: new probe";
    }
    DrawPanel(12, SCREEN_HEIGHT - 42, LabelWidth(help, 20) + 28, 30);
    DrawLabel(help, 26, SCREEN_HEIGHT - 37, 20, LIGHTGRAY);
}

static void DrawMessage(const Game *game) {
    if (game->messageTime <= 0.0f) return;
    float width = LabelWidth(game->message, 32);
    float left = (SCREEN_WIDTH - width) / 2;
    float fade = Saturate(game->messageTime * 2.0f);    // fades out in the last half second
    DrawRectangleRounded((Rectangle){ left - 20, 14, width + 40, 44 }, 0.4f, 8,
                         Fade((Color){ 12, 18, 38, 255 }, 0.85f * fade));
    DrawLabel(game->message, left, 20, 32, Fade((Color){ 255, 224, 110, 255 }, fade));
}

static void DrawGame(const Game *game, float dt) {
    BeginDrawing();
    ClearBackground(BLACK);

    DrawSolarSystem(game);
    if (game->aiming) DrawSlingshot(game);
    else if (game->ship.launched) DrawLaunchedProbe(game);
    DrawParticles(dt);

    DrawScore(game);
    DrawHelp(game);
    DrawMessage(game);
    EndDrawing();
}

// ------------------------------------------------------------------- MAIN

int main(void) {
    SetConfigFlags(FLAG_MSAA_4X_HINT);  // smooth edges
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Simple Solar System");
    SetTargetFPS(60);
    LoadGraphics();

    Game game = NewGame();
    while (!WindowShouldClose()) {
        float dt = GetFrameTime();      // seconds since the last frame
        HandleInput(&game);
        UpdateGame(&game, dt);
        DrawGame(&game, dt);
    }

    UnloadGraphics();
    CloseWindow();
    return 0;
}
