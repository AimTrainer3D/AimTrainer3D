#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER
#include <windows.h>

#include "raylib.h"
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <initializer_list>

enum GameScreen
{
    MENU,
    MODE_SELECT,
    SETTINGS,
    CROSSHAIR,
    PROFILE_SCREEN,
    CUSTOMIZE_SCREEN,
    GAME,
    PAUSED,
    RESULTS
};

enum GameMode
{
    GM_CLASSIC,
    GM_FLICK,
    GM_SURVIVAL,
    GM_TRACKING,
    GM_COUNT
};

enum TargetType
{
    TT_NORMAL,
    TT_GOLD,
    TT_DECOY
};

enum SoundId
{
    SND_SHOT,
    SND_HIT,
    SND_MISS,
    SND_BULLSEYE,
    SND_GOLD,
    SND_DECOY,
    SND_ESCAPE,
    SND_COMBO,
    SND_TICK,
    SND_BEEP,
    SND_GO,
    SND_END,
    SND_TRACK,
    SND_LEVEL,
    SND_TOTAL
};

struct Target
{
    Vector3 position;
    Vector3 startPosition;
    float phase;
    float radius;
    float age;
    float lifetime;   // seconds before it escapes, 0 = never
    int type;
};

struct Star
{
    float x, y, size, speed, alpha;
};

struct Resolution
{
    int width;
    int height;
};

struct Particle
{
    Vector3 position;
    Vector3 velocity;
    float life;
    float maxLife;
    float size;
    Color color;
};

struct Popup
{
    Vector3 position;   // world position, or screen x/y when screenSpace
    char text[28];
    float life;
    float maxLife;
    float size;
    Color color;
    bool screenSpace;
};

struct TargetPalette
{
    Color outer, ring, inner, core, dot;
};

// Menu look: background, accent colour and floating particles.
struct Theme
{
    const char* name;
    const char* description;
    Color accent, accentGlow, accentDark;   // replaces the red used across the UI
    Color bgTop, bgBottom;                  // menu background gradient
    Color particle;
    int particleStyle;                      // 0 none, 1 stars, 2 rain, 3 snow
    float particleLimit;                    // fraction of screen height particles may use
    int scene;                              // 0 plain, 1 neon grid + sun, 2 sunset, 3 void
};

// The real 3D shooting range you play in.
struct Range
{
    const char* name;
    const char* description;
    Color floor, wall, panel, ceiling, back;   // outdoors: ground, berm, mountains
    Color stripBase, stripPeak;                // lights / lane lines (brighten with combo)
    Color skyTop, skyHorizon;                  // outdoor and space backdrops
    int style;                                 // 0 indoor hall, 1 outdoor, 2 space
    bool panels, gridFloor, backDisc, columns, snow, clouds;
    int feature;                               // extra scenery (see RangeFeature)
};

struct HitGhost
{
    Vector3 position;
    float radius;
    float age;
    int type;
};

const int TARGET_COUNT = 6;
const int THEME_COUNT = 16;
const int RANGE_COUNT = 16;
const int MAX_GHOSTS = 10;
const int SOUND_PACKS = 5;
const int VOICES = 3;
const int MAX_CROSSHAIRS = 512;
const int STARS_COUNT = 150;
const int MAX_PARTICLES = 220;
const int MAX_POPUPS = 24;
const int HIGH_SCORE_SLOTS = 6;
const int ACH_COUNT = 14;
const int GRAPH_BUCKETS = 60;

const float SURVIVAL_START = 30.0f;
const float SURVIVAL_CAP = 45.0f;

Target targets[TARGET_COUNT];
Star stars[STARS_COUNT];
Particle particles[MAX_PARTICLES];
Popup popups[MAX_POPUPS];

Resolution resolutions[] =
{
    {1280, 720},
    {1366, 768},
    {1600, 900},
    {1920, 1080},
    {2560, 1440}
};

const int RESOLUTION_COUNT = 5;

GameScreen currentScreen = MENU;

Camera3D camera = {};
Font gameFont = {};
bool customFontLoaded = false;

Color RED_MAIN = {255, 32, 32, 255};    // #ff2020
Color RED_DARK = {90, 0, 0, 255};
Color RED_GLOW = {255, 69, 69, 255};    // #ff4545
Color BACKGROUND = {5, 5, 5, 255};      // #050505
Color PANEL = {10, 10, 10, 255};
Color TEXT_WHITE = {255, 255, 255, 255};
Color TEXT_GREY = {170, 170, 170, 255};
Color GOLD_TARGET = {255, 200, 40, 255};
Color DECOY_BLUE = {40, 140, 255, 255};

// The original look. Target colour options rebuild targetPalettes from this.
const TargetPalette defaultPalettes[3] =
{
    // normal (red)
    {Color{35, 7, 12, 255}, Color{255, 32, 32, 255}, Color{55, 8, 16, 255},
     Color{255, 69, 69, 255}, Color{255, 145, 150, 255}},
    // gold: worth 3x, shrinks away after a few seconds
    {Color{60, 42, 0, 255}, Color{255, 200, 40, 255}, Color{95, 60, 0, 255},
     Color{255, 235, 140, 255}, Color{255, 255, 220, 255}},
    // decoy (blue): do NOT shoot
    {Color{0, 22, 45, 255}, Color{40, 140, 255, 255}, Color{0, 45, 95, 255},
     Color{120, 200, 255, 255}, Color{220, 240, 255, 255}}
};

TargetPalette targetPalettes[3] =
{
    defaultPalettes[0], defaultPalettes[1], defaultPalettes[2]
};

enum TargetShape
{
    SHAPE_CIRCLE,
    SHAPE_SQUARE,
    SHAPE_DIAMOND,
    SHAPE_HEXAGON,
    SHAPE_ORB,
    SHAPE_TRIANGLE,
    SHAPE_PENTAGON,
    SHAPE_OCTAGON,
    SHAPE_STAR,
    SHAPE_CROSS,
    SHAPE_HEART,
    SHAPE_COUNT
};

enum RangeFeature
{
    FEAT_NONE,
    FEAT_CRATES,
    FEAT_LAVA,
    FEAT_FOREST,
    FEAT_SNOWPEAKS,
    FEAT_CITY,
    FEAT_UNDERWATER,
    FEAT_CANYON,
    FEAT_ARCADE
};

enum DisplayMode
{
    DISPLAY_WINDOWED,
    DISPLAY_BORDERLESS,     // "windowed fullscreen": fills the screen, other apps still work
    DISPLAY_FULLSCREEN,     // exclusive fullscreen
    DISPLAY_COUNT
};

// Menu themes: one for every shooting range. They restyle the menus and the UI
// accent colour. Pick them separately from the range you actually play in.
const Theme themes[THEME_COUNT] =
{
    {   // 0
        "CLASSIC HALL", "The original arena with red lights",
        Color{255, 32, 32, 255}, Color{255, 69, 69, 255}, Color{90, 0, 0, 255},
        Color{5, 5, 5, 255}, Color{5, 5, 5, 255},
        Color{255, 255, 255, 255}, 1, 1.00f, 0
    },
    {   // 1
        "NEON GRID", "Glowing grid floor and a synthwave sun",
        Color{255, 60, 200, 255}, Color{255, 120, 225, 255}, Color{110, 10, 90, 255},
        Color{12, 0, 34, 255}, Color{48, 4, 72, 255},
        Color{210, 170, 255, 255}, 1, 0.55f, 1
    },
    {   // 2
        "VOID", "Minimal dark room, zero distractions",
        Color{90, 150, 255, 255}, Color{140, 185, 255, 255}, Color{20, 40, 90, 255},
        Color{3, 3, 5, 255}, Color{9, 9, 14, 255},
        Color{255, 255, 255, 255}, 0, 1.00f, 3
    },
    {   // 3
        "ARCTIC BASE", "Cold blue facility with falling snow",
        Color{70, 200, 255, 255}, Color{130, 225, 255, 255}, Color{10, 70, 100, 255},
        Color{8, 22, 40, 255}, Color{24, 62, 96, 255},
        Color{255, 255, 255, 255}, 3, 1.00f, 0
    },
    {   // 4
        "DATA CENTER", "Dark server hall with glowing green columns",
        Color{60, 255, 110, 255}, Color{130, 255, 160, 255}, Color{0, 80, 30, 255},
        Color{0, 6, 2, 255}, Color{2, 26, 10, 255},
        Color{80, 255, 130, 255}, 2, 1.00f, 0
    },
    {   // 5
        "DESERT DUSK", "Open range at sunset with distant mountains",
        Color{255, 150, 60, 255}, Color{255, 195, 110, 255}, Color{110, 45, 10, 255},
        Color{16, 6, 40, 255}, Color{40, 12, 54, 255},
        Color{255, 220, 200, 255}, 1, 0.50f, 2
    },
    {   // 6
        "OPEN FIELD", "Sunny outdoor range with grass and clouds",
        Color{110, 210, 100, 255}, Color{160, 235, 140, 255}, Color{25, 85, 25, 255},
        Color{20, 52, 112, 255}, Color{64, 124, 172, 255},
        Color{255, 255, 255, 255}, 1, 0.40f, 4
    },
    {   // 7
        "COSMOS", "Floating platform in deep space with a ringed planet",
        Color{150, 110, 255, 255}, Color{190, 160, 255, 255}, Color{50, 30, 110, 255},
        Color{2, 2, 10, 255}, Color{18, 10, 44, 255},
        Color{255, 255, 255, 255}, 1, 1.00f, 5
    },
    {   // 8
        "WAREHOUSE", "Industrial warehouse with crates and hanging lights",
        Color{255, 190, 60, 255}, Color{255, 215, 120, 255}, Color{110, 70, 0, 255},
        Color{14, 12, 10, 255}, Color{44, 36, 28, 255},
        Color{255, 230, 170, 255}, 0, 1.00f, 11
    },
    {   // 9
        "LAVA CAVERN", "Volcanic cave with glowing lava and rising embers",
        Color{255, 90, 30, 255}, Color{255, 140, 70, 255}, Color{110, 30, 0, 255},
        Color{10, 2, 2, 255}, Color{66, 16, 6, 255},
        Color{255, 150, 60, 255}, 4, 1.00f, 12
    },
    {   // 10
        "FOREST", "Sunny forest clearing ringed by tall trees",
        Color{120, 215, 100, 255}, Color{170, 240, 140, 255}, Color{30, 90, 30, 255},
        Color{10, 30, 24, 255}, Color{30, 84, 62, 255},
        Color{240, 255, 150, 255}, 1, 0.85f, 6
    },
    {   // 11
        "SNOWY PEAKS", "Snow-covered mountains with falling snow",
        Color{170, 210, 255, 255}, Color{210, 230, 255, 255}, Color{50, 80, 130, 255},
        Color{14, 26, 54, 255}, Color{76, 106, 156, 255},
        Color{255, 255, 255, 255}, 3, 1.00f, 7
    },
    {   // 12
        "NIGHT CITY", "Neon-lit skyline under a night sky",
        Color{255, 70, 170, 255}, Color{255, 130, 210, 255}, Color{110, 10, 70, 255},
        Color{6, 4, 22, 255}, Color{44, 18, 64, 255},
        Color{190, 200, 255, 255}, 2, 1.00f, 8
    },
    {   // 13
        "UNDERWATER", "Sunlit seabed with coral and rising bubbles",
        Color{80, 220, 240, 255}, Color{140, 240, 250, 255}, Color{10, 80, 100, 255},
        Color{2, 20, 60, 255}, Color{10, 104, 152, 255},
        Color{200, 245, 255, 255}, 4, 1.00f, 9
    },
    {   // 14
        "CANYON", "Red rock canyon with towering walls",
        Color{255, 140, 70, 255}, Color{255, 185, 120, 255}, Color{110, 50, 20, 255},
        Color{40, 16, 24, 255}, Color{150, 72, 52, 255},
        Color{255, 220, 180, 255}, 0, 1.00f, 10
    },
    {   // 15
        "RETRO ARCADE", "Checkerboard floor and glowing neon stripes",
        Color{255, 70, 200, 255}, Color{255, 130, 230, 255}, Color{100, 10, 80, 255},
        Color{10, 6, 24, 255}, Color{34, 10, 56, 255},
        Color{255, 255, 160, 255}, 1, 1.00f, 13
    }
};

// Shooting ranges: the actual 3D arena. Targets keep their own colours in all of them.
const Range ranges[RANGE_COUNT] =
{
    {   // 0
        "CLASSIC HALL", "The original arena with red lights",
        Color{20, 20, 20, 255}, Color{25, 25, 25, 255}, Color{34, 34, 34, 255},
        Color{11, 11, 11, 255}, Color{25, 25, 25, 255},
        Color{200, 28, 28, 255}, Color{255, 95, 95, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, false, false, false, false, false, FEAT_NONE
    },
    {   // 1
        "NEON GRID", "Glowing grid floor and a synthwave sun",
        Color{14, 6, 30, 255}, Color{22, 10, 48, 255}, Color{32, 14, 66, 255},
        Color{8, 4, 22, 255}, Color{20, 8, 44, 255},
        Color{0, 200, 255, 255}, Color{130, 240, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, true, true, false, false, false, FEAT_NONE
    },
    {   // 2
        "VOID", "Minimal dark room, zero distractions",
        Color{10, 10, 12, 255}, Color{12, 12, 15, 255}, Color{16, 16, 20, 255},
        Color{6, 6, 8, 255}, Color{10, 10, 13, 255},
        Color{50, 90, 170, 255}, Color{130, 175, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, false, false, false, FEAT_NONE
    },
    {   // 3
        "ARCTIC BASE", "Cold blue facility with falling snow",
        Color{52, 68, 84, 255}, Color{70, 90, 112, 255}, Color{88, 110, 134, 255},
        Color{40, 54, 70, 255}, Color{66, 86, 108, 255},
        Color{150, 225, 255, 255}, Color{235, 250, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, false, false, false, true, false, FEAT_NONE
    },
    {   // 4
        "DATA CENTER", "Dark server hall with glowing green columns",
        Color{8, 16, 10, 255}, Color{10, 22, 14, 255}, Color{14, 30, 18, 255},
        Color{4, 10, 6, 255}, Color{8, 18, 12, 255},
        Color{0, 200, 70, 255}, Color{140, 255, 170, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, true, false, false, FEAT_NONE
    },
    {   // 5
        "DESERT DUSK", "Open range at sunset with distant mountains",
        Color{104, 62, 48, 255}, Color{84, 48, 44, 255}, Color{58, 26, 60, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{255, 170, 90, 255}, Color{255, 215, 140, 255},
        Color{28, 12, 62, 255}, Color{255, 132, 72, 255},
        1, false, false, false, false, false, false, FEAT_NONE
    },
    {   // 6
        "OPEN FIELD", "Sunny outdoor range with grass and clouds",
        Color{62, 112, 58, 255}, Color{96, 74, 54, 255}, Color{96, 124, 156, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{240, 240, 240, 255}, Color{255, 255, 200, 255},
        Color{64, 124, 214, 255}, Color{196, 228, 252, 255},
        1, false, false, false, false, false, true, FEAT_NONE
    },
    {   // 7
        "COSMOS", "Floating platform in deep space with a ringed planet",
        Color{20, 22, 34, 255}, Color{14, 14, 24, 255}, Color{56, 96, 176, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{120, 80, 255, 255}, Color{205, 175, 255, 255},
        Color{1, 1, 6, 255}, Color{14, 8, 36, 255},
        2, false, false, false, false, false, false, FEAT_NONE
    },
    {   // 8
        "WAREHOUSE", "Industrial warehouse with crates and hanging lights",
        Color{44, 42, 40, 255}, Color{58, 54, 50, 255}, Color{96, 70, 44, 255},
        Color{22, 22, 24, 255}, Color{50, 46, 44, 255},
        Color{255, 200, 90, 255}, Color{255, 235, 170, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, false, false, false, FEAT_CRATES
    },
    {   // 9
        "LAVA CAVERN", "Volcanic cave with glowing lava and rising embers",
        Color{24, 12, 10, 255}, Color{36, 18, 14, 255}, Color{60, 26, 16, 255},
        Color{14, 8, 8, 255}, Color{30, 14, 12, 255},
        Color{255, 90, 20, 255}, Color{255, 200, 80, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, false, false, false, FEAT_LAVA
    },
    {   // 10
        "FOREST", "Sunny forest clearing ringed by tall trees",
        Color{40, 84, 40, 255}, Color{86, 64, 40, 255}, Color{70, 100, 92, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{235, 235, 200, 255}, Color{255, 255, 230, 255},
        Color{90, 150, 210, 255}, Color{210, 236, 230, 255},
        1, false, false, false, false, false, true, FEAT_FOREST
    },
    {   // 11
        "SNOWY PEAKS", "Snow-covered mountains with falling snow",
        Color{225, 235, 245, 255}, Color{190, 205, 225, 255}, Color{236, 244, 252, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{120, 170, 230, 255}, Color{200, 225, 255, 255},
        Color{120, 160, 210, 255}, Color{225, 238, 250, 255},
        1, false, false, false, false, true, true, FEAT_SNOWPEAKS
    },
    {   // 12
        "NIGHT CITY", "Neon-lit skyline under a night sky",
        Color{26, 28, 40, 255}, Color{36, 38, 56, 255}, Color{22, 24, 38, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{255, 60, 160, 255}, Color{255, 160, 220, 255},
        Color{4, 4, 18, 255}, Color{40, 20, 70, 255},
        1, false, false, false, false, false, false, FEAT_CITY
    },
    {   // 13
        "UNDERWATER", "Sunlit seabed with coral and rising bubbles",
        Color{150, 140, 100, 255}, Color{70, 100, 110, 255}, Color{30, 140, 150, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{150, 240, 255, 255}, Color{230, 255, 255, 255},
        Color{4, 30, 80, 255}, Color{40, 150, 190, 255},
        1, false, false, false, false, false, false, FEAT_UNDERWATER
    },
    {   // 14
        "CANYON", "Red rock canyon with towering walls",
        Color{150, 92, 60, 255}, Color{130, 70, 48, 255}, Color{176, 96, 56, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{255, 220, 160, 255}, Color{255, 245, 210, 255},
        Color{60, 100, 170, 255}, Color{250, 200, 150, 255},
        1, false, false, false, false, false, false, FEAT_CANYON
    },
    {   // 15
        "RETRO ARCADE", "Checkerboard floor and glowing neon stripes",
        Color{14, 12, 22, 255}, Color{16, 14, 30, 255}, Color{26, 22, 48, 255},
        Color{8, 6, 16, 255}, Color{14, 12, 26, 255},
        Color{255, 70, 200, 255}, Color{255, 200, 60, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, false, false, false, false, false, FEAT_ARCADE
    }
};

const int GUN_COUNT = 15;

const char* gunNames[GUN_COUNT] =
{
    "PACK DEFAULT", "ASSAULT RIFLE", "PISTOL", "MAGNUM", "SNIPER",
    "SMG", "SHOTGUN", "SILENCED", "REVOLVER", "LASER BLASTER",
    "PLASMA", "RAILGUN", "MECH CLICK", "ARCADE ZAP", "BUBBLE POP"
};

const char* soundPackNames[SOUND_PACKS] =
{
    "CLASSIC", "TACTICAL", "ARCADE", "LASER", "POP"
};

const char* soundPackDescriptions[SOUND_PACKS] =
{
    "Smooth tones - the original sounds",
    "Gunshots, hit ticks and bright dings",
    "Retro 8-bit blips and chiptune",
    "Sci-fi lasers and plasma hits",
    "Soft, satisfying bubble pops"
};

// Colour of the combo multiplier, index = multiplier (1..8).
Color comboColors[9] =
{
    {170, 170, 170, 255},
    {170, 170, 170, 255},
    {255, 110, 110, 255},
    {255, 90, 90, 255},
    {255, 160, 40, 255},
    {255, 180, 50, 255},
    {255, 215, 60, 255},
    {255, 235, 120, 255},
    {255, 255, 255, 255}
};

// ---- Settings ----------------------------------------------------------
float mouseSensitivity = 1.0f;
float verticalSensitivityMultiplier = 0.35f;

bool targetMovementEnabled = true;
float targetMovementSpeed = 5.0f;
float targetRadius = 0.65f;
float targetTime = 0.0f;

bool timerEnabled = true;
float gameDuration = 60.0f;

bool benchmarkMode = false;
int fpsLimit = 144;
int graphicsQuality = 2;

bool soundEnabled = true;
float masterVolume = 0.8f;

int selectedCrosshair = 1;          // 1-based index into the crosshair library, 0 = off
int crosshairKey = 0;               // saved id of the chosen design (stable between versions)
Color crosshairColor = {255, 255, 255, 255};
bool crosshairRainbow = false;

float crosshairSize = 1.0f;
float crosshairThickness = 2.0f;
float crosshairGap = 6.0f;
float crosshairOutline = 0.0f;      // pixels of black around the crosshair

int displayMode = DISPLAY_BORDERLESS;
int resolutionIndex = 2;            // index into resolutions[] (1600 x 900)
GameScreen settingsReturn = MENU;   // where BACK goes (menu, or the pause menu)
GameScreen customizeReturn = MENU;  // where the Customize screen's BACK goes
int settingsTab = 0;
int gunSound = 0;                   // 0 = whatever the sound pack uses
bool menuFollowsRange = false;      // menu theme automatically matches the range

// Colours from the old fixed 6-colour crosshair list, used to migrate saves.
const Color legacyCrosshairColors[6] =
{
    {255, 255, 255, 255}, {255, 32, 32, 255}, {0, 228, 48, 255},
    {102, 191, 255, 255}, {253, 249, 0, 255}, {255, 0, 255, 255}
};

// ---- Modes and difficulty ----------------------------------------------
int currentMode = GM_CLASSIC;
int difficulty = 1;

const char* difficultyNames[4] = {"EASY", "NORMAL", "HARD", "INSANE"};
const float difficultySize[4]  = {1.25f, 1.0f, 0.8f, 0.65f};
const float difficultySpeed[4] = {0.7f, 1.0f, 1.3f, 1.7f};
const float difficultyScore[4] = {0.75f, 1.0f, 1.25f, 1.6f};

const char* modeNames[GM_COUNT] =
{
    "CLASSIC", "FLICK", "SURVIVAL", "TRACKING"
};

const char* modeTaglines[GM_COUNT] =
{
    "THE ORIGINAL", "SPEED AND REACTION", "ENDLESS RAMP", "SMOOTH CONTROL"
};

const char* modeDescriptions[GM_COUNT][2] =
{
    {"Six targets and a growing combo.",
     "Gold = 3x points. Blue = decoy, don't shoot!"},
    {"One target at a time, anywhere.",
     "Targets vanish fast - stay sharp."},
    {"Hits add time. Misses and escapes cost it.",
     "Targets shrink and speed up. Last as long as you can."},
    {"Hold left mouse and stay on the target.",
     "Stay locked on to build your combo."}
};

const char* modeHints[GM_COUNT] =
{
    "CLICK TARGETS  -  GOLD = 3X  -  BLUE = DECOY",
    "TARGETS VANISH FAST  -  BE QUICK",
    "HITS ADD TIME  -  MISSES AND ESCAPES COST TIME",
    "HOLD LEFT MOUSE AND STAY ON THE TARGET"
};

// ---- Audio ---------------------------------------------------------------
bool audioReady = false;
Sound sfx[SND_TOTAL][VOICES] = {};   // [sound][voice]: voices let sounds overlap
int voiceCursor[SND_TOTAL] = {};
int soundPack = 1;
bool shotSoundEnabled = true;

// ---- Look ----------------------------------------------------------------
int currentTheme = 0;       // menu theme
int currentRange = 0;       // 3D shooting range
int targetShape = SHAPE_CIRCLE;
float targetHueSlider = 0.0f;   // 0 = original red, 0..1 sweeps the colour wheel
float fontScale = 1.0f;

int customizeTab = 0;
float screenTime = 0.0f;        // seconds since the current screen opened
bool screenFade = true;

float displayScore = 0.0f;      // score counter that rolls up smoothly
float scoreBump = 0.0f;
HitGhost ghosts[MAX_GHOSTS] = {};

// ---- Session state -------------------------------------------------------
int score = 0;
int hits = 0;
int misses = 0;
int streak = 0;
int bestStreak = 0;
int goldHits = 0;
int bullseyes = 0;
int decoyHits = 0;
int escaped = 0;

float sessionElapsed = 0.0f;
float lastHitTime = 0.0f;
float totalHitInterval = 0.0f;

float hitMarkerTimer = 0.0f;
float missFlashTimer = 0.0f;
Color hitMarkerColor = {255, 255, 255, 255};

float comboPulse = 0.0f;
float worldGlow = 0.0f;
float goFlash = 0.0f;
float timeDeltaTimer = 0.0f;
float timeDeltaValue = 0.0f;

float countdown = 0.0f;
int lastCountdownNumber = 4;

float remainingTime = 60.0f;
float cameraYaw = 0.0f;
float cameraPitch = 0.0f;

float activityOverTime[GRAPH_BUCKETS] = {};
Vector3 lastFlickSpawn = {0.0f, 4.0f, -18.0f};

// tracking mode
float trackOnTime = 0.0f;
float trackTotalTime = 0.0f;
float trackStreakTime = 0.0f;
float bestTrackStreakTime = 0.0f;
float trackGrace = 0.0f;
float trackTick = 0.0f;
float trackScoreCarry = 0.0f;
bool trackOnNow = false;

bool newHighScore = false;
int previousBest = 0;
bool shouldExit = false;
float inputLockTimer = 0.0f;
float resultsTimer = 0.0f;

// ---- Progression (saved to settings.cfg) ---------------------------------
int highScores[GM_COUNT][HIGH_SCORE_SLOTS] = {};

int totalXP = 0;
int sessionsPlayed = 0;
int lifetimeHits = 0;
int lifetimeShots = 0;
int lifetimeBestStreak = 0;
int totalPlaySeconds = 0;
int lastPlayDay = 0;
int dayStreak = 0;

bool achievements[ACH_COUNT] = {};

int dailyDoneDay = 0;
bool dailyDone[3] = {false, false, false};
int dailyType[3] = {0, 1, 2};
int dailyTarget[3] = {40, 10, 3000};

// ---- Last session rewards (for the results screen) -----------------------
bool sessionCounted = false;
bool achievementsNew[ACH_COUNT] = {};
bool dailyJustDone[3] = {false, false, false};
int xpScoreGain = 0;
int xpAccuracyGain = 0;
int xpStreakGain = 0;
int xpBestGain = 0;
int xpDailyGain = 0;
int xpChallengeGain = 0;
int xpAchieveGain = 0;
int sessionXP = 0;
int xpBefore = 0;
int levelBefore = 1;
int levelAfter = 1;

const char* achievementNames[ACH_COUNT] =
{
    "FIRST BLOOD", "ON FIRE", "UNSTOPPABLE", "SHARPSHOOTER", "FLAWLESS",
    "CENTURION", "GOLD RUSH", "BULLSEYE MASTER", "SURVIVOR", "TRACKER",
    "DEDICATED", "VETERAN", "HIGH ROLLER", "DAILY GRIND"
};

const char* achievementDescs[ACH_COUNT] =
{
    "Finish your first session",
    "Reach a 10 hit streak",
    "Reach a 25 hit streak",
    "90%+ accuracy with 40+ shots",
    "100% accuracy with 30+ shots",
    "Hit 100 targets in one session",
    "Hit 3 gold targets in one session",
    "Land 20 bullseyes in one session",
    "Survive 60 seconds in Survival",
    "70%+ accuracy in Tracking mode",
    "Play 10 sessions",
    "Reach level 10",
    "Score 15000 in one session",
    "Complete all 3 daily challenges"
};


// ============================================================
// RANDOM
// ============================================================

float RandomFloat(float minimum, float maximum)
{
    return minimum +
        (float)GetRandomValue(0, 10000) / 10000.0f *
        (maximum - minimum);
}


// ============================================================
// FONT
// ============================================================

static char LowerChar(char value)
{
    if (value >= 'A' && value <= 'Z')
        return (char)(value - 'A' + 'a');

    return value;
}

static bool NameContains(const char* text, const char* word)
{
    for (int i = 0; text[i]; i++)
    {
        int j = 0;

        while (word[j] &&
            LowerChar(text[i + j]) == LowerChar(word[j]))
            j++;

        if (!word[j])
            return true;
    }

    return false;
}

static int RajdhaniScore(const char* name)
{
    if (!NameContains(name, "rajdhani"))
        return -1;

    if (NameContains(name, "semibold"))
        return 3;

    if (NameContains(name, "bold"))
        return 4;

    if (NameContains(name, "medium"))
        return 2;

    if (NameContains(name, "light"))
        return 0;

    return 1;
}

static int InterScore(const char* name)
{
    if (!NameContains(name, "inter"))
        return -1;

    if (NameContains(name, "variable"))
        return 1;

    if (NameContains(name, "bold"))
        return 4;

    return 2;
}

// scale: some fonts run small for their point size, so we enlarge them a bit.
static bool AcceptFont(Font font, float scale)
{
    if (!IsFontValid(font))
        return false;

    gameFont = font;
    customFontLoaded = true;
    fontScale = scale;
    SetTextureFilter(gameFont.texture, TEXTURE_FILTER_BILINEAR);
    return true;
}

static bool TryLoadFontPath(const char* path, float scale)
{
    if (!FileExists(path))
        return false;

    return AcceptFont(LoadFontEx(path, 72, nullptr, 0), scale);
}

static void ExeDirectory(char* out, int outSize)
{
    char path[MAX_PATH];
    DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);

    if (length == 0 || length >= MAX_PATH)
    {
        out[0] = 0;
        return;
    }

    for (int i = (int)length - 1; i >= 0; i--)
    {
        if (path[i] == '\\' || path[i] == '/')
        {
            path[i] = 0;
            break;
        }
    }

    snprintf(out, outSize, "%s", path);
}

static bool TryLoadFamilyFromFolder(
    const char* folder,
    int (*score)(const char*),
    float scale
)
{
    char pattern[MAX_PATH];
    snprintf(pattern, sizeof(pattern), "%s\\*.ttf", folder);

    WIN32_FIND_DATAA found;
    HANDLE handle = FindFirstFileA(pattern, &found);

    if (handle == INVALID_HANDLE_VALUE)
        return false;

    char bestPath[MAX_PATH] = {};
    int bestScore = -1;

    do
    {
        int value = score(found.cFileName);

        if (value > bestScore)
        {
            snprintf(
                bestPath,
                sizeof(bestPath),
                "%s\\%s",
                folder,
                found.cFileName
            );

            bestScore = value;
        }
    }
    while (FindNextFileA(handle, &found));

    FindClose(handle);

    if (bestScore < 0)
        return false;

    return TryLoadFontPath(bestPath, scale);
}

static unsigned char* DownloadFontFile(const wchar_t* host, const wchar_t* path, int* outSize)
{
    *outSize = 0;

    HMODULE library = LoadLibraryA("winhttp.dll");

    if (!library)
        return nullptr;

    typedef void* HttpHandle;

    auto open = (HttpHandle (WINAPI *)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD))
        GetProcAddress(library, "WinHttpOpen");

    auto connect = (HttpHandle (WINAPI *)(HttpHandle, LPCWSTR, unsigned short, DWORD))
        GetProcAddress(library, "WinHttpConnect");

    auto openRequest = (HttpHandle (WINAPI *)(
        HttpHandle, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD))
        GetProcAddress(library, "WinHttpOpenRequest");

    auto send = (BOOL (WINAPI *)(
        HttpHandle, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR))
        GetProcAddress(library, "WinHttpSendRequest");

    auto receive = (BOOL (WINAPI *)(HttpHandle, LPVOID))
        GetProcAddress(library, "WinHttpReceiveResponse");

    auto available = (BOOL (WINAPI *)(HttpHandle, LPDWORD))
        GetProcAddress(library, "WinHttpQueryDataAvailable");

    auto read = (BOOL (WINAPI *)(HttpHandle, LPVOID, DWORD, LPDWORD))
        GetProcAddress(library, "WinHttpReadData");

    auto closeHandle = (BOOL (WINAPI *)(HttpHandle))
        GetProcAddress(library, "WinHttpCloseHandle");

    auto setTimeouts = (BOOL (WINAPI *)(HttpHandle, int, int, int, int))
        GetProcAddress(library, "WinHttpSetTimeouts");

    if (!open || !connect || !openRequest || !send || !receive ||
        !available || !read || !closeHandle)
    {
        FreeLibrary(library);
        return nullptr;
    }

    HttpHandle session = open(L"AimTrainer3D", 0, nullptr, nullptr, 0);

    if (!session)
    {
        FreeLibrary(library);
        return nullptr;
    }

    if (setTimeouts)
        setTimeouts(session, 2500, 2500, 4000, 4000);

    HttpHandle connection = connect(session, host, 443, 0);
    HttpHandle request = nullptr;
    unsigned char* buffer = nullptr;
    int total = 0;

    if (connection)
    {
        request = openRequest(
            connection,
            L"GET",
            path,
            nullptr,
            nullptr,
            nullptr,
            0x00800000
        );
    }

    if (request &&
        send(request, nullptr, 0, nullptr, 0, 0, 0) &&
        receive(request, nullptr))
    {
        for (;;)
        {
            DWORD chunk = 0;

            if (!available(request, &chunk) || chunk == 0)
                break;

            unsigned char* grown = (unsigned char*)MemRealloc(
                buffer,
                (unsigned int)(total + (int)chunk)
            );

            if (!grown)
            {
                MemFree(buffer);
                buffer = nullptr;
                total = 0;
                break;
            }

            buffer = grown;

            DWORD got = 0;

            if (!read(request, buffer + total, chunk, &got) || got == 0)
                break;

            total += (int)got;

            if (total > 2 * 1024 * 1024)
            {
                MemFree(buffer);
                buffer = nullptr;
                total = 0;
                break;
            }
        }
    }

    if (request)
        closeHandle(request);

    if (connection)
        closeHandle(connection);

    closeHandle(session);
    FreeLibrary(library);

    // A real font starts with a known signature, not an HTML error page.
    bool looksLikeFont =
        buffer && total > 1000 &&
        ((buffer[0] == 0x00 && buffer[1] == 0x01 && buffer[2] == 0x00 && buffer[3] == 0x00) ||
         (buffer[0] == 'O' && buffer[1] == 'T' && buffer[2] == 'T' && buffer[3] == 'O') ||
         (buffer[0] == 't' && buffer[1] == 'r' && buffer[2] == 'u' && buffer[3] == 'e'));

    if (!looksLikeFont)
    {
        MemFree(buffer);
        return nullptr;
    }

    *outSize = total;
    return buffer;
}

// If the download fails (offline), don't make the player wait again until
// tomorrow. The day number is kept in a tiny file next to the game.
static int FontTodayNumber()
{
    return (int)((long long)time(nullptr) / 86400LL);
}

static bool FontDownloadAllowed(const char* markerPath)
{
    FILE* file = fopen(markerPath, "r");

    if (!file)
        return true;

    int day = 0;
    bool read = fscanf(file, "%d", &day) == 1;

    fclose(file);

    return !read || day != FontTodayNumber();
}

static void FontDownloadFailed(const char* markerPath)
{
    FILE* file = fopen(markerPath, "w");

    if (!file)
        return;

    fprintf(file, "%d\n", FontTodayNumber());
    fclose(file);
}

// Game font: Rajdhani Bold, the squared techy look used by many shooters.
// Falls back to Windows' own DIN-style game UI font (Bahnschrift).
void LoadGameFont()
{
    const float rajdhaniScale = 1.14f;

    char exeDir[MAX_PATH];
    ExeDirectory(exeDir, MAX_PATH);

    const char* base = exeDir[0] ? exeDir : ".";

    char cachePath[MAX_PATH];
    char markerPath[MAX_PATH];
    char fontsFolder[MAX_PATH];
    char localFonts[MAX_PATH];

    snprintf(cachePath, sizeof(cachePath), "%s\\rajdhani.ttf", base);
    snprintf(markerPath, sizeof(markerPath), "%s\\font_retry.txt", base);
    snprintf(fontsFolder, sizeof(fontsFolder), "%s\\fonts", base);

    DWORD length = ExpandEnvironmentStringsA(
        "%LOCALAPPDATA%\\Microsoft\\Windows\\Fonts",
        localFonts,
        MAX_PATH
    );

    bool haveLocalFonts = length > 0 && length < MAX_PATH;

    // 1. A copy next to the game (also where the download is cached).
    if (TryLoadFontPath(cachePath, rajdhaniScale))
        return;

    // 2. Any Rajdhani file in the game folder, a "fonts" folder, or installed.
    if (TryLoadFamilyFromFolder(base, RajdhaniScore, rajdhaniScale) ||
        TryLoadFamilyFromFolder(fontsFolder, RajdhaniScore, rajdhaniScale) ||
        (haveLocalFonts && TryLoadFamilyFromFolder(localFonts, RajdhaniScore, rajdhaniScale)) ||
        TryLoadFamilyFromFolder("C:\\Windows\\Fonts", RajdhaniScore, rajdhaniScale))
        return;

    // 3. Download it once, then it loads from the cache every launch.
    if (FontDownloadAllowed(markerPath))
    {
        struct Source
        {
            const wchar_t* host;
            const wchar_t* path;
        };

        const Source sources[] =
        {
            {L"cdn.jsdelivr.net", L"/fontsource/fonts/rajdhani@latest/latin-700-normal.ttf"},
            {L"raw.githubusercontent.com", L"/google/fonts/main/ofl/rajdhani/Rajdhani-Bold.ttf"},
            {L"cdn.jsdelivr.net", L"/gh/google/fonts@main/ofl/rajdhani/Rajdhani-Bold.ttf"}
        };

        for (const Source& source : sources)
        {
            int fontBytes = 0;
            unsigned char* fontData =
                DownloadFontFile(source.host, source.path, &fontBytes);

            if (!fontData)
                continue;

            SaveFileData(cachePath, fontData, fontBytes);

            bool loaded = AcceptFont(
                LoadFontFromMemory(".ttf", fontData, fontBytes, 72, nullptr, 0),
                rajdhaniScale
            );

            MemFree(fontData);

            if (loaded)
                return;
        }

        FontDownloadFailed(markerPath);
    }

    // 4. Windows' built-in DIN-style font, very close to modern game UIs.
    if (TryLoadFontPath("C:/Windows/Fonts/bahnschrift.ttf", 1.0f))
        return;

    // 5. Older fallbacks.
    char interCache[MAX_PATH];
    snprintf(interCache, sizeof(interCache), "%s\\inter.ttf", base);

    if (TryLoadFontPath(interCache, 1.0f))
        return;

    if (haveLocalFonts && TryLoadFamilyFromFolder(localFonts, InterScore, 1.0f))
        return;

    if (TryLoadFamilyFromFolder("C:\\Windows\\Fonts", InterScore, 1.0f))
        return;

    const char* fallbacks[] =
    {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/seguisb.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };

    for (int i = 0; i < 3; i++)
    {
        if (TryLoadFontPath(fallbacks[i], 1.0f))
            return;
    }
}

// Letter spacing grows with the text size so big titles stay balanced.
static float TextSpacing(float size)
{
    return std::max(0.5f, size * 0.045f);
}

void DrawTextCustom(
    const char* text,
    float x,
    float y,
    float size,
    Color color
)
{
    if (customFontLoaded)
    {
        float scaled = size * fontScale;

        // Keep the text vertically where an un-scaled font would sit.
        DrawTextEx(
            gameFont,
            text,
            {x, y - (scaled - size) * 0.45f},
            scaled,
            TextSpacing(size),
            color
        );
    }
    else
    {
        DrawText(text, (int)x, (int)y, (int)size, color);
    }
}

float MeasureCustomText(const char* text, float size)
{
    if (customFontLoaded)
        return MeasureTextEx(gameFont, text, size * fontScale, TextSpacing(size)).x;

    return (float)MeasureText(text, (int)size);
}

void DrawTextCentered(
    const char* text,
    float centerX,
    float y,
    float size,
    Color color
)
{
    DrawTextCustom(
        text,
        centerX - MeasureCustomText(text, size) / 2.0f,
        y,
        size,
        color
    );
}


// ============================================================
// THEMES, STARS AND BACKGROUND
// ============================================================

Color MixColor(Color a, Color b, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);

    return Color{
        (unsigned char)(a.r + (b.r - a.r) * t),
        (unsigned char)(a.g + (b.g - a.g) * t),
        (unsigned char)(a.b + (b.b - a.b) * t),
        (unsigned char)(a.a + (b.a - a.a) * t)
    };
}

// Recolours the whole UI to the chosen theme's accent.
void ApplyTheme(int index)
{
    currentTheme = std::clamp(index, 0, THEME_COUNT - 1);

    const Theme& theme = themes[currentTheme];

    RED_MAIN = theme.accent;
    RED_GLOW = theme.accentGlow;
    RED_DARK = theme.accentDark;
    BACKGROUND = theme.bgBottom;
}

void InitializeStars()
{
    for (int i = 0; i < STARS_COUNT; i++)
    {
        stars[i].x = RandomFloat(0.0f, 1.0f);
        stars[i].y = RandomFloat(0.0f, 1.0f);
        stars[i].size = RandomFloat(0.7f, 2.0f);
        stars[i].speed = RandomFloat(0.2f, 1.0f);
        stars[i].alpha = RandomFloat(80.0f, 230.0f);
    }
}

// Twinkling stars, falling rain or drifting snow, depending on the theme.
void DrawStars()
{
    const Theme& theme = themes[currentTheme];

    if (theme.particleStyle == 0)
        return;

    int visible = std::min(
        STARS_COUNT,
        STARS_COUNT * (graphicsQuality + 1) / 3
    );

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float time = (float)GetTime();

    for (int i = 0; i < visible; i++)
    {
        const Star& star = stars[i];

        if (theme.particleStyle == 1)
        {
            if (star.y > theme.particleLimit)
                continue;

            float pulse = (sinf(time * star.speed + i) + 1.0f) * 0.5f;

            unsigned char alpha =
                (unsigned char)(star.alpha * (0.45f + pulse * 0.55f));

            Color color = theme.particle;
            color.a = alpha;

            DrawCircleV(
                {star.x * width, star.y * height},
                star.size,
                color
            );
        }
        else if (theme.particleStyle == 2)
        {
            // Digital rain: short streaks that fall at different speeds.
            float y = fmodf(star.y + time * star.speed * 0.30f, 1.0f);
            float x = star.x * width;
            float length = 14.0f + star.size * 12.0f;

            DrawLineEx(
                {x, y * height - length},
                {x, y * height},
                1.5f,
                Fade(theme.particle, star.alpha / 255.0f * 0.55f)
            );

            DrawCircleV(
                {x, y * height},
                1.6f,
                Fade(WHITE, 0.55f)
            );
        }
        else if (theme.particleStyle == 4)
        {
            // Bubbles / embers drifting upward.
            float y = 1.0f - fmodf(star.y + time * star.speed * 0.07f, 1.0f);
            float x = star.x * width + sinf(time * 0.8f + i) * 10.0f;

            DrawCircleV(
                {x, y * height},
                star.size * 1.3f,
                Fade(theme.particle, star.alpha / 255.0f * 0.7f)
            );
        }
        else
        {
            // Snow: slow, swaying flakes.
            float y = fmodf(star.y + time * star.speed * 0.035f, 1.0f);
            float x = star.x * width + sinf(time * 0.6f + i) * 14.0f;

            DrawCircleV(
                {x, y * height},
                star.size * 1.4f,
                Fade(theme.particle, star.alpha / 255.0f * 0.7f)
            );
        }
    }
}

// Retro sun and perspective grid.
static void DrawNeonScene(float width, float height, const Theme& theme)
{
    float horizon = height * 0.62f;
    float time = (float)GetTime();

    float sunRadius = std::min(width, height) * 0.26f;
    Vector2 sun = {width * 0.5f, horizon - sunRadius * 0.15f};

    DrawCircleGradient(
        sun,
        sunRadius * 1.6f,
        Fade(theme.accent, 0.20f),
        Fade(theme.accent, 0.0f)
    );

    DrawCircleGradient(
        sun,
        sunRadius,
        Color{255, 215, 90, 255},
        Color{255, 50, 150, 255}
    );

    // Dark bands across the lower half of the sun.
    for (int k = 0; k < 6; k++)
    {
        float y = sun.y + sunRadius * (0.05f + k * 0.17f);
        float thickness = 2.0f + k * 2.2f;

        if (y > horizon)
            break;

        Color bg = MixColor(theme.bgTop, theme.bgBottom, y / height);

        DrawRectangle(
            (int)(sun.x - sunRadius), (int)y,
            (int)(sunRadius * 2.0f), (int)thickness, bg
        );
    }

    // Ground and grid.
    DrawRectangleGradientV(
        0, (int)horizon, (int)width, (int)(height - horizon),
        Color{18, 4, 40, 255}, Color{4, 0, 14, 255}
    );

    Color gridColor = theme.accent;

    for (int i = -24; i <= 24; i++)
    {
        float topX = width * 0.5f + i * width * 0.012f;
        float bottomX = width * 0.5f + i * width * 0.10f;

        DrawLineEx(
            {topX, horizon}, {bottomX, height}, 1.0f,
            Fade(gridColor, 0.35f)
        );
    }

    for (int k = 0; k < 14; k++)
    {
        float f = fmodf(k / 14.0f + time * 0.06f, 1.0f);
        float y = horizon + (height - horizon) * f * f;

        DrawLineEx(
            {0.0f, y}, {width, y}, 1.0f,
            Fade(gridColor, 0.10f + 0.45f * f)
        );
    }

    DrawRectangle(0, (int)horizon - 1, (int)width, 2, Fade(theme.accentGlow, 0.8f));
}

// A big setting sun over dark hills.
static void DrawSunsetScene(float width, float height, const Theme& theme)
{
    float horizon = height * 0.70f;
    float radius = height * 0.24f;
    Vector2 sun = {width * 0.5f, horizon};

    DrawCircleGradient(
        sun, radius * 2.2f,
        Fade(theme.accent, 0.22f), Fade(theme.accent, 0.0f)
    );

    DrawRectangleGradientV(
        0, (int)(horizon - height * 0.25f), (int)width, (int)(height * 0.25f),
        Fade(Color{150, 45, 80, 255}, 0.0f), Color{150, 45, 80, 200}
    );

    DrawCircleGradient(
        sun, radius,
        Color{255, 210, 100, 255}, Color{255, 90, 70, 255}
    );

    // Ground covers the lower half of the sun.
    DrawRectangleGradientV(
        0, (int)horizon, (int)width, (int)(height - horizon),
        Color{34, 10, 40, 255}, Color{8, 2, 14, 255}
    );

    // Distant hills.
    Color hill = Color{22, 6, 30, 255};

    DrawTriangle(
        {width * 0.12f, horizon - height * 0.10f},
        {width * -0.05f, horizon},
        {width * 0.30f, horizon}, hill
    );

    DrawTriangle(
        {width * 0.80f, horizon - height * 0.13f},
        {width * 0.62f, horizon},
        {width * 1.00f, horizon}, hill
    );

    DrawRectangle(0, (int)horizon - 1, (int)width, 2, Fade(theme.accentGlow, 0.6f));
}

// Draws a triangle that shows from either side.
static void Tri2D(Vector2 a, Vector2 b, Vector2 c, Color color)
{
    DrawTriangle(a, b, c, color);
    DrawTriangle(a, c, b, color);
}

static float Hash2D(float x)
{
    float s = sinf(x * 12.9898f) * 43758.5453f;
    return s - floorf(s);
}

// Sunny hills and drifting clouds.
static void DrawFieldScene(float width, float height, const Theme& theme, float time)
{
    float horizon = height * 0.68f;
    Vector2 sun = {width * 0.74f, height * 0.28f};

    DrawCircleGradient(sun, height * 0.32f, Fade(Color{255, 240, 180, 255}, 0.30f), Fade(Color{255, 240, 180, 255}, 0.0f));
    DrawCircleV(sun, height * 0.05f, Color{255, 248, 210, 255});

    for (int i = 0; i < 5; i++)
    {
        float x = fmodf(i * width * 0.28f + time * (10.0f + i * 3.0f), width + 400.0f) - 200.0f;
        float y = height * (0.12f + 0.07f * i);

        DrawEllipse((int)x, (int)y, 90.0f, 20.0f, Fade(WHITE, 0.16f));
        DrawEllipse((int)x + 50, (int)y - 12, 60.0f, 18.0f, Fade(WHITE, 0.16f));
    }

    for (int i = 0; i < 7; i++)
        DrawCircleV({width * (i * 0.17f - 0.05f), horizon + height * 0.06f}, height * 0.2f, Color{34, 82, 96, 255});

    for (int i = 0; i < 6; i++)
        DrawCircleV({width * (i * 0.21f + 0.04f), horizon + height * 0.12f}, height * 0.17f, Color{22, 62, 40, 255});

    DrawRectangleGradientV(0, (int)horizon + 10, (int)width, (int)(height - horizon), Color{22, 66, 34, 255}, Color{8, 30, 14, 255});
    (void)theme;
}

// A ringed planet and a purple nebula.
static void DrawCosmosScene(float width, float height, const Theme& theme, float time)
{
    DrawCircleGradient({width * 0.25f, height * 0.62f}, height * 0.55f, Fade(Color{120, 60, 220, 255}, 0.16f), Fade(Color{120, 60, 220, 255}, 0.0f));
    DrawCircleGradient({width * 0.6f, height * 0.25f}, height * 0.4f, Fade(Color{40, 110, 255, 255}, 0.10f), Fade(Color{40, 110, 255, 255}, 0.0f));

    Vector2 planet = {width * 0.78f, height * 0.38f};
    float radius = height * 0.17f;

    DrawCircleV(planet, radius, Color{30, 44, 100, 255});
    DrawCircleGradient({planet.x - radius * 0.25f, planet.y - radius * 0.25f}, radius * 0.6f, Fade(Color{140, 180, 255, 255}, 0.55f), Fade(Color{140, 180, 255, 255}, 0.0f));

    for (int i = 0; i < 5; i++)
        DrawEllipseLines((int)planet.x, (int)planet.y, radius * (1.55f + i * 0.09f), radius * (0.30f + i * 0.02f), Fade(theme.accentGlow, 0.5f - i * 0.08f));

    // An occasional shooting star.
    float cycle = fmodf(time, 7.0f);

    if (cycle < 0.8f)
    {
        float p = cycle / 0.8f;
        Vector2 head = {width * (0.1f + 0.35f * p), height * (0.1f + 0.22f * p)};

        DrawLineEx({head.x - 70.0f, head.y - 28.0f}, head, 2.0f, Fade(WHITE, 1.0f - p));
    }
}

// Dark pine silhouettes and mist.
static void DrawForestScene(float width, float height, const Theme& theme, float time)
{
    (void)time;

    DrawCircleGradient({width * 0.7f, height * 0.18f}, height * 0.4f, Fade(Color{255, 250, 190, 255}, 0.22f), Fade(Color{255, 250, 190, 255}, 0.0f));

    for (int layer = 0; layer < 3; layer++)
    {
        int count = 16 - layer * 3;
        Color tree = layer == 0 ? Color{16, 52, 40, 255} : (layer == 1 ? Color{10, 40, 30, 255} : Color{5, 26, 18, 255});
        float baseY = height * (0.80f + 0.045f * layer);

        for (int i = 0; i < count; i++)
        {
            float x = width * (i + Hash2D(i * 3.1f + layer * 17.0f)) / count;
            float h = height * (0.17f + 0.10f * Hash2D(i * 5.7f + layer) + 0.05f * layer);
            float w = h * 0.34f;

            for (int tier = 0; tier < 3; tier++)
            {
                float top = baseY - h + tier * h * 0.26f;
                float spread = w * (0.55f + tier * 0.28f);

                Tri2D({x, top}, {x - spread, top + h * 0.42f}, {x + spread, top + h * 0.42f}, tree);
            }

            DrawRectangle((int)(x - 3), (int)(baseY - h * 0.1f), 6, (int)(h * 0.14f), tree);
        }

        DrawRectangle(0, (int)baseY, (int)width, (int)(height - baseY), tree);
    }

    DrawRectangleGradientV(0, (int)(height * 0.60f), (int)width, (int)(height * 0.22f), Fade(WHITE, 0.0f), Fade(Color{190, 235, 210, 255}, 0.10f));
    (void)theme;
}

// Layered snowy mountains.
static void DrawPeaksScene(float width, float height, const Theme& theme, float time)
{
    (void)time;

    float horizon = height * 0.80f;

    for (int layer = 0; layer < 3; layer++)
    {
        Color rock = layer == 0 ? Color{70, 98, 146, 255} : (layer == 1 ? Color{50, 76, 120, 255} : Color{34, 54, 92, 255});
        int peaks = 5 - layer;

        for (int i = 0; i < peaks; i++)
        {
            float x = width * (i + 0.2f + 0.6f * Hash2D(i * 4.3f + layer * 9.0f)) / peaks;
            float h = height * (0.30f - layer * 0.05f + 0.12f * Hash2D(i * 2.9f + layer));
            float w = h * 1.05f;
            float base = horizon + layer * height * 0.04f;

            Tri2D({x, base - h}, {x - w, base}, {x + w, base}, rock);
            Tri2D({x, base - h}, {x - w * 0.30f, base - h * 0.70f}, {x + w * 0.30f, base - h * 0.70f}, Fade(WHITE, 0.85f));
        }
    }

    DrawRectangleGradientV(0, (int)horizon, (int)width, (int)(height - horizon), Color{40, 58, 96, 255}, Color{12, 20, 40, 255});
    (void)theme;
}

// A neon skyline with flickering windows.
static void DrawCityScene(float width, float height, const Theme& theme, float time)
{
    DrawCircleGradient({width * 0.18f, height * 0.2f}, height * 0.26f, Fade(Color{200, 210, 255, 255}, 0.18f), Fade(Color{200, 210, 255, 255}, 0.0f));
    DrawCircleV({width * 0.18f, height * 0.2f}, height * 0.05f, Color{232, 236, 255, 255});

    float base = height * 0.92f;
    int index = 0;

    for (float x = -10.0f; x < width + 40.0f; index++)
    {
        float bw = 36.0f + Hash2D(index * 3.3f) * 34.0f;
        float bh = height * (0.12f + 0.40f * Hash2D(index * 5.9f));

        DrawRectangle((int)x, (int)(base - bh), (int)bw, (int)bh, Color{14, 10, 34, 255});

        for (int wy = 0; wy < (int)(bh / 16.0f); wy++)
        {
            for (int wx = 0; wx < (int)(bw / 12.0f); wx++)
            {
                float roll = Hash2D(index * 17.0f + wy * 5.0f + wx * 3.0f);

                if (roll < 0.5f)
                    continue;

                float flicker = roll > 0.97f ? 0.5f + 0.5f * sinf(time * 6.0f + index + wy) : 1.0f;
                Color window = roll > 0.8f ? theme.accentGlow : Color{255, 220, 150, 255};

                DrawRectangle((int)(x + 6 + wx * 12), (int)(base - bh + 8 + wy * 16), 5, 8, Fade(window, 0.75f * flicker));
            }
        }

        x += bw + 3.0f;
    }

    DrawRectangleGradientV(0, (int)(height * 0.90f), (int)width, (int)(height * 0.10f), Fade(theme.accent, 0.0f), Fade(theme.accent, 0.35f));
}

// Sun rays, seabed and coral.
static void DrawUnderwaterScene(float width, float height, const Theme& theme, float time)
{
    for (int i = 0; i < 6; i++)
    {
        float x = width * (0.08f + 0.17f * i) + sinf(time * 0.3f + i) * 30.0f;

        Tri2D({x, 0.0f}, {x - 90.0f, height}, {x + 90.0f, height}, Fade(WHITE, 0.035f));
    }

    DrawRectangleGradientV(0, (int)(height * 0.88f), (int)width, (int)(height * 0.12f), Color{40, 80, 90, 255}, Color{8, 26, 40, 255});

    for (int i = 0; i < 14; i++)
    {
        float x = width * (i + Hash2D(i * 2.3f)) / 14.0f;
        float h = height * (0.05f + 0.10f * Hash2D(i * 7.1f));
        Color coral = MixColor(Color{20, 130, 140, 255}, Color{255, 110, 150, 255}, Hash2D(i * 4.4f));

        Tri2D({x, height * 0.9f - h}, {x - 14.0f, height * 0.92f}, {x + 14.0f, height * 0.92f}, coral);
    }

    (void)theme;
}

// Red mesas stacked in layers.
static void DrawCanyonScene(float width, float height, const Theme& theme, float time)
{
    (void)time;

    Vector2 sun = {width * 0.5f, height * 0.42f};

    DrawCircleGradient(sun, height * 0.4f, Fade(Color{255, 190, 120, 255}, 0.28f), Fade(Color{255, 190, 120, 255}, 0.0f));
    DrawCircleV(sun, height * 0.07f, Color{255, 226, 170, 255});

    const Color strata[5] =
    {
        {196, 106, 70, 255}, {170, 86, 58, 255}, {146, 70, 48, 255}, {120, 56, 40, 255}, {92, 42, 32, 255}
    };

    for (int k = 0; k < 5; k++)
    {
        float y = height * (0.30f + k * 0.11f);
        float reach = width * (0.14f + 0.045f * k);

        DrawRectangle(0, (int)y, (int)reach, (int)(height - y), strata[k]);
        DrawRectangle((int)(width - reach), (int)y, (int)reach, (int)(height - y), strata[k]);
    }

    DrawRectangleGradientV(0, (int)(height * 0.85f), (int)width, (int)(height * 0.15f), Color{70, 30, 24, 255}, Color{26, 10, 10, 255});
    (void)theme;
}

// Hanging lamps cutting through a dusty warehouse.
static void DrawWarehouseScene(float width, float height, const Theme& theme, float time)
{
    float floorY = height * 0.74f;

    DrawRectangleGradientV(0, (int)floorY, (int)width, (int)(height - floorY), Color{40, 32, 24, 255}, Color{14, 11, 8, 255});

    for (int i = 0; i < 4; i++)
    {
        float x = width * (0.15f + 0.23f * i);
        float sway = sinf(time * 0.7f + i) * 4.0f;
        float lampY = height * 0.18f;

        DrawLineEx({x, 0.0f}, {x + sway, lampY}, 2.0f, Color{18, 16, 14, 255});
        Tri2D({x + sway, lampY}, {x + sway - 130.0f, floorY}, {x + sway + 130.0f, floorY}, Fade(theme.accent, 0.07f));
        Tri2D({x + sway, lampY - 12.0f}, {x + sway - 24.0f, lampY + 6.0f}, {x + sway + 24.0f, lampY + 6.0f}, Color{30, 26, 22, 255});
        DrawCircleV({x + sway, lampY + 8.0f}, 6.0f, theme.accentGlow);
    }

    // Crate silhouettes.
    for (int i = 0; i < 9; i++)
    {
        float w = 60.0f + Hash2D(i * 3.7f) * 70.0f;
        float h = 50.0f + Hash2D(i * 6.1f) * 60.0f;
        float x = width * (i + 0.2f) / 9.0f;

        DrawRectangle((int)x, (int)(height - h - 10.0f), (int)w, (int)h, Color{24, 18, 12, 255});
    }
}

// Glowing lava and jagged rock.
static void DrawLavaScene(float width, float height, const Theme& theme, float time)
{
    DrawRectangleGradientV(0, (int)(height * 0.5f), (int)width, (int)(height * 0.5f), Fade(theme.accent, 0.0f), Fade(theme.accent, 0.38f));

    for (int i = 0; i < 9; i++)
    {
        float x = width * (i + Hash2D(i * 2.9f) * 0.5f) / 9.0f;
        float h = height * (0.10f + 0.2f * Hash2D(i * 4.1f));

        Tri2D({x, h}, {x - 50.0f, 0.0f}, {x + 50.0f, 0.0f}, Color{18, 6, 4, 255});
    }

    for (int k = 0; k < 4; k++)
    {
        Vector2 previous = {0.0f, 0.0f};

        for (int i = 0; i <= 24; i++)
        {
            float x = width * i / 24.0f;
            float y = height * (0.80f + 0.045f * k) + sinf(x * 0.012f + time * 0.8f + k * 1.7f) * 8.0f;

            if (i > 0)
                DrawLineEx(previous, {x, y}, 3.0f, Fade(MixColor(theme.accent, YELLOW, 0.35f * k), 0.75f));

            previous = {x, y};
        }
    }
}

// Neon stripes racing across a dark arcade.
static void DrawArcadeScene(float width, float height, const Theme& theme, float time)
{
    (void)theme;

    float top = height * 0.56f;

    for (int i = 0; i < 8; i++)
    {
        float f = fmodf(i / 8.0f + time * 0.08f, 1.0f);
        float y = top + (height - top) * f * f;
        float thickness = 2.0f + 8.0f * f;

        DrawRectangle(0, (int)y, (int)width, (int)thickness, Fade(ColorFromHSV(i * 45.0f + time * 20.0f, 0.8f, 1.0f), 0.30f + 0.4f * f));
    }

    for (int i = -12; i <= 12; i++)
    {
        float topX = width * 0.5f + i * width * 0.02f;
        float bottomX = width * 0.5f + i * width * 0.12f;

        DrawLineEx({topX, top}, {bottomX, height}, 1.0f, Fade(ColorFromHSV(i * 15.0f + 180.0f, 0.7f, 1.0f), 0.28f));
    }
}

void DrawBackground()
{
    const Theme& theme = themes[currentTheme];

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();

    ClearBackground(theme.bgBottom);

    DrawRectangleGradientV(
        0, 0, (int)width, (int)height,
        theme.bgTop, theme.bgBottom
    );

    float time = (float)GetTime();

    if (theme.scene == 1)
        DrawNeonScene(width, height, theme);
    else if (theme.scene == 2)
        DrawSunsetScene(width, height, theme);
    else if (theme.scene == 4)
        DrawFieldScene(width, height, theme, time);
    else if (theme.scene == 5)
        DrawCosmosScene(width, height, theme, time);
    else if (theme.scene == 6)
        DrawForestScene(width, height, theme, time);
    else if (theme.scene == 7)
        DrawPeaksScene(width, height, theme, time);
    else if (theme.scene == 8)
        DrawCityScene(width, height, theme, time);
    else if (theme.scene == 9)
        DrawUnderwaterScene(width, height, theme, time);
    else if (theme.scene == 10)
        DrawCanyonScene(width, height, theme, time);
    else if (theme.scene == 11)
        DrawWarehouseScene(width, height, theme, time);
    else if (theme.scene == 12)
        DrawLavaScene(width, height, theme, time);
    else if (theme.scene == 13)
        DrawArcadeScene(width, height, theme, time);
    else if (theme.scene == 3)
    {
        // VOID: just a faint pool of light and dark edges.
        DrawCircleGradient(
            {width * 0.5f, height * 0.45f}, height * 0.9f,
            Fade(theme.accent, 0.07f), Fade(theme.accent, 0.0f)
        );

        DrawRectangleGradientH(0, 0, (int)(width * 0.2f), (int)height,
            Fade(BLACK, 0.5f), Fade(BLACK, 0.0f));

        DrawRectangleGradientH((int)(width * 0.8f), 0, (int)(width * 0.2f),
            (int)height, Fade(BLACK, 0.0f), Fade(BLACK, 0.5f));
    }

    if (theme.scene != 3)
    {
        DrawCircleGradient(
            {width * 0.5f, height * 0.16f},
            520.0f,
            Fade(theme.accent, 36.0f / 255.0f),
            Fade(theme.accent, 0.0f)
        );
    }

    DrawStars();

    DrawRectangle(0, 0, (int)width, 2, RED_DARK);
    DrawRectangle(0, (int)height - 2, (int)width, 2, RED_DARK);
}



// ============================================================
// SETTINGS FILE + HIGH SCORES + PROGRESSION SAVE
// ============================================================

// Values read from older save files, resolved once the crosshair library exists.
int legacyCrosshairStyle = 0;
bool crosshairKeyLoaded = false;
static int savedResolutionWidth = 1600;

int GetHighScoreSlotFor(int mode)
{
    // Survival has one board. Timed modes get one per session length.
    if (mode == GM_SURVIVAL)
        return 0;

    int slot = (int)(gameDuration / 30.0f + 0.5f) - 1;

    return std::clamp(slot, 0, HIGH_SCORE_SLOTS - 1);
}

int GetHighScoreSlot()
{
    return GetHighScoreSlotFor(currentMode);
}

int* BestRef()
{
    return &highScores[currentMode][GetHighScoreSlot()];
}

int GetBestFor(int mode)
{
    return highScores[mode][GetHighScoreSlotFor(mode)];
}

void SaveSettings()
{
    FILE* file = fopen("settings.cfg", "w");

    if (!file)
        return;

    fprintf(file, "mouseSensitivity %f\n", mouseSensitivity);
    fprintf(file, "verticalSensitivity %f\n", verticalSensitivityMultiplier);
    fprintf(file, "targetMovementEnabled %d\n", targetMovementEnabled ? 1 : 0);
    fprintf(file, "targetMovementSpeed %f\n", targetMovementSpeed);
    fprintf(file, "targetRadius %f\n", targetRadius);
    fprintf(file, "timerEnabled %d\n", timerEnabled ? 1 : 0);
    fprintf(file, "gameDuration %f\n", gameDuration);
    fprintf(file, "benchmarkMode %d\n", benchmarkMode ? 1 : 0);
    fprintf(file, "fpsLimit %d\n", fpsLimit);
    fprintf(file, "graphicsQuality %d\n", graphicsQuality);
    fprintf(file, "resWidth %d\n", resolutions[resolutionIndex].width);
    fprintf(file, "displayMode %d\n", displayMode);
    fprintf(file, "soundEnabled %d\n", soundEnabled ? 1 : 0);
    fprintf(file, "masterVolume %f\n", masterVolume);
    fprintf(file, "crosshairKey %d\n", crosshairKey);
    fprintf(file, "crosshairColor %d\n",
        ((int)crosshairColor.r << 16) | ((int)crosshairColor.g << 8) | (int)crosshairColor.b);
    fprintf(file, "crosshairRainbow %d\n", crosshairRainbow ? 1 : 0);
    fprintf(file, "crosshairOutline %f\n", crosshairOutline);
    fprintf(file, "gunSound %d\n", gunSound);
    fprintf(file, "menuFollowsRange %d\n", menuFollowsRange ? 1 : 0);
    fprintf(file, "crosshairSize %f\n", crosshairSize);
    fprintf(file, "crosshairThickness %f\n", crosshairThickness);
    fprintf(file, "crosshairGap %f\n", crosshairGap);

    fprintf(file, "soundPack %d\n", soundPack);
    fprintf(file, "shotSound %d\n", shotSoundEnabled ? 1 : 0);
    fprintf(file, "theme %d\n", currentTheme);
    fprintf(file, "range %d\n", currentRange);
    fprintf(file, "targetShape %d\n", targetShape);
    fprintf(file, "targetHue %f\n", targetHueSlider);
    fprintf(file, "lastMode %d\n", currentMode);
    fprintf(file, "difficulty %d\n", difficulty);

    for (int m = 0; m < GM_COUNT; m++)
        for (int s = 0; s < HIGH_SCORE_SLOTS; s++)
            fprintf(file, "best%d_%d %d\n", m, s, highScores[m][s]);

    fprintf(file, "totalXP %d\n", totalXP);
    fprintf(file, "sessionsPlayed %d\n", sessionsPlayed);
    fprintf(file, "lifetimeHits %d\n", lifetimeHits);
    fprintf(file, "lifetimeShots %d\n", lifetimeShots);
    fprintf(file, "lifetimeBestStreak %d\n", lifetimeBestStreak);
    fprintf(file, "totalPlaySeconds %d\n", totalPlaySeconds);
    fprintf(file, "lastPlayDay %d\n", lastPlayDay);
    fprintf(file, "dayStreak %d\n", dayStreak);
    fprintf(file, "dailyDoneDay %d\n", dailyDoneDay);

    for (int i = 0; i < 3; i++)
        fprintf(file, "dailyDone%d %d\n", i, dailyDone[i] ? 1 : 0);

    for (int i = 0; i < ACH_COUNT; i++)
        fprintf(file, "ach%d %d\n", i, achievements[i] ? 1 : 0);

    fclose(file);
}

void LoadSettings()
{
    FILE* file = fopen("settings.cfg", "r");

    if (!file)
        return;

    char key[64];
    double raw = 0.0;

    while (fscanf(file, "%63s %lf", key, &raw) == 2)
    {
        float value = (float)raw;
        int whole = (int)raw;

        // Old files stored the classic scores as highScoreN.
        if (strncmp(key, "highScore", 9) == 0)
        {
            int slot = atoi(key + 9);

            if (slot >= 0 && slot < HIGH_SCORE_SLOTS)
                highScores[GM_CLASSIC][slot] = whole;
        }
        else if (strncmp(key, "best", 4) == 0)
        {
            int m = 0, s = 0;

            if (sscanf(key + 4, "%d_%d", &m, &s) == 2 &&
                m >= 0 && m < GM_COUNT &&
                s >= 0 && s < HIGH_SCORE_SLOTS)
                highScores[m][s] = whole;
        }
        else if (strncmp(key, "ach", 3) == 0)
        {
            int id = atoi(key + 3);

            if (id >= 0 && id < ACH_COUNT)
                achievements[id] = whole != 0;
        }
        else if (strcmp(key, "dailyDoneDay") == 0)
            dailyDoneDay = whole;
        else if (strncmp(key, "dailyDone", 9) == 0 &&
                 key[9] >= '0' && key[9] <= '2')
            dailyDone[key[9] - '0'] = whole != 0;
        else if (strcmp(key, "mouseSensitivity") == 0)
            mouseSensitivity = value;
        else if (strcmp(key, "verticalSensitivity") == 0)
            verticalSensitivityMultiplier = value;
        else if (strcmp(key, "targetMovementEnabled") == 0)
            targetMovementEnabled = value > 0.5f;
        else if (strcmp(key, "targetMovementSpeed") == 0)
            targetMovementSpeed = value;
        else if (strcmp(key, "targetRadius") == 0)
            targetRadius = value;
        else if (strcmp(key, "timerEnabled") == 0)
            timerEnabled = value > 0.5f;
        else if (strcmp(key, "gameDuration") == 0)
            gameDuration = value;
        else if (strcmp(key, "benchmarkMode") == 0)
            benchmarkMode = value > 0.5f;
        else if (strcmp(key, "fpsLimit") == 0)
            fpsLimit = whole;
        else if (strcmp(key, "graphicsQuality") == 0)
            graphicsQuality = whole;
        else if (strcmp(key, "resolutionIndex") == 0)
        {
            // Old files stored an index into the old 3-entry list.
            const int oldWidths[3] = {1280, 1600, 1920};
            savedResolutionWidth = oldWidths[std::clamp(whole, 0, 2)];
        }
        else if (strcmp(key, "resWidth") == 0)
            savedResolutionWidth = whole;
        else if (strcmp(key, "displayMode") == 0)
            displayMode = whole;
        else if (strcmp(key, "soundEnabled") == 0)
            soundEnabled = value > 0.5f;
        else if (strcmp(key, "masterVolume") == 0)
            masterVolume = value;
        else if (strcmp(key, "selectedCrosshair") == 0)
            legacyCrosshairStyle = whole;            // old 1..120 designs
        else if (strcmp(key, "crosshairKey") == 0)
        {
            crosshairKey = whole;
            crosshairKeyLoaded = true;
        }
        else if (strcmp(key, "crosshairColorIndex") == 0)
            crosshairColor = legacyCrosshairColors[std::clamp(whole, 0, 5)];
        else if (strcmp(key, "crosshairColor") == 0)
        {
            crosshairColor = Color{
                (unsigned char)((whole >> 16) & 255),
                (unsigned char)((whole >> 8) & 255),
                (unsigned char)(whole & 255), 255};
        }
        else if (strcmp(key, "crosshairRainbow") == 0)
            crosshairRainbow = whole != 0;
        else if (strcmp(key, "crosshairOutline") == 0)
            crosshairOutline = value;
        else if (strcmp(key, "gunSound") == 0)
            gunSound = whole;
        else if (strcmp(key, "menuFollowsRange") == 0)
            menuFollowsRange = whole != 0;
        else if (strcmp(key, "crosshairSize") == 0)
            crosshairSize = value;
        else if (strcmp(key, "crosshairThickness") == 0)
            crosshairThickness = value;
        else if (strcmp(key, "crosshairGap") == 0)
            crosshairGap = value;
        else if (strcmp(key, "soundPack") == 0)
            soundPack = whole;
        else if (strcmp(key, "shotSound") == 0)
            shotSoundEnabled = whole != 0;
        else if (strcmp(key, "theme") == 0)
            currentTheme = whole;
        else if (strcmp(key, "range") == 0)
            currentRange = whole;
        else if (strcmp(key, "targetShape") == 0)
            targetShape = whole;
        else if (strcmp(key, "targetHue") == 0)
            targetHueSlider = value;
        else if (strcmp(key, "lastMode") == 0)
            currentMode = whole;
        else if (strcmp(key, "difficulty") == 0)
            difficulty = whole;
        else if (strcmp(key, "totalXP") == 0)
            totalXP = whole;
        else if (strcmp(key, "sessionsPlayed") == 0)
            sessionsPlayed = whole;
        else if (strcmp(key, "lifetimeHits") == 0)
            lifetimeHits = whole;
        else if (strcmp(key, "lifetimeShots") == 0)
            lifetimeShots = whole;
        else if (strcmp(key, "lifetimeBestStreak") == 0)
            lifetimeBestStreak = whole;
        else if (strcmp(key, "totalPlaySeconds") == 0)
            totalPlaySeconds = whole;
        else if (strcmp(key, "lastPlayDay") == 0)
            lastPlayDay = whole;
        else if (strcmp(key, "dayStreak") == 0)
            dayStreak = whole;
    }

    fclose(file);

    // Never trust a file on disk: clamp everything to valid ranges.
    mouseSensitivity = std::clamp(mouseSensitivity, 0.1f, 3.0f);
    verticalSensitivityMultiplier =
        std::clamp(verticalSensitivityMultiplier, 0.1f, 1.5f);
    targetMovementSpeed = std::clamp(targetMovementSpeed, 0.0f, 10.0f);
    targetRadius = std::clamp(targetRadius, 0.3f, 1.2f);
    gameDuration =
        std::clamp(roundf(gameDuration / 30.0f) * 30.0f, 30.0f, 180.0f);
    graphicsQuality = std::clamp(graphicsQuality, 0, 3);
    resolutionIndex = 2;

    for (int i = 0; i < RESOLUTION_COUNT; i++)
    {
        if (resolutions[i].width == savedResolutionWidth)
            resolutionIndex = i;
    }

    displayMode = std::clamp(displayMode, 0, DISPLAY_COUNT - 1);
    gunSound = std::clamp(gunSound, 0, GUN_COUNT - 1);
    crosshairOutline = std::clamp(crosshairOutline, 0.0f, 4.0f);
    crosshairSize = std::clamp(crosshairSize, 0.5f, 2.5f);
    crosshairThickness = std::clamp(crosshairThickness, 1.0f, 6.0f);
    crosshairGap = std::clamp(crosshairGap, 0.0f, 15.0f);
    masterVolume = std::clamp(masterVolume, 0.0f, 1.0f);
    soundPack = std::clamp(soundPack, 0, SOUND_PACKS - 1);
    currentTheme = std::clamp(currentTheme, 0, THEME_COUNT - 1);
    currentRange = std::clamp(currentRange, 0, RANGE_COUNT - 1);
    targetShape = std::clamp(targetShape, 0, SHAPE_COUNT - 1);
    targetHueSlider = std::clamp(targetHueSlider, 0.0f, 1.0f);
    currentMode = std::clamp(currentMode, 0, GM_COUNT - 1);
    difficulty = std::clamp(difficulty, 0, 3);
    totalXP = std::max(totalXP, 0);
    dayStreak = std::max(dayStreak, 0);

    if (fpsLimit != 60 && fpsLimit != 120 &&
        fpsLimit != 144 && fpsLimit != 240)
        fpsLimit = 144;
}


// ============================================================
// SOUND (synthesised in code, no audio files needed)
// ============================================================

// A sound is built from layers (a thump + a crack + a ding...). Each layer
// has a waveform, a pitch sweep, a volume, a start delay and a decay.
enum { LW_SINE, LW_SQUARE, LW_SAW, LW_TRI, LW_NOISE };

struct SoundLayer
{
    int wave;
    float f0;          // start pitch (Hz)
    float f1;          // end pitch (Hz)
    float volume;
    float delay;       // seconds before the layer starts
    float length;      // seconds the layer lasts
    float decay;       // higher = dies away faster
    float brightness;  // noise only: 0 = dull rumble, 1 = harsh hiss
};

static Sound BuildSound(std::initializer_list<SoundLayer> layerList, float gain)
{
    const int maxLayers = 8;
    const int sampleRate = 44100;

    SoundLayer layers[maxLayers];
    int count = 0;

    for (const SoundLayer& layer : layerList)
    {
        if (count < maxLayers)
            layers[count++] = layer;
    }

    float duration = 0.0f;

    for (int i = 0; i < count; i++)
        duration = std::max(duration, layers[i].delay + layers[i].length);

    duration += 0.01f;

    unsigned int frameCount = (unsigned int)(sampleRate * duration);

    short* samples =
        (short*)MemAlloc((unsigned int)(frameCount * sizeof(short)));

    float phase[maxLayers] = {};
    float filtered[maxLayers] = {};
    unsigned int rng = 2463534242u;

    for (unsigned int i = 0; i < frameCount; i++)
    {
        float t = (float)i / (float)sampleRate;
        float mix = 0.0f;

        for (int l = 0; l < count; l++)
        {
            const SoundLayer& layer = layers[l];

            float local = t - layer.delay;

            if (local < 0.0f || local > layer.length)
                continue;

            float progress = local / layer.length;

            float frequency =
                layer.f0 * powf(layer.f1 / layer.f0, progress);

            float envelope =
                expf(-layer.decay * local) *
                std::min(1.0f, local / 0.001f) *
                std::min(1.0f, (layer.length - local) / 0.004f);

            float sample = 0.0f;

            if (layer.wave == LW_NOISE)
            {
                rng ^= rng << 13;
                rng ^= rng >> 17;
                rng ^= rng << 5;

                float white = ((rng & 0xFFFF) / 32768.0f) - 1.0f;

                // One-pole low-pass: lower brightness = darker noise.
                filtered[l] += (white - filtered[l]) * layer.brightness;
                sample = filtered[l];
            }
            else
            {
                phase[l] += frequency / (float)sampleRate;
                phase[l] -= floorf(phase[l]);

                switch (layer.wave)
                {
                    case LW_SINE:
                        sample = sinf(phase[l] * 2.0f * PI);
                        break;

                    case LW_SQUARE:
                        sample = phase[l] < 0.5f ? 0.6f : -0.6f;
                        break;

                    case LW_SAW:
                        sample = (phase[l] * 2.0f - 1.0f) * 0.7f;
                        break;

                    default:
                        sample = 4.0f * fabsf(phase[l] - 0.5f) - 1.0f;
                        break;
                }
            }

            mix += sample * envelope * layer.volume;
        }

        mix = std::clamp(mix * gain, -1.0f, 1.0f);
        samples[i] = (short)(mix * 32000.0f);
    }

    Wave wave = {};
    wave.frameCount = frameCount;
    wave.sampleRate = sampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = samples;

    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);

    return sound;
}

// Store a sound and give it extra voices so rapid shots can overlap.
static void SetSfx(int id, Sound sound)
{
    sfx[id][0] = sound;

    for (int v = 1; v < VOICES; v++)
        sfx[id][v] = LoadSoundAlias(sound);

    voiceCursor[id] = 0;
}

static void BuildSharedSounds()
{
    SetSfx(SND_DECOY, BuildSound({
        {LW_SQUARE, 130, 90, 0.6f, 0.00f, 0.25f, 8, 0},
        {LW_SAW, 65, 45, 0.5f, 0.00f, 0.25f, 8, 0}
    }, 0.45f));

    SetSfx(SND_ESCAPE, BuildSound({
        {LW_SINE, 420, 160, 0.8f, 0.00f, 0.20f, 12, 0},
        {LW_NOISE, 1, 1, 0.2f, 0.00f, 0.12f, 30, 0.2f}
    }, 0.35f));

    SetSfx(SND_TICK, BuildSound({
        {LW_SINE, 1300, 1300, 0.8f, 0.00f, 0.04f, 70, 0}
    }, 0.30f));

    SetSfx(SND_BEEP, BuildSound({
        {LW_TRI, 660, 660, 0.9f, 0.00f, 0.13f, 16, 0}
    }, 0.45f));

    SetSfx(SND_GO, BuildSound({
        {LW_SAW, 440, 880, 0.4f, 0.00f, 0.25f, 6, 0},
        {LW_SINE, 880, 1760, 0.6f, 0.00f, 0.30f, 7, 0}
    }, 0.45f));

    SetSfx(SND_END, BuildSound({
        {LW_TRI, 660, 660, 0.7f, 0.00f, 0.18f, 9, 0},
        {LW_TRI, 495, 495, 0.7f, 0.14f, 0.20f, 9, 0},
        {LW_TRI, 330, 330, 0.8f, 0.28f, 0.50f, 6, 0}
    }, 0.50f));

    // Level up: a quick rising arpeggio.
    SetSfx(SND_LEVEL, BuildSound({
        {LW_TRI, 523, 523, 0.7f, 0.00f, 0.22f, 8, 0},
        {LW_TRI, 659, 659, 0.7f, 0.09f, 0.22f, 8, 0},
        {LW_TRI, 784, 784, 0.7f, 0.18f, 0.22f, 8, 0},
        {LW_SINE, 1047, 1047, 0.9f, 0.27f, 0.55f, 5, 0}
    }, 0.50f));
}

// Sounds that change with the selected pack.
static void BuildPackSounds(int pack)
{
    switch (pack)
    {
        case 1: // TACTICAL - gunshots, hit ticks, bright dings
            SetSfx(SND_SHOT, BuildSound({
                {LW_NOISE, 1, 1, 0.9f, 0.00f, 0.020f, 160, 0.95f},
                {LW_NOISE, 1, 1, 0.8f, 0.00f, 0.140f, 26, 0.35f},
                {LW_SINE, 170, 45, 0.9f, 0.00f, 0.120f, 24, 0}
            }, 0.42f));
            SetSfx(SND_HIT, BuildSound({
                {LW_TRI, 2600, 2300, 0.8f, 0.00f, 0.07f, 55, 0},
                {LW_NOISE, 1, 1, 0.4f, 0.00f, 0.012f, 200, 0.9f}
            }, 0.50f));
            SetSfx(SND_BULLSEYE, BuildSound({
                {LW_TRI, 2600, 2300, 0.7f, 0.00f, 0.07f, 55, 0},
                {LW_SINE, 3900, 3900, 0.45f, 0.00f, 0.30f, 13, 0},
                {LW_SINE, 5200, 5200, 0.20f, 0.00f, 0.30f, 16, 0},
                {LW_NOISE, 1, 1, 0.4f, 0.00f, 0.012f, 200, 0.9f}
            }, 0.50f));
            SetSfx(SND_MISS, BuildSound({
                {LW_NOISE, 1, 1, 0.5f, 0.00f, 0.10f, 35, 0.12f},
                {LW_SINE, 110, 60, 0.5f, 0.00f, 0.09f, 35, 0}
            }, 0.40f));
            SetSfx(SND_TRACK, BuildSound({
                {LW_TRI, 1500, 1500, 0.6f, 0.00f, 0.03f, 90, 0}
            }, 0.25f));
            SetSfx(SND_GOLD, BuildSound({
                {LW_SINE, 1320, 1320, 0.6f, 0.00f, 0.35f, 9, 0},
                {LW_SINE, 1760, 1760, 0.6f, 0.07f, 0.35f, 9, 0},
                {LW_SINE, 2640, 2640, 0.6f, 0.14f, 0.40f, 8, 0},
                {LW_TRI, 3520, 3520, 0.2f, 0.14f, 0.30f, 10, 0}
            }, 0.50f));
            SetSfx(SND_COMBO, BuildSound({
                {LW_TRI, 700, 700, 0.7f, 0.00f, 0.09f, 22, 0},
                {LW_TRI, 1050, 1050, 0.7f, 0.07f, 0.14f, 16, 0}
            }, 0.50f));
            break;

        case 2: // ARCADE - 8-bit blips
            SetSfx(SND_SHOT, BuildSound({
                {LW_SQUARE, 900, 200, 0.7f, 0.00f, 0.09f, 30, 0},
                {LW_NOISE, 1, 1, 0.3f, 0.00f, 0.04f, 60, 0.6f}
            }, 0.65f));
            SetSfx(SND_HIT, BuildSound({
                {LW_SQUARE, 1046, 1046, 0.6f, 0.00f, 0.05f, 25, 0},
                {LW_SQUARE, 1568, 1568, 0.6f, 0.05f, 0.07f, 25, 0}
            }, 1.40f));
            SetSfx(SND_BULLSEYE, BuildSound({
                {LW_SQUARE, 1568, 1568, 0.6f, 0.00f, 0.05f, 20, 0},
                {LW_SQUARE, 2093, 2093, 0.6f, 0.05f, 0.05f, 20, 0},
                {LW_SQUARE, 2637, 2637, 0.6f, 0.10f, 0.12f, 12, 0}
            }, 1.40f));
            SetSfx(SND_MISS, BuildSound({
                {LW_SQUARE, 160, 70, 0.7f, 0.00f, 0.14f, 14, 0},
                {LW_NOISE, 1, 1, 0.3f, 0.00f, 0.06f, 40, 0.3f}
            }, 0.75f));
            SetSfx(SND_TRACK, BuildSound({
                {LW_SQUARE, 1200, 1200, 0.5f, 0.00f, 0.03f, 80, 0}
            }, 0.60f));
            SetSfx(SND_GOLD, BuildSound({
                {LW_SQUARE, 1047, 1047, 0.6f, 0.00f, 0.08f, 12, 0},
                {LW_SQUARE, 1319, 1319, 0.6f, 0.05f, 0.08f, 12, 0},
                {LW_SQUARE, 1568, 1568, 0.6f, 0.10f, 0.08f, 12, 0},
                {LW_SQUARE, 2093, 2093, 0.6f, 0.15f, 0.20f, 8, 0}
            }, 1.20f));
            SetSfx(SND_COMBO, BuildSound({
                {LW_SQUARE, 600, 1200, 0.7f, 0.00f, 0.16f, 10, 0}
            }, 1.20f));
            break;

        case 3: // LASER - sci-fi
            SetSfx(SND_SHOT, BuildSound({
                {LW_SAW, 2600, 260, 0.5f, 0.00f, 0.15f, 18, 0},
                {LW_SINE, 1300, 150, 0.6f, 0.00f, 0.15f, 18, 0},
                {LW_NOISE, 1, 1, 0.25f, 0.00f, 0.02f, 120, 0.9f}
            }, 0.45f));
            SetSfx(SND_HIT, BuildSound({
                {LW_SINE, 900, 300, 0.8f, 0.00f, 0.10f, 30, 0},
                {LW_TRI, 1800, 1200, 0.4f, 0.00f, 0.06f, 50, 0},
                {LW_NOISE, 1, 1, 0.5f, 0.00f, 0.015f, 160, 0.8f}
            }, 0.50f));
            SetSfx(SND_BULLSEYE, BuildSound({
                {LW_SINE, 2000, 3600, 0.7f, 0.00f, 0.14f, 18, 0},
                {LW_SINE, 3000, 3000, 0.4f, 0.03f, 0.20f, 16, 0},
                {LW_SINE, 4500, 4500, 0.25f, 0.06f, 0.20f, 14, 0}
            }, 0.45f));
            SetSfx(SND_MISS, BuildSound({
                {LW_SAW, 500, 120, 0.5f, 0.00f, 0.12f, 25, 0},
                {LW_NOISE, 1, 1, 0.2f, 0.00f, 0.08f, 40, 0.2f}
            }, 0.30f));
            SetSfx(SND_TRACK, BuildSound({
                {LW_SINE, 900, 1100, 0.6f, 0.00f, 0.05f, 60, 0}
            }, 0.16f));
            SetSfx(SND_GOLD, BuildSound({
                {LW_SINE, 1500, 1500, 0.5f, 0.00f, 0.35f, 8, 0},
                {LW_SINE, 2000, 2000, 0.5f, 0.04f, 0.35f, 8, 0},
                {LW_SINE, 2500, 2500, 0.5f, 0.08f, 0.35f, 8, 0},
                {LW_SINE, 3000, 3000, 0.5f, 0.12f, 0.35f, 8, 0}
            }, 0.45f));
            SetSfx(SND_COMBO, BuildSound({
                {LW_SINE, 400, 1600, 0.8f, 0.00f, 0.20f, 10, 0}
            }, 0.45f));
            break;

        case 4: // POP - soft and bubbly
            SetSfx(SND_SHOT, BuildSound({
                {LW_SINE, 320, 110, 0.9f, 0.00f, 0.07f, 38, 0},
                {LW_NOISE, 1, 1, 0.5f, 0.00f, 0.03f, 70, 0.15f}
            }, 0.50f));
            SetSfx(SND_HIT, BuildSound({
                {LW_SINE, 420, 1000, 0.9f, 0.00f, 0.06f, 40, 0},
                {LW_SINE, 1500, 1500, 0.35f, 0.00f, 0.04f, 60, 0}
            }, 0.55f));
            SetSfx(SND_BULLSEYE, BuildSound({
                {LW_SINE, 900, 1800, 0.8f, 0.00f, 0.10f, 24, 0},
                {LW_SINE, 2700, 2700, 0.5f, 0.03f, 0.18f, 20, 0}
            }, 0.50f));
            SetSfx(SND_MISS, BuildSound({
                {LW_SINE, 210, 130, 0.7f, 0.00f, 0.06f, 45, 0}
            }, 0.25f));
            SetSfx(SND_TRACK, BuildSound({
                {LW_SINE, 520, 520, 0.6f, 0.00f, 0.025f, 100, 0}
            }, 0.18f));
            SetSfx(SND_GOLD, BuildSound({
                {LW_SINE, 1000, 1000, 0.7f, 0.00f, 0.20f, 12, 0},
                {LW_SINE, 1500, 1500, 0.7f, 0.06f, 0.20f, 12, 0},
                {LW_SINE, 2000, 2000, 0.7f, 0.12f, 0.30f, 10, 0}
            }, 0.50f));
            SetSfx(SND_COMBO, BuildSound({
                {LW_SINE, 500, 1000, 0.8f, 0.00f, 0.14f, 14, 0}
            }, 0.50f));
            break;

        default: // CLASSIC - the original smooth tones
        {
            auto tone = [](float f, float sweep, float duration, float volume)
            {
                float f1 = std::max(30.0f, f + sweep);

                return BuildSound({
                    {LW_SINE, f, f1, 1.0f, 0.00f, duration, 5.0f / duration, 0}
                }, volume);
            };

            SetSfx(SND_SHOT, tone(300.0f, -150.0f, 0.04f, 0.30f));
            SetSfx(SND_HIT, tone(900.0f, 500.0f, 0.09f, 0.50f));
            SetSfx(SND_BULLSEYE, tone(1500.0f, 700.0f, 0.10f, 0.45f));
            SetSfx(SND_MISS, tone(180.0f, -60.0f, 0.07f, 0.35f));
            SetSfx(SND_TRACK, tone(700.0f, 200.0f, 0.05f, 0.16f));
            SetSfx(SND_GOLD, tone(1100.0f, 1400.0f, 0.28f, 0.50f));
            SetSfx(SND_COMBO, tone(500.0f, 900.0f, 0.20f, 0.45f));
            break;
        }
    }
}

static void UnloadSfx(int id)
{
    if (sfx[id][0].frameCount == 0)
        return;

    // Aliases must go before the sound that owns the sample data.
    for (int v = 1; v < VOICES; v++)
        UnloadSoundAlias(sfx[id][v]);

    UnloadSound(sfx[id][0]);

    for (int v = 0; v < VOICES; v++)
        sfx[id][v] = Sound{};
}

static void UnloadPackSounds()
{
    for (int id = 0; id < SND_TOTAL; id++)
        UnloadSfx(id);
}

// ---- gun sounds ---------------------------------------------------------
// Each is built from a sharp crack, a body and a low thump, plus extras
// like metal rings, echoes or pump clicks.
static Sound BuildGunSound(int gun)
{
    switch (gun)
    {
        case 1: // ASSAULT RIFLE: tight, punchy crack
            return BuildSound({
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.018f, 170, 0.95f},
                {LW_NOISE, 1, 1, 0.75f, 0.000f, 0.100f, 32, 0.45f},
                {LW_SINE, 150, 55, 0.90f, 0.000f, 0.090f, 30, 0}
            }, 0.40f);

        case 2: // PISTOL: short and snappy
            return BuildSound({
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.014f, 200, 0.98f},
                {LW_NOISE, 1, 1, 0.60f, 0.000f, 0.070f, 45, 0.60f},
                {LW_SINE, 220, 90, 0.70f, 0.000f, 0.060f, 40, 0}
            }, 0.42f);

        case 3: // MAGNUM: big boom with an echo
            return BuildSound({
                {LW_NOISE, 1, 1, 1.00f, 0.000f, 0.030f, 90, 0.90f},
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.300f, 12, 0.30f},
                {LW_SINE, 110, 35, 1.00f, 0.000f, 0.250f, 12, 0},
                {LW_NOISE, 1, 1, 0.25f, 0.090f, 0.200f, 10, 0.15f}
            }, 0.45f);

        case 4: // SNIPER: huge crack, long tail, bolt click
            return BuildSound({
                {LW_NOISE, 1, 1, 1.00f, 0.000f, 0.025f, 120, 1.00f},
                {LW_NOISE, 1, 1, 0.70f, 0.000f, 0.550f, 6, 0.25f},
                {LW_SINE, 90, 28, 0.90f, 0.000f, 0.500f, 6, 0},
                {LW_NOISE, 1, 1, 0.25f, 0.180f, 0.350f, 8, 0.10f},
                {LW_TRI, 2400, 2400, 0.25f, 0.450f, 0.020f, 150, 0}
            }, 0.42f);

        case 5: // SMG: tiny rapid pop
            return BuildSound({
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.012f, 220, 0.90f},
                {LW_NOISE, 1, 1, 0.50f, 0.000f, 0.050f, 60, 0.70f},
                {LW_SINE, 260, 120, 0.50f, 0.000f, 0.040f, 60, 0}
            }, 0.34f);

        case 6: // SHOTGUN: wide blast, then the pump
            return BuildSound({
                {LW_NOISE, 1, 1, 1.00f, 0.000f, 0.040f, 60, 0.85f},
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.220f, 14, 0.40f},
                {LW_SINE, 120, 40, 1.00f, 0.000f, 0.200f, 14, 0},
                {LW_NOISE, 1, 1, 0.50f, 0.350f, 0.020f, 120, 0.80f},
                {LW_NOISE, 1, 1, 0.50f, 0.430f, 0.020f, 120, 0.80f}
            }, 0.42f);

        case 7: // SILENCED: a soft "pfft"
            return BuildSound({
                {LW_NOISE, 1, 1, 0.50f, 0.000f, 0.050f, 55, 0.35f},
                {LW_SINE, 130, 70, 0.35f, 0.000f, 0.050f, 50, 0},
                {LW_NOISE, 1, 1, 0.25f, 0.000f, 0.008f, 250, 0.90f}
            }, 0.60f);

        case 8: // REVOLVER: heavy shot with a metal ring
            return BuildSound({
                {LW_NOISE, 1, 1, 1.00f, 0.000f, 0.020f, 150, 0.95f},
                {LW_NOISE, 1, 1, 0.80f, 0.000f, 0.160f, 20, 0.40f},
                {LW_SINE, 140, 45, 1.00f, 0.000f, 0.140f, 20, 0},
                {LW_TRI, 1500, 1500, 0.30f, 0.020f, 0.250f, 14, 0}
            }, 0.42f);

        case 9: // LASER BLASTER: classic "pew"
            return BuildSound({
                {LW_SQUARE, 1800, 400, 0.45f, 0.000f, 0.120f, 22, 0},
                {LW_SINE, 900, 200, 0.50f, 0.000f, 0.120f, 22, 0}
            }, 0.50f);

        case 10: // PLASMA: low pulsing zap
            return BuildSound({
                {LW_SINE, 300, 900, 0.70f, 0.000f, 0.080f, 20, 0},
                {LW_SAW, 200, 80, 0.50f, 0.000f, 0.250f, 10, 0},
                {LW_NOISE, 1, 1, 0.25f, 0.000f, 0.150f, 20, 0.30f}
            }, 0.45f);

        case 11: // RAILGUN: charge up, then a huge crack
            return BuildSound({
                {LW_SINE, 200, 1800, 0.50f, 0.000f, 0.180f, 4, 0},
                {LW_NOISE, 1, 1, 1.00f, 0.170f, 0.020f, 150, 1.00f},
                {LW_SINE, 150, 40, 0.90f, 0.170f, 0.300f, 10, 0},
                {LW_SAW, 3000, 300, 0.30f, 0.170f, 0.250f, 12, 0}
            }, 0.42f);

        case 12: // MECH CLICK: a crisp mechanical switch
            return BuildSound({
                {LW_NOISE, 1, 1, 0.90f, 0.000f, 0.006f, 400, 0.90f},
                {LW_TRI, 3200, 2600, 0.50f, 0.000f, 0.012f, 250, 0},
                {LW_SINE, 160, 100, 0.40f, 0.002f, 0.030f, 90, 0}
            }, 0.45f);

        case 13: // ARCADE ZAP
            return BuildSound({
                {LW_SQUARE, 1400, 180, 0.70f, 0.000f, 0.100f, 22, 0},
                {LW_NOISE, 1, 1, 0.20f, 0.000f, 0.030f, 80, 0.60f}
            }, 0.60f);

        default: // 14: BUBBLE POP
            return BuildSound({
                {LW_SINE, 380, 1100, 0.90f, 0.000f, 0.050f, 45, 0},
                {LW_SINE, 1800, 1800, 0.25f, 0.000f, 0.030f, 70, 0}
            }, 0.50f);
    }
}

// Swap the shot sound for the chosen gun (0 keeps the pack's own sound).
static void ApplyGunToShot()
{
    if (!audioReady || gunSound <= 0)
        return;

    UnloadSfx(SND_SHOT);
    SetSfx(SND_SHOT, BuildGunSound(gunSound));
}

// Rebuild everything for a different sound pack (used by the Customize screen).
void ApplySoundPack(int pack)
{
    soundPack = std::clamp(pack, 0, SOUND_PACKS - 1);

    if (!audioReady)
        return;

    UnloadPackSounds();
    BuildSharedSounds();
    BuildPackSounds(soundPack);
    ApplyGunToShot();
}

// Choose a gun sound. 0 goes back to the sound pack's own shot.
void ApplyGunSound(int gun)
{
    gunSound = std::clamp(gun, 0, GUN_COUNT - 1);

    if (!audioReady)
        return;

    // A full clean rebuild: frees the old sounds, then applies pack + gun.
    ApplySoundPack(soundPack);
}

void LoadGameSounds()
{
    InitAudioDevice();
    audioReady = IsAudioDeviceReady();

    if (!audioReady)
        return;

    SetMasterVolume(masterVolume);

    BuildSharedSounds();
    BuildPackSounds(soundPack);
    ApplyGunToShot();
}

void UnloadGameSounds()
{
    if (!audioReady)
        return;

    UnloadPackSounds();
    CloseAudioDevice();
}

void PlaySfx(int id)
{
    if (!audioReady || !soundEnabled)
        return;

    // Rotate through the voices so quick repeats overlap instead of cutting off.
    int voice = voiceCursor[id];
    voiceCursor[id] = (voice + 1) % VOICES;

    SetSoundPitch(sfx[id][voice], 1.0f);
    PlaySound(sfx[id][voice]);
}

// Same, with a pitch change.
static void PlaySfxPitched(int id, float pitch)
{
    if (!audioReady || !soundEnabled)
        return;

    int voice = voiceCursor[id];
    voiceCursor[id] = (voice + 1) % VOICES;

    SetSoundPitch(sfx[id][voice], pitch);
    PlaySound(sfx[id][voice]);
}

// Every click makes a shot sound, nudged slightly so it never sounds robotic.
void PlayShotSound()
{
    if (!shotSoundEnabled)
        return;

    PlaySfxPitched(SND_SHOT, 1.0f + RandomFloat(-0.05f, 0.05f));
}

void PlayHitSound()
{
    // Pitch climbs with your streak.
    PlaySfxPitched(
        SND_HIT,
        1.0f + std::min(streak, 12) * 0.035f + RandomFloat(-0.02f, 0.02f)
    );
}


// ============================================================
// UI ANIMATION HELPERS
// ============================================================

float Clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

float EaseOutCubic(float t)
{
    t = Clamp01(t);
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

// Overshoots slightly then settles: great for pop-ins.
float EaseOutBack(float t)
{
    t = Clamp01(t);

    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    float u = t - 1.0f;

    return 1.0f + c3 * u * u * u + c1 * u * u;
}

// 0 -> 1 over `duration`, starting `delay` seconds after the screen opened.
// Use it to stagger elements sliding and fading in.
float Intro(float delay, float duration = 0.45f)
{
    return EaseOutCubic((screenTime - delay) / duration);
}

// Multiply a colour's opacity.
Color Alpha(Color color, float amount)
{
    amount = Clamp01(amount);
    color.a = (unsigned char)(color.a * amount);
    return color;
}

// Smooth 0..1 hover amount that eases in and out per widget.
struct HoverState
{
    unsigned int key;
    float value;
};

static HoverState hoverStates[128] = {};

unsigned int UiKey(const char* text, float x, float y)
{
    unsigned int hash = 5381u;

    for (const char* c = text; *c; c++)
        hash = hash * 33u + (unsigned char)*c;

    // Unsigned maths so large positions can't overflow.
    return hash ^ (((unsigned int)(int)x * 73856093u) ^ ((unsigned int)(int)y * 19349663u));
}

float HoverAnim(unsigned int key, bool hovered)
{
    HoverState& state = hoverStates[key % 128u];

    if (state.key != key)
    {
        state.key = key;
        state.value = 0.0f;
    }

    float speed = std::min(1.0f, GetFrameTime() * 14.0f);
    state.value += ((hovered ? 1.0f : 0.0f) - state.value) * speed;

    return state.value;
}

// ---- reusable widgets (used by Settings, Crosshair and Customize) ----------

// Horizontal slider with a draggable knob. Returns true while the value changes.
static const float* activeUiSlider = nullptr;

bool UiSlider(float* value, float minValue, float maxValue, Rectangle bar)
{
    Vector2 mouse = GetMousePosition();
    Rectangle grab = {bar.x - 8.0f, bar.y - 12.0f, bar.width + 16.0f, bar.height + 24.0f};

    bool hovered = CheckCollisionPointRec(mouse, grab);
    unsigned int key = (unsigned int)((size_t)value >> 2) ^ 0x5bd1e995u;
    float hover = HoverAnim(key, hovered || activeUiSlider == value);

    if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        activeUiSlider = value;

    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        activeUiSlider = nullptr;

    bool changed = false;

    if (activeUiSlider == value)
    {
        float t = Clamp01((mouse.x - bar.x) / bar.width);
        float newValue = minValue + t * (maxValue - minValue);

        if (newValue != *value)
        {
            *value = newValue;
            changed = true;
        }
    }

    float t = Clamp01((*value - minValue) / (maxValue - minValue));

    DrawRectangleRec(bar, Color{48, 48, 54, 255});
    DrawRectangleRec({bar.x, bar.y, bar.width * t, bar.height}, RED_MAIN);

    Vector2 knob = {bar.x + bar.width * t, bar.y + bar.height * 0.5f};

    DrawCircleV(knob, 9.0f + hover * 2.0f, Fade(RED_MAIN, 0.25f * hover));
    DrawCircleV(knob, 7.0f, WHITE);
    DrawCircleV(knob, 3.5f, RED_MAIN);

    return changed;
}

// Animated on/off switch.
void UiSwitch(bool value, Rectangle area, unsigned int key)
{
    float anim = HoverAnim(key ^ 0x2545F491u, value);

    Color track = MixColor(Color{58, 58, 66, 255}, RED_MAIN, anim);

    DrawRectangleRounded(area, 1.0f, 12, track);

    float knobRadius = area.height * 0.5f - 3.0f;
    float knobX = area.x + area.height * 0.5f + anim * (area.width - area.height);

    DrawCircleV({knobX, area.y + area.height * 0.5f}, knobRadius, WHITE);
}


// ============================================================
// SCREEN MANAGEMENT
// ============================================================

void SetGameScreen(GameScreen newScreen)
{
    bool wasInSettings =
        currentScreen == SETTINGS || currentScreen == CROSSHAIR ||
        currentScreen == CUSTOMIZE_SCREEN;

    bool goingToSettings =
        newScreen == SETTINGS || newScreen == CROSSHAIR;

    // Screens fade in, except when pausing or resuming a run.
    screenFade = !(newScreen == PAUSED || (newScreen == GAME && currentScreen == PAUSED));
    screenTime = 0.0f;

    currentScreen = newScreen;

    // Settings are saved whenever you leave the settings screens.
    if (wasInSettings && !goingToSettings)
        SaveSettings();

    if (currentScreen == GAME)
    {
        DisableCursor();
        GetMouseDelta();
    }
    else
    {
        EnableCursor();
    }
}


// ============================================================
// CAMERA
// ============================================================

void UpdateCamera()
{
    Vector2 mouse = GetMouseDelta();

    mouse.x = std::clamp(mouse.x, -100.0f, 100.0f);
    mouse.y = std::clamp(mouse.y, -100.0f, 100.0f);

    cameraYaw += mouse.x * mouseSensitivity * 0.0025f;

    cameraPitch -=
        mouse.y * verticalSensitivityMultiplier * 0.0025f;

    cameraPitch = std::clamp(cameraPitch, -1.45f, 1.45f);

    camera.position = {0.0f, 2.0f, 0.0f};

    const float lookDistance = 20.0f;

    Vector3 direction =
    {
        sinf(cameraYaw) * cosf(cameraPitch),
        sinf(cameraPitch),
        -cosf(cameraYaw) * cosf(cameraPitch)
    };

    camera.target =
    {
        camera.position.x + direction.x * lookDistance,
        camera.position.y + direction.y * lookDistance,
        camera.position.z + direction.z * lookDistance
    };

    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 75.0f;
    camera.projection = CAMERA_PERSPECTIVE;
}


// ============================================================
// HELPERS, PROGRESSION AND DAILY CHALLENGES
// ============================================================

Color GetComboColor(int multiplier)
{
    return comboColors[std::clamp(multiplier, 1, 8)];
}

// Survival always has a clock. Other modes use the timer setting.
bool TimedSession()
{
    return currentMode == GM_SURVIVAL || timerEnabled;
}

int GetToday()
{
    return (int)((long long)time(nullptr) / 86400LL);
}

int XPToNextLevel(int level)
{
    return 250 + 75 * level;
}

int GetLevelFromXP(int xp, int* into, int* needed)
{
    int level = 1;

    while (xp >= XPToNextLevel(level) && level < 999)
    {
        xp -= XPToNextLevel(level);
        level++;
    }

    if (into)
        *into = xp;

    if (needed)
        *needed = XPToNextLevel(level);

    return level;
}

const char* GetRankTitle(int level)
{
    if (level >= 40) return "LEGEND";
    if (level >= 30) return "PHANTOM";
    if (level >= 22) return "ELITE";
    if (level >= 15) return "SNIPER";
    if (level >= 10) return "SHARPSHOOTER";
    if (level >= 6)  return "MARKSMAN";
    if (level >= 3)  return "RECRUIT";

    return "ROOKIE";
}

// Three daily challenges, the same for the whole day.
void GenerateDailyChallenges(int day)
{
    unsigned int seed = (unsigned int)day * 2654435761u + 977u;

    auto next = [&seed]() -> int
    {
        seed = seed * 1664525u + 1013904223u;
        return (int)((seed >> 16) & 0x7fff);
    };

    const int typeCount = 6;

    int types[3];
    types[0] = next() % typeCount;
    types[1] = (types[0] + 1 + next() % (typeCount - 1)) % typeCount;

    do
    {
        types[2] = next() % typeCount;
    }
    while (types[2] == types[0] || types[2] == types[1]);

    static const int hitOptions[]      = {40, 50, 60, 70, 80};
    static const int streakOptions[]   = {12, 15, 20, 25};
    static const int accuracyOptions[] = {80, 85, 90};
    static const int scoreOptions[]    = {5000, 8000, 10000, 15000};
    static const int goldOptions[]     = {2, 3, 4};
    static const int bullseyeOptions[] = {10, 20, 30};

    for (int i = 0; i < 3; i++)
    {
        dailyType[i] = types[i];

        switch (types[i])
        {
            case 0: dailyTarget[i] = hitOptions[next() % 5]; break;
            case 1: dailyTarget[i] = streakOptions[next() % 4]; break;
            case 2: dailyTarget[i] = accuracyOptions[next() % 3]; break;
            case 3: dailyTarget[i] = scoreOptions[next() % 4]; break;
            case 4: dailyTarget[i] = goldOptions[next() % 3]; break;
            default: dailyTarget[i] = bullseyeOptions[next() % 3]; break;
        }
    }
}

void RefreshDaily()
{
    int today = GetToday();

    if (dailyDoneDay != today)
    {
        dailyDoneDay = today;

        for (int i = 0; i < 3; i++)
            dailyDone[i] = false;
    }

    GenerateDailyChallenges(today);
}

void DailyText(int index, char* out, int size)
{
    int v = dailyTarget[index];

    switch (dailyType[index])
    {
        case 0: snprintf(out, size, "HIT %d TARGETS IN ONE SESSION", v); break;
        case 1: snprintf(out, size, "REACH A %d HIT STREAK", v); break;
        case 2: snprintf(out, size, "FINISH WITH %d%% ACCURACY (30+ SHOTS)", v); break;
        case 3: snprintf(out, size, "SCORE %d IN ONE SESSION", v); break;
        case 4: snprintf(out, size, "HIT %d GOLD TARGETS IN ONE SESSION", v); break;
        default: snprintf(out, size, "LAND %d BULLSEYES IN ONE SESSION", v); break;
    }
}

float GetAccuracy()
{
    if (currentMode == GM_TRACKING)
    {
        if (trackTotalTime <= 0.0f)
            return 0.0f;

        return trackOnTime / trackTotalTime * 100.0f;
    }

    int total = hits + misses;

    if (total == 0)
        return 0.0f;

    return (float)hits / total * 100.0f;
}

int GetScoreMultiplier()
{
    // x1 to start, +1 for every 5 hits in a row, capped at x8.
    return std::min(1 + streak / 5, 8);
}

// 0 at the start of a run, 1 after 90 seconds. Drives survival difficulty.
float SurvivalRamp()
{
    return std::min(1.0f, sessionElapsed / 90.0f);
}

int GetActiveTargetCount()
{
    switch (currentMode)
    {
        case GM_FLICK:    return 1;
        case GM_TRACKING: return 1;
        case GM_SURVIVAL: return 5;
        default:          return TARGET_COUNT;
    }
}

// Survival only: change the clock and flash the change on the HUD.
void AddTime(float seconds)
{
    if (currentMode != GM_SURVIVAL)
        return;

    remainingTime = std::min(remainingTime + seconds, SURVIVAL_CAP);

    timeDeltaValue = seconds;
    timeDeltaTimer = 0.8f;
}

float TargetScale(const Target& target)
{
    if (target.lifetime <= 0.0f)
        return 1.0f;

    float fraction = std::clamp(target.age / target.lifetime, 0.0f, 1.0f);

    // Targets that can escape shrink as they run out of time.
    return 1.0f - 0.4f * fraction;
}

// ============================================================
// POPUPS AND HIT PARTICLES
// ============================================================

void ClearPopups()
{
    for (int i = 0; i < MAX_POPUPS; i++)
        popups[i].life = 0.0f;
}

void SpawnPopup(
    Vector3 position,
    const char* text,
    Color color,
    float size,
    bool screenSpace
)
{
    int slot = 0;

    for (int i = 0; i < MAX_POPUPS; i++)
    {
        if (popups[i].life <= 0.0f)
        {
            slot = i;
            break;
        }

        // No free slot: recycle the one closest to dying.
        if (popups[i].life < popups[slot].life)
            slot = i;
    }

    popups[slot].position = position;
    snprintf(popups[slot].text, sizeof(popups[slot].text), "%s", text);
    popups[slot].color = color;
    popups[slot].size = size;
    popups[slot].maxLife = screenSpace ? 1.1f : 0.85f;
    popups[slot].life = popups[slot].maxLife;
    popups[slot].screenSpace = screenSpace;
}

void SpawnWorldPopup(Vector3 position, const char* text, Color color, float size)
{
    SpawnPopup(position, text, color, size, false);
}

// Big announcement above the crosshair (combos, milestones...).
void SpawnScreenPopup(const char* text, Color color, float size, float yOffset)
{
    Vector3 position =
    {
        GetScreenWidth() / 2.0f,
        GetScreenHeight() / 2.0f - 110.0f + yOffset,
        0.0f
    };

    SpawnPopup(position, text, color, size, true);
}

void UpdatePopups(float deltaTime)
{
    for (int i = 0; i < MAX_POPUPS; i++)
    {
        if (popups[i].life > 0.0f)
            popups[i].life -= deltaTime;
    }
}

void ClearParticles()
{
    for (int i = 0; i < MAX_PARTICLES; i++)
        particles[i].life = 0.0f;
}

void SpawnHitParticles(Vector3 origin, Color color, int count)
{
    int spawned = 0;

    for (int i = 0; i < MAX_PARTICLES && spawned < count; i++)
    {
        if (particles[i].life > 0.0f)
            continue;

        float dx = RandomFloat(-1.0f, 1.0f);
        float dy = RandomFloat(-1.0f, 1.0f);
        float dz = RandomFloat(-0.2f, 1.0f);

        float length = sqrtf(dx * dx + dy * dy + dz * dz);

        if (length < 0.05f)
        {
            dx = 0.0f;
            dy = 0.0f;
            dz = 1.0f;
            length = 1.0f;
        }

        float speed = RandomFloat(2.0f, 6.0f);

        particles[i].position = {origin.x, origin.y, origin.z + 0.3f};

        particles[i].velocity =
        {
            dx / length * speed,
            dy / length * speed,
            dz / length * speed
        };

        particles[i].maxLife = RandomFloat(0.3f, 0.6f);
        particles[i].life = particles[i].maxLife;
        particles[i].size = RandomFloat(0.05f, 0.12f);
        particles[i].color = color;

        spawned++;
    }
}

void UpdateParticles(float deltaTime)
{
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        if (particles[i].life <= 0.0f)
            continue;

        particles[i].life -= deltaTime;

        particles[i].position.x += particles[i].velocity.x * deltaTime;
        particles[i].position.y += particles[i].velocity.y * deltaTime;
        particles[i].position.z += particles[i].velocity.z * deltaTime;

        particles[i].velocity.y -= 5.0f * deltaTime;
    }
}

void DrawParticles()
{
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        if (particles[i].life <= 0.0f)
            continue;

        float fraction = particles[i].life / particles[i].maxLife;
        float size = particles[i].size * (0.4f + 0.6f * fraction);

        DrawCubeV(
            particles[i].position,
            {size, size, size},
            Fade(particles[i].color, fraction)
        );
    }
}

// ============================================================
// HIT GHOSTS (a target that expands and fades when you break it)
// ============================================================

void ClearGhosts()
{
    for (int i = 0; i < MAX_GHOSTS; i++)
        ghosts[i].age = 99.0f;
}

void SpawnGhost(Vector3 position, float radius, int type)
{
    int slot = 0;

    for (int i = 0; i < MAX_GHOSTS; i++)
    {
        if (ghosts[i].age >= 0.3f)
        {
            slot = i;
            break;
        }

        if (ghosts[i].age > ghosts[slot].age)
            slot = i;
    }

    ghosts[slot].position = position;
    ghosts[slot].radius = radius;
    ghosts[slot].type = type;
    ghosts[slot].age = 0.0f;
}

void UpdateGhosts(float deltaTime)
{
    for (int i = 0; i < MAX_GHOSTS; i++)
        ghosts[i].age += deltaTime;
}


// ============================================================
// TARGET SHAPES AND COLOURS
// ============================================================

const char* shapeNames[SHAPE_COUNT] =
{
    "CIRCLE", "SQUARE", "DIAMOND", "HEXAGON", "ORB",
    "TRIANGLE", "PENTAGON", "OCTAGON", "STAR", "CROSS", "HEART"
};

// The colour slider skips the yellow band so normal targets can never be
// mistaken for gold ones.
float HueFromSlider(float value)
{
    float hue = Clamp01(value) * 320.0f;

    if (hue > 30.0f)
        hue += 40.0f;

    return hue;
}

float SliderFromHue(float hue)
{
    hue = fmodf(hue, 360.0f);

    if (hue < 0.0f)
        hue += 360.0f;

    if (hue <= 30.0f)
        return hue / 320.0f;

    return std::max(hue - 40.0f, 30.0f) / 320.0f;
}

static void BuildPalette(TargetPalette& palette, float hue)
{
    palette.outer = ColorFromHSV(hue, 0.80f, 0.14f);
    palette.ring  = ColorFromHSV(hue, 0.87f, 1.00f);
    palette.inner = ColorFromHSV(hue, 0.85f, 0.22f);
    palette.core  = ColorFromHSV(hue, 0.73f, 1.00f);
    palette.dot   = ColorFromHSV(hue, 0.40f, 1.00f);
}

// Rebuild the normal and decoy palettes from the colour setting.
// Decoys always use a contrasting colour so they stay easy to spot.
void RebuildTargetPalettes()
{
    targetPalettes[TT_NORMAL] = defaultPalettes[TT_NORMAL];
    targetPalettes[TT_GOLD] = defaultPalettes[TT_GOLD];
    targetPalettes[TT_DECOY] = defaultPalettes[TT_DECOY];

    if (targetHueSlider <= 0.001f)
        return;

    float hue = HueFromSlider(targetHueSlider);

    BuildPalette(targetPalettes[TT_NORMAL], hue);

    float decoy = fmodf(hue + 210.0f, 360.0f);

    // Stay out of the gold band.
    if (decoy >= 25.0f && decoy <= 75.0f)
        decoy = fmodf(decoy + 80.0f, 360.0f);

    BuildPalette(targetPalettes[TT_DECOY], decoy);
}

// ---- shape outlines -------------------------------------------------------
// Every non-round shape is a list of corner points around its centre. They're
// all scaled to the same AREA as a circle, so no shape is easier or harder
// to hit than another at the same size setting.
struct ShapePoly
{
    int count;
    float x[48];
    float y[48];
};

static ShapePoly shapePolys[SHAPE_COUNT];

static bool IsRoundShape(int shape)
{
    return shape == SHAPE_CIRCLE || shape == SHAPE_ORB;
}

static void FinishPoly(ShapePoly& poly, const float* xs, const float* ys, int n)
{
    poly.count = n;

    float area = 0.0f;
    float cx = 0.0f;
    float cy = 0.0f;

    for (int i = 0; i < n; i++)
    {
        int j = (i + 1) % n;
        float cross = xs[i] * ys[j] - xs[j] * ys[i];

        area += cross;
        cx += (xs[i] + xs[j]) * cross;
        cy += (ys[i] + ys[j]) * cross;
    }

    area *= 0.5f;
    cx /= (6.0f * area);
    cy /= (6.0f * area);

    // Counter-clockwise order, centred on the middle of the shape.
    bool reverse = area < 0.0f;
    float scale = sqrtf(PI / fabsf(area));

    for (int i = 0; i < n; i++)
    {
        int source = reverse ? n - 1 - i : i;

        poly.x[i] = (xs[source] - cx) * scale;
        poly.y[i] = (ys[source] - cy) * scale;
    }
}

static void RegularPoly(ShapePoly& poly, int sides, float startAngle)
{
    float xs[48];
    float ys[48];

    for (int i = 0; i < sides; i++)
    {
        float angle = startAngle + i * 2.0f * PI / sides;

        xs[i] = cosf(angle);
        ys[i] = sinf(angle);
    }

    FinishPoly(poly, xs, ys, sides);
}

void BuildShapePolygons()
{
    RegularPoly(shapePolys[SHAPE_SQUARE], 4, PI / 4.0f);
    RegularPoly(shapePolys[SHAPE_DIAMOND], 4, 0.0f);
    RegularPoly(shapePolys[SHAPE_HEXAGON], 6, 0.0f);
    RegularPoly(shapePolys[SHAPE_TRIANGLE], 3, PI / 2.0f);
    RegularPoly(shapePolys[SHAPE_PENTAGON], 5, PI / 2.0f);
    RegularPoly(shapePolys[SHAPE_OCTAGON], 8, PI / 8.0f);

    // Five-point star: points alternate between outer and inner corners.
    {
        float xs[10];
        float ys[10];

        for (int i = 0; i < 10; i++)
        {
            float radius = (i % 2 == 0) ? 1.0f : 0.45f;
            float angle = PI / 2.0f + i * PI / 5.0f;

            xs[i] = cosf(angle) * radius;
            ys[i] = sinf(angle) * radius;
        }

        FinishPoly(shapePolys[SHAPE_STAR], xs, ys, 10);
    }

    // Plus sign.
    {
        const float w = 0.36f;
        const float xs[12] = {-w, -w, -1, -1, -w, -w, w, w, 1, 1, w, w};
        const float ys[12] = {1, w, w, -w, -w, -1, -1, -w, -w, w, w, 1};

        FinishPoly(shapePolys[SHAPE_CROSS], xs, ys, 12);
    }

    // Heart (classic parametric curve).
    {
        float xs[32];
        float ys[32];

        for (int i = 0; i < 32; i++)
        {
            float t = i * 2.0f * PI / 32.0f;

            xs[i] = 16.0f * powf(sinf(t), 3.0f);
            ys[i] = 13.0f * cosf(t) - 5.0f * cosf(2.0f * t)
                  - 2.0f * cosf(3.0f * t) - cosf(4.0f * t);
        }

        FinishPoly(shapePolys[SHAPE_HEART], xs, ys, 32);
    }
}

// ---- hit detection ------------------------------------------------------
// 0 at the centre, 1 at the edge of the shape, for ANY shape. The same number
// drives hits and bullseyes.
static float PolygonMetric(const ShapePoly& poly, float dx, float dy)
{
    float dist = sqrtf(dx * dx + dy * dy);

    if (dist < 0.000001f)
        return 0.0f;

    float ux = dx / dist;
    float uy = dy / dist;

    // Fire a line from the centre through the point and find where it
    // crosses the outline. The point's distance divided by that crossing
    // distance is the metric.
    for (int i = 0; i < poly.count; i++)
    {
        int j = (i + 1) % poly.count;

        float ax = poly.x[i];
        float ay = poly.y[i];
        float ex = poly.x[j] - ax;
        float ey = poly.y[j] - ay;

        float denominator = ux * ey - uy * ex;

        if (fabsf(denominator) < 0.000000001f)
            continue;

        float t = (ax * ey - ay * ex) / denominator;
        float s = (ax * uy - ay * ux) / denominator;

        if (t > 0.0f && s >= -0.0001f && s <= 1.0001f)
            return dist / t;
    }

    return 10.0f;
}

static float ShapeMetric(int shape, float dx, float dy, float r)
{
    if (IsRoundShape(shape))
        return sqrtf(dx * dx + dy * dy) / r;

    return PolygonMetric(shapePolys[shape], dx / r, dy / r);
}

// Intersects the shot with the target's face (not a bounding sphere), so
// corners and edges behave exactly like they look.
bool RayHitsTarget(
    const Ray& ray,
    const Target& target,
    float* distance,
    float* metric
)
{
    if (ray.direction.z > -0.0001f)
        return false;

    float planeZ = target.position.z + 0.2f;
    float along = (planeZ - ray.position.z) / ray.direction.z;

    if (along <= 0.0f)
        return false;

    float dx = ray.position.x + ray.direction.x * along - target.position.x;
    float dy = ray.position.y + ray.direction.y * along - target.position.y;

    float value = ShapeMetric(
        targetShape, dx, dy, target.radius * TargetScale(target)
    );

    if (distance)
        *distance = along;

    if (metric)
        *metric = value;

    return value <= 1.0f;
}

// ---- 3D drawing -----------------------------------------------------------
static void DrawPolygon3D(
    Vector3 center,
    float radius,
    int sides,
    float startAngle,
    Color color
)
{
    float step = 2.0f * PI / (float)sides;

    for (int i = 0; i < sides; i++)
    {
        float a0 = startAngle + i * step;
        float a1 = a0 + step;

        Vector3 p0 = {center.x + cosf(a0) * radius, center.y + sinf(a0) * radius, center.z};
        Vector3 p1 = {center.x + cosf(a1) * radius, center.y + sinf(a1) * radius, center.z};

        // Both windings, so it shows regardless of face culling.
        DrawTriangle3D(center, p0, p1, color);
        DrawTriangle3D(center, p1, p0, color);
    }
}

static void DrawShapeLayer(
    Vector3 center,
    float radius,
    int shape,
    int segments,
    Color color
)
{
    if (IsRoundShape(shape))
    {
        DrawPolygon3D(center, radius, segments, 0.0f, color);
        return;
    }

    const ShapePoly& poly = shapePolys[shape];

    // Every corner is joined to the centre (these outlines are all
    // "star-shaped" so the fan covers them exactly).
    for (int i = 0; i < poly.count; i++)
    {
        int j = (i + 1) % poly.count;

        Vector3 p0 = {center.x + poly.x[i] * radius, center.y + poly.y[i] * radius, center.z};
        Vector3 p1 = {center.x + poly.x[j] * radius, center.y + poly.y[j] * radius, center.z};

        DrawTriangle3D(center, p0, p1, color);
        DrawTriangle3D(center, p1, p0, color);
    }
}

// One target, facing the player. `ring` and `core` can be overridden (flashing).
void DrawTargetShape3D(
    Vector3 p,
    float r,
    int shape,
    const TargetPalette& palette,
    Color ring,
    Color core,
    float alpha,
    int segments
)
{
    auto tint = [alpha](Color c) { return alpha >= 0.999f ? c : Fade(c, alpha); };

    if (shape == SHAPE_ORB)
    {
        // A shaded ball: stacked discs that slide toward the light.
        DrawPolygon3D({p.x, p.y, p.z + 0.10f}, r + 0.08f, segments, 0.0f, tint(palette.outer));
        DrawPolygon3D({p.x, p.y, p.z + 0.14f}, r * 0.98f, segments, 0.0f, tint(MixColor(ring, BLACK, 0.45f)));
        DrawPolygon3D({p.x - r * 0.07f, p.y + r * 0.09f, p.z + 0.18f}, r * 0.86f, segments, 0.0f, tint(ring));
        DrawPolygon3D({p.x - r * 0.16f, p.y + r * 0.20f, p.z + 0.22f}, r * 0.60f, segments, 0.0f, tint(core));
        DrawPolygon3D({p.x - r * 0.27f, p.y + r * 0.30f, p.z + 0.26f}, r * 0.32f, segments, 0.0f, tint(MixColor(core, palette.dot, 0.5f)));
        DrawPolygon3D({p.x - r * 0.34f, p.y + r * 0.38f, p.z + 0.30f}, r * 0.12f, 16, 0.0f, tint(palette.dot));
        return;
    }

    DrawShapeLayer({p.x, p.y, p.z + 0.10f}, r + 0.08f, shape, segments, tint(palette.outer));
    DrawShapeLayer({p.x, p.y, p.z + 0.16f}, r * 0.78f, shape, segments, tint(ring));
    DrawShapeLayer({p.x, p.y, p.z + 0.22f}, r * 0.50f, shape, segments, tint(palette.inner));
    DrawShapeLayer({p.x, p.y, p.z + 0.28f}, r * 0.23f, shape, segments, tint(core));
    DrawPolygon3D({p.x, p.y, p.z + 0.34f}, r * 0.09f, 12, 0.0f, tint(palette.dot));
}

// ---- 2D drawing (menus, previews) ------------------------------------------
static void DrawShapeLayer2D(Vector2 c, float radius, int shape, Color color)
{
    if (IsRoundShape(shape))
    {
        DrawPoly(c, 40, radius, 0.0f, color);
        return;
    }

    const ShapePoly& poly = shapePolys[shape];

    for (int i = 0; i < poly.count; i++)
    {
        int j = (i + 1) % poly.count;

        // Screen y points down, so flip the outline.
        Vector2 p0 = {c.x + poly.x[i] * radius, c.y - poly.y[i] * radius};
        Vector2 p1 = {c.x + poly.x[j] * radius, c.y - poly.y[j] * radius};

        DrawTriangle(c, p0, p1, color);
        DrawTriangle(c, p1, p0, color);
    }
}

void DrawTargetShape2D(
    Vector2 c,
    float r,
    int shape,
    const TargetPalette& palette,
    float alpha
)
{
    auto tint = [alpha](Color col) { return alpha >= 0.999f ? col : Fade(col, alpha); };

    if (shape == SHAPE_ORB)
    {
        DrawPoly(c, 40, r + 2.0f, 0.0f, tint(palette.outer));
        DrawPoly(c, 40, r * 0.98f, 0.0f, tint(MixColor(palette.ring, BLACK, 0.45f)));
        DrawPoly({c.x - r * 0.07f, c.y - r * 0.09f}, 40, r * 0.86f, 0.0f, tint(palette.ring));
        DrawPoly({c.x - r * 0.16f, c.y - r * 0.20f}, 40, r * 0.60f, 0.0f, tint(palette.core));
        DrawPoly({c.x - r * 0.27f, c.y - r * 0.30f}, 40, r * 0.32f, 0.0f, tint(MixColor(palette.core, palette.dot, 0.5f)));
        DrawPoly({c.x - r * 0.34f, c.y - r * 0.38f}, 16, r * 0.12f, 0.0f, tint(palette.dot));
        return;
    }

    DrawShapeLayer2D(c, r + 2.0f, shape, tint(palette.outer));
    DrawShapeLayer2D(c, r * 0.78f, shape, tint(palette.ring));
    DrawShapeLayer2D(c, r * 0.50f, shape, tint(palette.inner));
    DrawShapeLayer2D(c, r * 0.23f, shape, tint(palette.core));
    DrawPoly(c, 16, r * 0.09f, 0.0f, tint(palette.dot));
}


// ============================================================
// TARGETS
// ============================================================

static int CountType(int type, int except)
{
    int count = 0;
    int active = GetActiveTargetCount();

    for (int i = 0; i < active; i++)
    {
        if (i != except && targets[i].type == type)
            count++;
    }

    return count;
}

static int PickTargetType(int index)
{
    if (currentMode == GM_FLICK || currentMode == GM_TRACKING)
        return TT_NORMAL;

    // Give the player a few seconds to settle in first.
    if (sessionElapsed < 6.0f)
        return TT_NORMAL;

    int roll = GetRandomValue(0, 99);

    if (roll < 7 && CountType(TT_GOLD, index) == 0)
        return TT_GOLD;

    int decoyChance = currentMode == GM_SURVIVAL ? 9 : 7;

    if (roll >= 7 && roll < 7 + decoyChance &&
        sessionElapsed > 12.0f &&
        CountType(TT_DECOY, index) == 0)
        return TT_DECOY;

    return TT_NORMAL;
}

static float PickLifetime(int type)
{
    float speed = difficultySpeed[difficulty];

    if (type == TT_GOLD)
        return 3.4f / speed;

    if (type == TT_DECOY)
        return 3.0f;

    if (currentMode == GM_FLICK)
        return std::max(0.9f, 2.4f - hits * 0.02f) / speed;

    if (currentMode == GM_SURVIVAL)
        return std::max(1.8f, 4.5f - SurvivalRamp() * 2.7f) / speed;

    return 0.0f;
}

void ResetTarget(int index)
{
    Vector3 candidate = {0.0f, 0.0f, -18.0f};

    bool flick = currentMode == GM_FLICK;

    float rangeX = flick ? 11.0f : 7.0f;
    float minY = flick ? 0.8f : 1.0f;
    float maxY = flick ? 8.0f : 7.0f;

    int active = GetActiveTargetCount();

    // Try a few times to spawn away from the other targets.
    for (int attempt = 0; attempt < 30; attempt++)
    {
        candidate.x = RandomFloat(-rangeX, rangeX);
        candidate.y = RandomFloat(minY, maxY);

        bool tooClose = false;

        if (flick)
        {
            // Make every flick a real flick.
            float dx = candidate.x - lastFlickSpawn.x;
            float dy = candidate.y - lastFlickSpawn.y;

            tooClose = dx * dx + dy * dy < 7.0f * 7.0f;
        }
        else
        {
            for (int i = 0; i < active; i++)
            {
                if (i == index)
                    continue;

                float dx = candidate.x - targets[i].startPosition.x;
                float dy = candidate.y - targets[i].startPosition.y;

                if (dx * dx + dy * dy < 3.2f * 3.2f)
                {
                    tooClose = true;
                    break;
                }
            }
        }

        if (!tooClose)
            break;
    }

    int type = PickTargetType(index);

    float radius = targetRadius * difficultySize[difficulty];

    if (type == TT_GOLD)
        radius *= 0.8f;
    else if (type == TT_DECOY)
        radius *= 0.9f;

    if (currentMode == GM_SURVIVAL)
        radius *= 1.0f - 0.35f * SurvivalRamp();

    if (currentMode == GM_TRACKING)
        radius *= 1.15f;

    lastFlickSpawn = candidate;

    targets[index].startPosition = candidate;
    targets[index].position = candidate;
    targets[index].phase = RandomFloat(0.0f, 6.28f);
    targets[index].radius = std::max(radius, 0.2f);
    targets[index].age = 0.0f;
    targets[index].type = type;
    targets[index].lifetime = PickLifetime(type);
}

void InitializeTargets()
{
    // Park everything far away so old positions don't block spawning.
    for (int i = 0; i < TARGET_COUNT; i++)
    {
        targets[i].startPosition = {1000.0f, 1000.0f, -18.0f};
        targets[i].position = targets[i].startPosition;
        targets[i].age = 0.0f;
        targets[i].type = TT_NORMAL;
        targets[i].lifetime = 0.0f;
    }

    lastFlickSpawn = {0.0f, 4.0f, -18.0f};

    int active = GetActiveTargetCount();

    for (int i = 0; i < active; i++)
        ResetTarget(i);
}

// A target ran out of time before you shot it.
static void HandleEscape(int index)
{
    Vector3 position = targets[index].position;

    if (targets[index].type == TT_NORMAL)
    {
        escaped++;

        if (streak >= 5)
            SpawnScreenPopup("COMBO LOST", TEXT_GREY, 24.0f, 0.0f);

        streak = 0;

        SpawnWorldPopup(position, "TOO SLOW", Color{255, 150, 60, 255}, 22.0f);
        PlaySfx(SND_ESCAPE);
        AddTime(-2.0f);
    }

    // Gold and decoy targets just fade away with no penalty.
    ResetTarget(index);
}

void UpdateTargets(float deltaTime)
{
    int active = GetActiveTargetCount();

    for (int i = 0; i < active; i++)
        targets[i].age += deltaTime;

    if (currentMode == GM_TRACKING)
    {
        // One target gliding along a smooth, unpredictable path.
        targetTime += deltaTime *
            (0.5f + targetMovementSpeed * 0.12f) *
            difficultySpeed[difficulty];

        Target& t = targets[0];

        t.position.x =
            sinf(targetTime * 1.1f + t.phase) * 6.0f +
            sinf(targetTime * 2.7f) * 1.5f;

        t.position.y =
            4.0f +
            cosf(targetTime * 0.9f + t.phase) * 2.3f +
            sinf(targetTime * 2.1f) * 0.7f;

        t.position.z = -18.0f;
        return;
    }

    bool moving = targetMovementEnabled && currentMode != GM_FLICK;

    if (!moving)
    {
        for (int i = 0; i < active; i++)
            targets[i].position = targets[i].startPosition;
    }
    else
    {
        float ramp = currentMode == GM_SURVIVAL
            ? 1.0f + SurvivalRamp() * 0.8f
            : 1.0f;

        // Accumulated time (instead of GetTime) so pausing doesn't make
        // targets jump when you resume.
        targetTime += deltaTime *
            targetMovementSpeed *
            difficultySpeed[difficulty] *
            ramp;

        for (int i = 0; i < active; i++)
        {
            float phase = targets[i].phase;

            targets[i].position.x =
                targets[i].startPosition.x +
                sinf(targetTime + phase) * 2.5f;

            targets[i].position.y =
                targets[i].startPosition.y +
                cosf(targetTime * 0.8f + phase) * 1.5f;
        }
    }

    for (int i = 0; i < active; i++)
    {
        if (targets[i].lifetime > 0.0f &&
            targets[i].age >= targets[i].lifetime)
            HandleEscape(i);
    }
}

// ============================================================
// GAME MANAGEMENT
// ============================================================

void StartGame()
{
    score = 0;
    hits = 0;
    misses = 0;
    streak = 0;
    bestStreak = 0;
    goldHits = 0;
    bullseyes = 0;
    decoyHits = 0;
    escaped = 0;

    sessionElapsed = 0.0f;
    lastHitTime = 0.0f;
    totalHitInterval = 0.0f;

    hitMarkerTimer = 0.0f;
    missFlashTimer = 0.0f;
    comboPulse = 0.0f;
    worldGlow = 0.0f;
    goFlash = 0.0f;
    timeDeltaTimer = 0.0f;

    trackOnTime = 0.0f;
    trackTotalTime = 0.0f;
    trackStreakTime = 0.0f;
    bestTrackStreakTime = 0.0f;
    trackGrace = 0.0f;
    trackTick = 0.0f;
    trackScoreCarry = 0.0f;
    trackOnNow = false;

    targetTime = 0.0f;

    for (int i = 0; i < GRAPH_BUCKETS; i++)
        activityOverTime[i] = 0.0f;

    newHighScore = false;
    previousBest = 0;
    sessionCounted = false;

    ClearParticles();
    ClearPopups();
    ClearGhosts();

    displayScore = 0.0f;
    scoreBump = 0.0f;

    remainingTime =
        currentMode == GM_SURVIVAL ? SURVIVAL_START : gameDuration;

    cameraYaw = 0.0f;
    cameraPitch = 0.0f;

    // 3-2-1 before every run so you're never thrown in cold.
    countdown = 3.0f;
    lastCountdownNumber = 4;

    InitializeTargets();

    SetGameScreen(GAME);
}

static void UnlockIf(int id, bool condition)
{
    if (!condition || achievements[id])
        return;

    achievements[id] = true;
    achievementsNew[id] = true;
    xpAchieveGain += 100;
}

static bool DailyMet(int index)
{
    int target = dailyTarget[index];

    switch (dailyType[index])
    {
        case 0: return hits >= target;
        case 1: return bestStreak >= target;
        case 2: return hits + misses >= 30 && GetAccuracy() >= (float)target;
        case 3: return score >= target;
        case 4: return goldHits >= target;
        default: return bullseyes >= target;
    }
}

// Works out XP, daily challenges and achievements for the finished run.
static void ProcessSessionEnd()
{
    xpScoreGain = 0;
    xpAccuracyGain = 0;
    xpStreakGain = 0;
    xpBestGain = 0;
    xpDailyGain = 0;
    xpChallengeGain = 0;
    xpAchieveGain = 0;
    sessionXP = 0;

    for (int i = 0; i < ACH_COUNT; i++)
        achievementsNew[i] = false;

    for (int i = 0; i < 3; i++)
        dailyJustDone[i] = false;

    xpBefore = totalXP;
    levelBefore = GetLevelFromXP(totalXP, nullptr, nullptr);
    levelAfter = levelBefore;

    // Ignore runs you bailed out of right away.
    sessionCounted = sessionElapsed >= 10.0f && score > 0;

    if (!sessionCounted)
        return;

    bool timed = TimedSession();
    bool tracking = currentMode == GM_TRACKING;
    int shots = hits + misses;
    float accuracy = GetAccuracy();

    sessionsPlayed++;
    lifetimeHits += hits;
    lifetimeShots += shots;
    lifetimeBestStreak = std::max(lifetimeBestStreak, bestStreak);
    totalPlaySeconds += (int)sessionElapsed;

    // Daily streak: first session of each day pays a bonus.
    RefreshDaily();

    int today = GetToday();

    if (today != lastPlayDay)
    {
        if (today == lastPlayDay + 1)
            dayStreak++;
        else
            dayStreak = 1;

        lastPlayDay = today;
        xpDailyGain = 40 + 15 * std::min(dayStreak, 7);
    }

    xpScoreGain = score / 10;

    if (tracking)
    {
        xpAccuracyGain =
            accuracy >= 80.0f ? 100 : accuracy >= 65.0f ? 60 :
            accuracy >= 50.0f ? 30 : 0;
    }
    else if (shots >= 20)
    {
        xpAccuracyGain =
            accuracy >= 95.0f ? 100 : accuracy >= 85.0f ? 60 :
            accuracy >= 70.0f ? 30 : 0;
    }

    xpStreakGain = std::min(bestStreak * 3, 150);
    xpBestGain = newHighScore ? 100 : 0;

    // Untimed practice runs still pay, at half rate.
    if (!timed)
    {
        xpScoreGain /= 2;
        xpAccuracyGain /= 2;
        xpStreakGain /= 2;
        xpBestGain /= 2;
    }

    if (timed)
    {
        for (int i = 0; i < 3; i++)
        {
            if (!dailyDone[i] && DailyMet(i))
            {
                dailyDone[i] = true;
                dailyJustDone[i] = true;
                xpChallengeGain += 150;
            }
        }
    }

    sessionXP =
        xpScoreGain + xpAccuracyGain + xpStreakGain +
        xpBestGain + xpDailyGain + xpChallengeGain;

    totalXP += sessionXP;

    int levelNow = GetLevelFromXP(totalXP, nullptr, nullptr);

    UnlockIf(0, sessionsPlayed >= 1);
    UnlockIf(10, sessionsPlayed >= 10);
    UnlockIf(11, levelNow >= 10);

    if (timed)
    {
        UnlockIf(1, bestStreak >= 10 && !tracking);
        UnlockIf(2, bestStreak >= 25 && !tracking);
        UnlockIf(3, shots >= 40 && accuracy >= 90.0f && !tracking);
        UnlockIf(4, shots >= 30 && misses == 0 && !tracking);
        UnlockIf(5, hits >= 100);
        UnlockIf(6, goldHits >= 3);
        UnlockIf(7, bullseyes >= 20);
        UnlockIf(8, currentMode == GM_SURVIVAL && sessionElapsed >= 60.0f);
        UnlockIf(9, tracking && accuracy >= 70.0f && sessionElapsed >= 25.0f);
        UnlockIf(12, score >= 15000);
        UnlockIf(13, dailyDone[0] && dailyDone[1] && dailyDone[2]);
    }

    sessionXP += xpAchieveGain;
    totalXP += xpAchieveGain;

    levelAfter = GetLevelFromXP(totalXP, nullptr, nullptr);
}

void FinishGame()
{
    newHighScore = false;
    previousBest = 0;

    // High scores are tracked per mode and per session length.
    if (TimedSession())
    {
        int* best = BestRef();

        previousBest = *best;

        if (score > *best)
        {
            *best = score;
            newHighScore = true;
        }
    }

    ProcessSessionEnd();
    SaveSettings();

    PlaySfx(levelAfter > levelBefore ? SND_LEVEL : SND_END);

    resultsTimer = 0.0f;

    // Stops last-second clicks from hitting buttons on the results screen.
    inputLockTimer = 0.6f;

    SetGameScreen(RESULTS);
}

static void RegisterMiss()
{
    misses++;

    if (streak >= 5)
        SpawnScreenPopup("COMBO LOST", TEXT_GREY, 24.0f, 0.0f);

    streak = 0;

    missFlashTimer = 0.12f;
    PlaySfx(SND_MISS);
    AddTime(-0.4f);
}

static void AnnounceMultiplier(int oldMultiplier)
{
    int multiplier = GetScoreMultiplier();

    if (multiplier <= oldMultiplier)
        return;

    comboPulse = 1.0f;

    SpawnScreenPopup(
        TextFormat("COMBO x%i", multiplier),
        GetComboColor(multiplier),
        36.0f,
        0.0f
    );

    PlaySfx(SND_COMBO);
}

void ShootTarget()
{
    Vector2 center =
    {
        GetScreenWidth() / 2.0f,
        GetScreenHeight() / 2.0f
    };

    // Every click makes a shot sound, hit or miss.
    PlayShotSound();

    Ray ray = GetMouseRay(center, camera);

    int active = GetActiveTargetCount();
    int hitIndex = -1;
    float hitMetric = 1.0f;
    float closest = 1000000.0f;

    // Pick the nearest target along the ray, not just the first in the list.
    for (int i = 0; i < active; i++)
    {
        float distance = 0.0f;
        float metric = 1.0f;

        if (RayHitsTarget(ray, targets[i], &distance, &metric) &&
            distance < closest)
        {
            closest = distance;
            hitIndex = i;
            hitMetric = metric;
        }
    }

    if (hitIndex < 0)
    {
        RegisterMiss();
        return;
    }

    Vector3 position = targets[hitIndex].position;
    int type = targets[hitIndex].type;
    float hitRadius = targets[hitIndex].radius * TargetScale(targets[hitIndex]);

    Vector3 popupPosition = {position.x, position.y + hitRadius + 0.3f, position.z + 0.5f};

    // Blue decoys punish you.
    if (type == TT_DECOY)
    {
        misses++;
        decoyHits++;
        streak = 0;
        score = std::max(0, score - 150);

        missFlashTimer = 0.12f;
        PlaySfx(SND_DECOY);
        AddTime(-2.0f);

        SpawnHitParticles(position, targetPalettes[TT_DECOY].core, 16);
        SpawnGhost(position, hitRadius, TT_DECOY);
        SpawnWorldPopup(popupPosition, "DECOY -150", targetPalettes[TT_DECOY].ring, 26.0f);

        ResetTarget(hitIndex);
        return;
    }

    // Inner 30% of the target's face counts as a bullseye.
    bool bullseye = hitMetric < 0.3f;

    int oldMultiplier = GetScoreMultiplier();

    int basePoints = 100 + (bullseye ? 50 : 0);

    if (type == TT_GOLD)
        basePoints *= 3;

    int points = (int)(
        basePoints * oldMultiplier * difficultyScore[difficulty] + 0.5f
    );

    score += points;
    scoreBump = 1.0f;
    hits++;

    streak++;
    bestStreak = std::max(bestStreak, streak);

    if (bullseye)
        bullseyes++;

    if (type == TT_GOLD)
        goldHits++;

    totalHitInterval += sessionElapsed - lastHitTime;
    lastHitTime = sessionElapsed;

    int bucket = std::min(GRAPH_BUCKETS - 1, (int)(sessionElapsed / 5.0f));
    activityOverTime[bucket] += 1.0f;

    if (currentMode == GM_SURVIVAL)
    {
        float gain = type == TT_GOLD ? 2.5f : (bullseye ? 1.0f : 0.7f);
        AddTime(gain);
    }

    Color accent = type == TT_GOLD
        ? GOLD_TARGET
        : (bullseye ? YELLOW : TEXT_WHITE);

    SpawnHitParticles(
        position,
        type == TT_GOLD ? GOLD_TARGET : targetPalettes[TT_NORMAL].core,
        type == TT_GOLD ? 40 : 22
    );

    SpawnGhost(position, hitRadius, type);

    if (type == TT_GOLD)
        SpawnWorldPopup(popupPosition, TextFormat("GOLD +%i", points), accent, 30.0f);
    else if (bullseye)
        SpawnWorldPopup(popupPosition, TextFormat("BULLSEYE +%i", points), accent, 26.0f);
    else
        SpawnWorldPopup(popupPosition, TextFormat("+%i", points), accent, 22.0f);

    hitMarkerTimer = 0.18f;
    hitMarkerColor = accent;

    if (type == TT_GOLD)
        PlaySfx(SND_GOLD);
    else if (bullseye)
        PlaySfx(SND_BULLSEYE);
    else
        PlayHitSound();

    AnnounceMultiplier(oldMultiplier);

    if (streak == 25 || streak == 50 || streak == 100)
    {
        SpawnScreenPopup(
            TextFormat("%i HIT STREAK!", streak),
            GOLD_TARGET, 28.0f, 46.0f
        );
    }

    ResetTarget(hitIndex);
}

// Tracking mode: hold the mouse button and keep the crosshair on the target.
void UpdateTracking(float deltaTime)
{
    trackTotalTime += deltaTime;

    bool firing = IsMouseButtonDown(MOUSE_BUTTON_LEFT);

    Vector2 center =
    {
        GetScreenWidth() / 2.0f,
        GetScreenHeight() / 2.0f
    };

    Ray ray = GetMouseRay(center, camera);

    bool onTarget = RayHitsTarget(ray, targets[0], nullptr, nullptr);

    trackOnNow = firing && onTarget;

    if (trackOnNow)
    {
        trackOnTime += deltaTime;
        trackStreakTime += deltaTime;
        trackGrace = 0.2f;

        bestTrackStreakTime = std::max(bestTrackStreakTime, trackStreakTime);

        trackScoreCarry +=
            50.0f * GetScoreMultiplier() *
            difficultyScore[difficulty] * deltaTime;

        int whole = (int)trackScoreCarry;

        if (whole > 0)
        {
            score += whole;
            trackScoreCarry -= (float)whole;
        }

        int bucket = std::min(GRAPH_BUCKETS - 1, (int)(sessionElapsed / 5.0f));
        activityOverTime[bucket] += deltaTime;

        trackTick -= deltaTime;

        if (trackTick <= 0.0f)
        {
            PlaySfx(SND_TRACK);
            trackTick = 0.2f;
        }
    }
    else
    {
        // A short grace period so a tiny slip doesn't wipe your combo.
        trackGrace -= deltaTime;

        if (trackGrace <= 0.0f)
        {
            if (streak >= 10)
                SpawnScreenPopup("LOCK LOST", TEXT_GREY, 24.0f, 0.0f);

            trackStreakTime = 0.0f;
        }
    }

    // Combo is built from continuous lock time: +1 multiplier every 1.5s.
    int oldMultiplier = GetScoreMultiplier();

    streak = (int)(trackStreakTime / 0.3f);
    bestStreak = std::max(bestStreak, streak);

    AnnounceMultiplier(oldMultiplier);
}


// ============================================================
// BUTTONS
// ============================================================

bool RedButton(const char* text, Rectangle bounds)
{
    const float size = 19.0f;

    float textWidth = MeasureCustomText(text, size);

    bool hovered = CheckCollisionPointRec(GetMousePosition(), bounds);
    float hover = HoverAnim(UiKey(text, bounds.x, bounds.y), hovered);

    float x = bounds.x + (bounds.width - textWidth) * 0.5f + hover * 3.0f;
    float y = bounds.y + (bounds.height - size) * 0.5f;

    // A faint base line, then a highlight that fills in on hover.
    DrawRectangle((int)bounds.x, (int)(bounds.y + bounds.height - 1.0f), (int)bounds.width, 1, Fade(WHITE, 0.10f));
    DrawRectangleRec(bounds, Fade(RED_MAIN, 0.12f * hover));

    float barHeight = bounds.height * hover;

    DrawRectangle(
        (int)bounds.x,
        (int)(bounds.y + (bounds.height - barHeight) * 0.5f),
        3, (int)barHeight, RED_MAIN
    );

    DrawTextCustom(text, x, y, size, MixColor(TEXT_WHITE, RED_MAIN, hover));

    // Ignore clicks briefly after a session ends so a last-second
    // click can't hit a button on the results screen.
    return hovered && inputLockTimer <= 0.0f &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void DrawSlider(
    const char* label,
    float* value,
    float minimum,
    float maximum,
    Rectangle bounds
)
{
    static float* activeSlider = nullptr;

    DrawTextCustom(
        label,
        bounds.x,
        bounds.y - 27,
        16,
        TEXT_WHITE
    );

    Vector2 mouse = GetMousePosition();

    // Generous click area so the thin bar is easy to grab.
    Rectangle grabArea =
    {
        bounds.x - 8,
        bounds.y - 10,
        bounds.width + 16,
        bounds.height + 20
    };

    if (
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mouse, grabArea)
    )
        activeSlider = value;

    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        activeSlider = nullptr;

    // Once grabbed, keep dragging even if the cursor leaves the bar.
    if (activeSlider == value)
    {
        float position = (mouse.x - bounds.x) / bounds.width;

        position = std::clamp(position, 0.0f, 1.0f);

        *value = minimum + position * (maximum - minimum);
    }

    DrawRectangleRec(
        bounds,
        Color{55, 55, 55, 255}
    );

    float percentage =
        (*value - minimum) / (maximum - minimum);

    percentage = std::clamp(percentage, 0.0f, 1.0f);

    DrawRectangle(
        (int)bounds.x,
        (int)bounds.y,
        (int)(bounds.width * percentage),
        (int)bounds.height,
        RED_MAIN
    );

    DrawCircle(
        (int)(bounds.x + bounds.width * percentage),
        (int)(bounds.y + bounds.height / 2),
        7,
        WHITE
    );
}


// ============================================================
// CROSSHAIR LIBRARY
// ============================================================

// A crosshair is described as a short list of simple shapes. The same list is
// drawn on screen AND drawn into a tiny bitmap at startup, so the game can
// detect (and remove) designs that look the same as one it already has.
enum PrimType
{
    PRIM_LINE,   // a,b -> c,d, width
    PRIM_DOT,    // centre a,b radius c
    PRIM_RING,   // centre a,b radius c, angles d..e, width
    PRIM_RECT,   // centre a,b size c,d
    PRIM_TRI     // points (a,b) (c,d) (e,f)
};

struct Prim
{
    int type;
    float a, b, c, d, e, f, width;
};

struct PrimList
{
    Prim items[80];
    int count;
};

struct CrosshairDef
{
    unsigned char kind;   // 0 = arms, 1 = shape
    unsigned char a, b, c;
};

static CrosshairDef crosshairLibrary[MAX_CROSSHAIRS];
int crosshairCount = 0;

static void AddLine(PrimList& list, float x0, float y0, float x1, float y1, float width)
{
    if (list.count < 80)
        list.items[list.count++] = {PRIM_LINE, x0, y0, x1, y1, 0.0f, 0.0f, width};
}

static void AddDot(PrimList& list, float x, float y, float radius)
{
    if (list.count < 80)
        list.items[list.count++] = {PRIM_DOT, x, y, radius, 0.0f, 0.0f, 0.0f, 0.0f};
}

static void AddRing(PrimList& list, float x, float y, float radius, float width, float a0 = 0.0f, float a1 = 360.0f)
{
    if (list.count < 80)
        list.items[list.count++] = {PRIM_RING, x, y, radius, a0, a1, 0.0f, width};
}

static void AddRect(PrimList& list, float x, float y, float w, float h)
{
    if (list.count < 80)
        list.items[list.count++] = {PRIM_RECT, x, y, w, h, 0.0f, 0.0f, 0.0f};
}

static void AddTri(PrimList& list, float x0, float y0, float x1, float y1, float x2, float y2)
{
    if (list.count < 80)
        list.items[list.count++] = {PRIM_TRI, x0, y0, x1, y1, x2, y2, 0.0f};
}

// A closed outline made of lines.
static void AddPolyOutline(PrimList& list, int sides, float radius, float startDegrees, float width)
{
    for (int i = 0; i < sides; i++)
    {
        float a0 = (startDegrees + i * 360.0f / sides) * PI / 180.0f;
        float a1 = (startDegrees + (i + 1) * 360.0f / sides) * PI / 180.0f;

        AddLine(list, cosf(a0) * radius, sinf(a0) * radius, cosf(a1) * radius, sinf(a1) * radius, width);
    }
}

// ---- "arms" crosshairs: a layout x an arm style x a centre ----------------
static void AddArm(PrimList& list, float dx, float dy, float start, float length, int style, float t)
{
    float nx = -dy;
    float ny = dx;

    auto at = [&](float along, float side, float& x, float& y)
    {
        x = dx * along + nx * side;
        y = dy * along + ny * side;
    };

    float x0, y0, x1, y1;

    switch (style)
    {
        case 0: // LINE
            at(start, 0, x0, y0); at(start + length, 0, x1, y1);
            AddLine(list, x0, y0, x1, y1, t);
            break;

        case 1: // DOUBLE line
        {
            float offset = t * 0.5f + 1.4f;
            float width = std::max(1.0f, t * 0.7f);

            for (int side = -1; side <= 1; side += 2)
            {
                at(start, side * offset, x0, y0); at(start + length, side * offset, x1, y1);
                AddLine(list, x0, y0, x1, y1, width);
            }
            break;
        }

        case 2: // three dots
        {
            float radius = std::max(1.2f, t * 0.6f + 0.4f);

            for (int k = 0; k < 3; k++)
            {
                at(start + length * (0.1f + 0.45f * k), 0, x0, y0);
                AddDot(list, x0, y0, radius);
            }
            break;
        }

        case 3: // line with a T cap
        {
            at(start, 0, x0, y0); at(start + length, 0, x1, y1);
            AddLine(list, x0, y0, x1, y1, t);

            float cap = 2.8f + t;
            float cx0, cy0, cx1, cy1;

            at(start + length, cap, cx0, cy0); at(start + length, -cap, cx1, cy1);
            AddLine(list, cx0, cy0, cx1, cy1, t);
            break;
        }

        case 4: // wedge pointing at the centre
        {
            float half = t * 1.2f + 1.6f;
            float bx0, by0, bx1, by1;

            at(start, 0, x0, y0);
            at(start + length, half, bx0, by0); at(start + length, -half, bx1, by1);
            AddTri(list, x0, y0, bx0, by0, bx1, by1);
            break;
        }

        case 5: // chevron arrow pointing at the centre
        {
            float bx0, by0, bx1, by1;

            at(start, 0, x0, y0);
            at(start + length * 0.6f, length * 0.5f, bx0, by0);
            at(start + length * 0.6f, -length * 0.5f, bx1, by1);
            AddLine(list, x0, y0, bx0, by0, t);
            AddLine(list, x0, y0, bx1, by1, t);
            break;
        }

        case 6: // line ending in a dot
            at(start, 0, x0, y0); at(start + length * 0.75f, 0, x1, y1);
            AddLine(list, x0, y0, x1, y1, t);
            at(start + length * 0.98f, 0, x0, y0);
            AddDot(list, x0, y0, std::max(1.6f, t * 0.9f + 0.6f));
            break;

        default: // 7: TAPER - thick near the centre, thin outside
            at(start, 0, x0, y0); at(start + length * 0.5f, 0, x1, y1);
            AddLine(list, x0, y0, x1, y1, t * 1.9f);
            at(start + length * 0.5f, 0, x0, y0); at(start + length, 0, x1, y1);
            AddLine(list, x0, y0, x1, y1, std::max(1.0f, t * 0.7f));
            break;
    }
}

static void AddCenter(PrimList& list, int center, float scale, float t, float g)
{
    switch (center)
    {
        case 1: AddDot(list, 0, 0, std::max(1.4f, 2.0f * scale)); break;
        case 2: AddRing(list, 0, 0, 3.6f * scale, std::max(1.0f, t * 0.7f)); break;
        case 3: AddRect(list, 0, 0, 4.4f * scale, 4.4f * scale); break;
        case 4:
            AddLine(list, -3.0f * scale, 0, 3.0f * scale, 0, 1.2f);
            AddLine(list, 0, -3.0f * scale, 0, 3.0f * scale, 1.2f);
            break;
        case 5: AddRing(list, 0, 0, std::max(2.5f, g * 0.85f), std::max(1.0f, t * 0.6f)); break;
        default: break;
    }
}

static void BuildArms(const CrosshairDef& def, float scale, float t, float gap, PrimList& list)
{
    float dirs[8][3];
    int n = 0;

    auto add = [&](float x, float y, float lengthScale)
    {
        dirs[n][0] = x;
        dirs[n][1] = y;
        dirs[n][2] = lengthScale;
        n++;
    };

    const float k = 0.70710678f;

    switch (def.a)
    {
        case 0: add(1, 0, 1); add(-1, 0, 1); add(0, -1, 1); add(0, 1, 1); break;      // plus
        case 1: add(1, 0, 1); add(-1, 0, 1); add(0, -1, 1); break;                    // T
        case 2: add(1, 0, 1); add(-1, 0, 1); break;                                   // horizontal
        case 3: add(0, -1, 1); add(0, 1, 1); break;                                   // vertical
        case 4: add(k, k, 1); add(-k, k, 1); add(k, -k, 1); add(-k, -k, 1); break;    // X
        default:                                                                      // star
            add(1, 0, 0.8f); add(-1, 0, 0.8f); add(0, -1, 0.8f); add(0, 1, 0.8f);
            add(k, k, 0.8f); add(-k, k, 0.8f); add(k, -k, 0.8f); add(-k, -k, 0.8f);
            break;
    }

    float length = 8.0f * scale;
    float g = gap * scale;

    for (int i = 0; i < n; i++)
    {
        bool diagonal = dirs[i][0] != 0.0f && dirs[i][1] != 0.0f;
        float start = diagonal ? g * 1.25f : g;

        AddArm(list, dirs[i][0], dirs[i][1], start, length * dirs[i][2], def.b, t);
    }

    AddCenter(list, def.c, scale, t, g);
}

// ---- "shape" crosshairs ----------------------------------------------------
static const int SHAPE_CROSSHAIR_COUNT = 43;

static void BuildShape(int id, float s, float t, float gap, PrimList& L)
{
    float ln = 8.0f * s;
    float g = gap * s;
    float w = std::max(1.2f, t * 0.8f);
    float thin = std::max(1.0f, t * 0.55f);

    switch (id)
    {
        case 0: AddLine(L, -ln, 0, ln, 0, t); AddLine(L, 0, -ln, 0, ln, t); break;
        case 1: AddLine(L, -ln, -g, ln, -g, t); AddLine(L, 0, -g, 0, ln, t); break;
        case 2:
            AddLine(L, -ln, -ln, -g, -g, t); AddLine(L, ln, -ln, g, -g, t);
            AddLine(L, 0, g, 0, ln, t);
            break;
        case 3: AddRing(L, 0, 0, 9.0f * s, w); break;
        case 4: AddDot(L, 0, 0, 3.0f * s); break;
        case 5: AddRing(L, 0, 0, 12.0f * s, w); AddDot(L, 0, 0, 2.0f * s); break;
        case 6: AddRect(L, 0, 0, 4.0f * s, 4.0f * s); break;
        case 7:
            AddRing(L, 0, 0, 5.0f * s, w);
            AddLine(L, -ln, 0, -6.0f * s, 0, t); AddLine(L, 6.0f * s, 0, ln, 0, t);
            break;
        case 8: AddPolyOutline(L, 4, 7.0f * s * 1.4142f, 45.0f, w); break;
        case 9: AddPolyOutline(L, 4, 7.0f * s * 1.4142f, 45.0f, w); AddDot(L, 0, 0, 1.8f * s); break;
        case 10: AddPolyOutline(L, 4, 9.0f * s, 0.0f, w); break;
        case 11: AddPolyOutline(L, 4, 9.0f * s, 0.0f, w); AddDot(L, 0, 0, 1.8f * s); break;
        case 12: AddPolyOutline(L, 3, 9.0f * s, -90.0f, w); break;
        case 13: AddPolyOutline(L, 3, 9.0f * s, 90.0f, w); break;
        case 14: AddTri(L, 0, -6.5f * s, 5.6f * s, 4.0f * s, -5.6f * s, 4.0f * s); break;
        case 15: AddPolyOutline(L, 6, 9.0f * s, 0.0f, w); break;
        case 16: AddPolyOutline(L, 8, 9.0f * s, 22.5f, w); break;
        case 17:
        case 18:
            for (int sx = -1; sx <= 1; sx += 2)
            {
                for (int sy = -1; sy <= 1; sy += 2)
                {
                    float cx = sx * 8.0f * s;
                    float cy = sy * 8.0f * s;

                    AddLine(L, cx, cy, cx - sx * 5.0f * s, cy, w);
                    AddLine(L, cx, cy, cx, cy - sy * 5.0f * s, w);
                }
            }
            if (id == 18) AddDot(L, 0, 0, 1.8f * s);
            break;
        case 19:
            AddRing(L, 0, 0, 6.0f * s, w);
            AddLine(L, 8.5f * s, 0, 14.5f * s, 0, t); AddLine(L, -8.5f * s, 0, -14.5f * s, 0, t);
            AddLine(L, 0, 8.5f * s, 0, 14.5f * s, t); AddLine(L, 0, -8.5f * s, 0, -14.5f * s, t);
            break;
        case 20:
            AddRing(L, 0, 0, 12.0f * s, w);
            AddLine(L, 12.0f * s, 0, 7.0f * s, 0, t); AddLine(L, -12.0f * s, 0, -7.0f * s, 0, t);
            AddLine(L, 0, 12.0f * s, 0, 7.0f * s, t); AddLine(L, 0, -12.0f * s, 0, -7.0f * s, t);
            break;
        case 21:
            AddRing(L, 0, 0, 10.0f * s, w);
            AddLine(L, -10.0f * s, 0, -g, 0, t); AddLine(L, g, 0, 10.0f * s, 0, t);
            AddLine(L, 0, -10.0f * s, 0, -g, t); AddLine(L, 0, g, 0, 10.0f * s, t);
            break;
        case 22: AddRing(L, 0, 0, 5.5f * s, w); AddRing(L, 0, 0, 11.0f * s, w); break;
        case 23:
            for (int k = 0; k < 8; k++)
                AddRing(L, 0, 0, 10.0f * s, w, k * 45.0f + 8.0f, k * 45.0f + 37.0f);
            break;
        case 24:
            for (int k = 0; k < 4; k++)
                AddRing(L, 0, 0, 10.0f * s, w, 45.0f + 90.0f * k - 26.0f, 45.0f + 90.0f * k + 26.0f);
            break;
        case 25:
            AddRing(L, 0, 0, 10.0f * s, w, 150.0f, 210.0f);
            AddRing(L, 0, 0, 10.0f * s, w, -30.0f, 30.0f);
            AddDot(L, 0, 0, 1.8f * s);
            break;
        case 26:
            AddRing(L, 0, 0, 16.0f * s, thin);
            AddLine(L, 16.0f * s, 0, 4.0f * s, 0, thin); AddLine(L, -16.0f * s, 0, -4.0f * s, 0, thin);
            AddLine(L, 0, 16.0f * s, 0, 4.0f * s, thin); AddLine(L, 0, -16.0f * s, 0, -4.0f * s, thin);
            AddDot(L, 0, 0, 1.5f * s);
            break;
        case 27:
        {
            float r = std::max(1.6f, 1.7f * s);

            AddDot(L, 8.0f * s, 0, r); AddDot(L, -8.0f * s, 0, r);
            AddDot(L, 0, 8.0f * s, r); AddDot(L, 0, -8.0f * s, r);
            break;
        }
        case 28:
        {
            float r = std::max(1.6f, 1.7f * s);

            AddDot(L, 6.0f * s, 6.0f * s, r); AddDot(L, -6.0f * s, 6.0f * s, r);
            AddDot(L, 6.0f * s, -6.0f * s, r); AddDot(L, -6.0f * s, -6.0f * s, r);
            break;
        }
        case 29:
            for (int k = 0; k < 8; k++)
            {
                float a = k * PI / 4.0f;
                AddDot(L, cosf(a) * 9.0f * s, sinf(a) * 9.0f * s, std::max(1.2f, 1.4f * s));
            }
            AddDot(L, 0, 0, 2.0f * s);
            break;
        case 30:
            for (int k = 0; k < 6; k++)
            {
                float a = k * PI / 3.0f;
                AddRing(L, cosf(a) * 6.5f * s, sinf(a) * 6.5f * s, 3.0f * s, thin);
            }
            break;
        case 31:
            AddLine(L, -7.0f * s, 4.0f * s, 0, -3.0f * s, t); AddLine(L, 0, -3.0f * s, 7.0f * s, 4.0f * s, t);
            break;
        case 32:
            AddLine(L, -7.0f * s, -4.0f * s, 0, 3.0f * s, t); AddLine(L, 0, 3.0f * s, 7.0f * s, -4.0f * s, t);
            AddDot(L, 0, -5.0f * s, 1.6f * s);
            break;
        case 33: AddLine(L, -ln * 1.4f, 0, ln * 1.4f, 0, t); break;
        case 34: AddLine(L, 0, -ln * 1.4f, 0, ln * 1.4f, t); break;
        case 35:
            AddRing(L, 0, 0, 8.0f * s, w);
            AddLine(L, -4.0f * s, 0, 4.0f * s, 0, thin); AddLine(L, 0, -4.0f * s, 0, 4.0f * s, thin);
            break;
        case 36:
            AddRing(L, 0, 0, 9.0f * s, w);
            AddLine(L, -4.5f * s, -4.5f * s, 4.5f * s, 4.5f * s, thin);
            AddLine(L, -4.5f * s, 4.5f * s, 4.5f * s, -4.5f * s, thin);
            break;
        case 37:
            AddRing(L, 0, 0, 4.0f * s, thin); AddRing(L, 0, 0, 8.0f * s, thin); AddRing(L, 0, 0, 12.0f * s, thin);
            break;
        case 38:
            for (int side = -1; side <= 1; side += 2)
            {
                float x = side * 8.0f * s;

                AddLine(L, x, -6.0f * s, x, 6.0f * s, w);
                AddLine(L, x, -6.0f * s, x - side * 3.0f * s, -6.0f * s, w);
                AddLine(L, x, 6.0f * s, x - side * 3.0f * s, 6.0f * s, w);
            }
            AddDot(L, 0, 0, 1.8f * s);
            break;
        case 39:
            AddPolyOutline(L, 3, 9.0f * s, -90.0f, w); AddDot(L, 0, 1.0f * s, 1.6f * s);
            break;
        case 40:
            AddTri(L, 0, -5.0f * s, 5.0f * s, 0, 0, 5.0f * s);
            AddTri(L, 0, -5.0f * s, 0, 5.0f * s, -5.0f * s, 0);
            break;
        case 41:
            AddRing(L, 0, 0, 11.0f * s, w);
            AddTri(L, 0, -5.0f * s, -2.6f * s, -9.5f * s, 2.6f * s, -9.5f * s);
            AddTri(L, 0, 5.0f * s, -2.6f * s, 9.5f * s, 2.6f * s, 9.5f * s);
            AddTri(L, -5.0f * s, 0, -9.5f * s, -2.6f * s, -9.5f * s, 2.6f * s);
            AddTri(L, 5.0f * s, 0, 9.5f * s, -2.6f * s, 9.5f * s, 2.6f * s);
            break;
        default: // 42
            AddRing(L, 0, 0, 9.0f * s, w, 210.0f, 330.0f);
            AddRing(L, 0, 0, 9.0f * s, w, 30.0f, 150.0f);
            AddDot(L, 0, 0, 1.8f * s);
            break;
    }
}

static void BuildCrosshairPrims(
    const CrosshairDef& def,
    float scale,
    float thickness,
    float gap,
    PrimList& list
)
{
    list.count = 0;

    if (def.kind == 0)
        BuildArms(def, scale, thickness, gap, list);
    else
        BuildShape(def.a, scale, thickness, gap, list);
}

static int CrosshairKeyOf(const CrosshairDef& def)
{
    return def.kind * 1000000 + def.a * 10000 + def.b * 100 + def.c;
}

// ---- duplicate detection ---------------------------------------------------
// Each design is drawn into a 96x96 grid (half-pixel cells). Two designs that
// differ in fewer than DIFFERENT_CELLS cells look the same to a human.
static const int RASTER_SIZE = 96;
static const int RASTER_WORDS = RASTER_SIZE * RASTER_SIZE / 64;
static const int DIFFERENT_CELLS = 60;

struct RasterBits
{
    unsigned long long words[RASTER_WORDS];
};

static bool PrimCovers(const Prim& p, float x, float y)
{
    switch (p.type)
    {
        case PRIM_LINE:
        {
            float ex = p.c - p.a;
            float ey = p.d - p.b;
            float lengthSquared = ex * ex + ey * ey;
            float t = lengthSquared > 0.0f
                ? std::clamp(((x - p.a) * ex + (y - p.b) * ey) / lengthSquared, 0.0f, 1.0f)
                : 0.0f;
            float dx = x - (p.a + ex * t);
            float dy = y - (p.b + ey * t);

            return dx * dx + dy * dy <= p.width * p.width * 0.25f;
        }

        case PRIM_DOT:
        {
            float dx = x - p.a;
            float dy = y - p.b;

            return dx * dx + dy * dy <= p.c * p.c;
        }

        case PRIM_RING:
        {
            float dx = x - p.a;
            float dy = y - p.b;
            float distance = sqrtf(dx * dx + dy * dy);

            if (fabsf(distance - p.c) > p.width * 0.5f)
                return false;

            if (p.e - p.d >= 359.0f)
                return true;

            float angle = atan2f(dy, dx) * 180.0f / PI;
            float relative = fmodf(angle - p.d, 360.0f);

            if (relative < 0.0f)
                relative += 360.0f;

            return relative <= p.e - p.d;
        }

        case PRIM_RECT:
            return fabsf(x - p.a) <= p.c * 0.5f && fabsf(y - p.b) <= p.d * 0.5f;

        default: // PRIM_TRI
        {
            auto side = [](float px, float py, float ax, float ay, float bx, float by)
            {
                return (px - bx) * (ay - by) - (ax - bx) * (py - by);
            };

            float d1 = side(x, y, p.a, p.b, p.c, p.d);
            float d2 = side(x, y, p.c, p.d, p.e, p.f);
            float d3 = side(x, y, p.e, p.f, p.a, p.b);

            bool hasNegative = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
            bool hasPositive = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;

            return !(hasNegative && hasPositive);
        }
    }
}

static void PrimBounds(const Prim& p, float& minX, float& minY, float& maxX, float& maxY)
{
    switch (p.type)
    {
        case PRIM_LINE:
            minX = std::min(p.a, p.c) - p.width; maxX = std::max(p.a, p.c) + p.width;
            minY = std::min(p.b, p.d) - p.width; maxY = std::max(p.b, p.d) + p.width;
            break;

        case PRIM_DOT:
            minX = p.a - p.c - 1.0f; maxX = p.a + p.c + 1.0f;
            minY = p.b - p.c - 1.0f; maxY = p.b + p.c + 1.0f;
            break;

        case PRIM_RING:
        {
            float reach = p.c + p.width + 1.0f;

            minX = p.a - reach; maxX = p.a + reach;
            minY = p.b - reach; maxY = p.b + reach;
            break;
        }

        case PRIM_RECT:
            minX = p.a - p.c; maxX = p.a + p.c;
            minY = p.b - p.d; maxY = p.b + p.d;
            break;

        default:
            minX = std::min(p.a, std::min(p.c, p.e)) - 1.0f; maxX = std::max(p.a, std::max(p.c, p.e)) + 1.0f;
            minY = std::min(p.b, std::min(p.d, p.f)) - 1.0f; maxY = std::max(p.b, std::max(p.d, p.f)) + 1.0f;
            break;
    }
}

static void RasterizePrims(const PrimList& list, RasterBits& bits)
{
    memset(&bits, 0, sizeof(bits));

    const float cell = 0.5f;
    const float half = RASTER_SIZE * 0.5f;

    for (int k = 0; k < list.count; k++)
    {
        const Prim& p = list.items[k];

        float minX, minY, maxX, maxY;
        PrimBounds(p, minX, minY, maxX, maxY);

        int x0 = std::max(0, (int)floorf(minX / cell + half));
        int x1 = std::min(RASTER_SIZE - 1, (int)ceilf(maxX / cell + half));
        int y0 = std::max(0, (int)floorf(minY / cell + half));
        int y1 = std::min(RASTER_SIZE - 1, (int)ceilf(maxY / cell + half));

        for (int y = y0; y <= y1; y++)
        {
            for (int x = x0; x <= x1; x++)
            {
                float px = (x - half + 0.5f) * cell;
                float py = (y - half + 0.5f) * cell;

                if (PrimCovers(p, px, py))
                {
                    int index = y * RASTER_SIZE + x;
                    bits.words[index / 64] |= 1ULL << (index % 64);
                }
            }
        }
    }
}

static int RasterDifference(const RasterBits& a, const RasterBits& b)
{
    int total = 0;

    for (int i = 0; i < RASTER_WORDS; i++)
        total += __builtin_popcountll(a.words[i] ^ b.words[i]);

    return total;
}

static RasterBits libraryRasters[MAX_CROSSHAIRS];

// Adds a design only if it looks different from everything already added.
static bool TryAddCrosshair(const CrosshairDef& def)
{
    if (crosshairCount >= MAX_CROSSHAIRS)
        return false;

    PrimList list;
    BuildCrosshairPrims(def, 1.0f, 2.0f, 5.0f, list);

    RasterBits bits;
    RasterizePrims(list, bits);

    for (int i = 0; i < crosshairCount; i++)
    {
        if (RasterDifference(bits, libraryRasters[i]) < DIFFERENT_CELLS)
            return false;
    }

    crosshairLibrary[crosshairCount] = def;
    libraryRasters[crosshairCount] = bits;
    crosshairCount++;

    return true;
}

// The 12 designs from the old crosshair list, so existing saves still map.
static CrosshairDef LegacyDesign(int type)
{
    static const CrosshairDef table[12] =
    {
        {0, 0, 0, 0},  // plus with gap
        {1, 4, 0, 0},  // dot
        {1, 3, 0, 0},  // ring
        {1, 0, 0, 0},  // full cross
        {0, 4, 0, 0},  // X
        {1, 1, 0, 0},  // T bar
        {1, 5, 0, 0},  // ring + dot
        {0, 2, 0, 1},  // horizontal + dot
        {1, 2, 0, 0},  // Y
        {1, 6, 0, 0},  // filled square
        {0, 1, 0, 0},  // T
        {1, 7, 0, 0}   // ring with side ticks
    };

    return table[std::clamp(type, 0, 11)];
}

void BuildCrosshairLibrary()
{
    crosshairCount = 0;

    // 1. The classics first, so they keep the lowest numbers.
    for (int i = 0; i < 12; i++)
        TryAddCrosshair(LegacyDesign(i));

    // 2. Standalone shapes.
    for (int id = 0; id < SHAPE_CROSSHAIR_COUNT; id++)
        TryAddCrosshair(CrosshairDef{1, (unsigned char)id, 0, 0});

    // 3. Arm designs: every layout x arm style x centre. Look-alikes are
    //    dropped automatically.
    for (int layout = 0; layout < 6; layout++)
        for (int style = 0; style < 8; style++)
            for (int center = 0; center < 6; center++)
                TryAddCrosshair(CrosshairDef{0, (unsigned char)layout, (unsigned char)style, (unsigned char)center});
}

static CrosshairDef DefFromKey(int key)
{
    CrosshairDef def;

    def.kind = (unsigned char)((key / 1000000) % 2);
    def.a = (unsigned char)((key / 10000) % 100);
    def.b = (unsigned char)((key / 100) % 100);
    def.c = (unsigned char)(key % 100);

    return def;
}

// When a saved design was removed as a look-alike, pick the one that looks
// most like it (1-based).
static int FindClosestDesign(const CrosshairDef& def)
{
    PrimList list;
    BuildCrosshairPrims(def, 1.0f, 2.0f, 5.0f, list);

    RasterBits bits;
    RasterizePrims(list, bits);

    int best = 1;
    int bestDifference = 1 << 30;

    for (int i = 0; i < crosshairCount; i++)
    {
        int difference = RasterDifference(bits, libraryRasters[i]);

        if (difference < bestDifference)
        {
            bestDifference = difference;
            best = i + 1;
        }
    }

    return best;
}

// Works out which design is selected from the save file.
void ResolveSelectedCrosshair()
{
    int wantedKey = 0;
    bool haveKey = false;

    if (crosshairKeyLoaded)
    {
        wantedKey = crosshairKey;
        haveKey = true;
    }
    else if (legacyCrosshairStyle > 0)
    {
        wantedKey = CrosshairKeyOf(LegacyDesign((legacyCrosshairStyle - 1) % 12));
        haveKey = true;
    }

    selectedCrosshair = 1;

    if (haveKey && wantedKey > 0)
    {
        bool found = false;

        for (int i = 0; i < crosshairCount && !found; i++)
        {
            if (CrosshairKeyOf(crosshairLibrary[i]) == wantedKey)
            {
                selectedCrosshair = i + 1;
                found = true;
            }
        }

        if (!found)
            selectedCrosshair = FindClosestDesign(DefFromKey(wantedKey));
    }

    if (crosshairKeyLoaded && crosshairKey == -1)
        selectedCrosshair = 0;

    crosshairKey = selectedCrosshair > 0
        ? CrosshairKeyOf(crosshairLibrary[selectedCrosshair - 1])
        : -1;
}

void SelectCrosshair(int index)
{
    selectedCrosshair = std::clamp(index, 0, crosshairCount);

    crosshairKey = selectedCrosshair > 0
        ? CrosshairKeyOf(crosshairLibrary[selectedCrosshair - 1])
        : -1;
}

// ============================================================
// CROSSHAIR DRAWING
// ============================================================

Color GetCrosshairColor()
{
    if (crosshairRainbow)
        return ColorFromHSV(fmodf((float)GetTime() * 90.0f, 360.0f), 0.85f, 1.0f);

    return crosshairColor;
}

// `expand` grows every shape by that many pixels (used for the black outline).
static void DrawPrims(const PrimList& list, float cx, float cy, Color color, float expand)
{
    for (int i = 0; i < list.count; i++)
    {
        const Prim& p = list.items[i];

        switch (p.type)
        {
            case PRIM_LINE:
            {
                float dx = p.c - p.a;
                float dy = p.d - p.b;
                float length = sqrtf(dx * dx + dy * dy);

                if (length < 0.001f)
                {
                    DrawCircleV({cx + p.a, cy + p.b}, p.width * 0.5f + expand, color);
                    break;
                }

                float ux = dx / length;
                float uy = dy / length;

                DrawLineEx(
                    {cx + p.a - ux * expand, cy + p.b - uy * expand},
                    {cx + p.c + ux * expand, cy + p.d + uy * expand},
                    p.width + expand * 2.0f, color
                );
                break;
            }

            case PRIM_DOT:
                DrawCircleV({cx + p.a, cy + p.b}, p.c + expand, color);
                break;

            case PRIM_RING:
            {
                float inner = std::max(0.0f, p.c - p.width * 0.5f - expand);
                float outer = p.c + p.width * 0.5f + expand;
                int segments = std::max(8, (int)((p.e - p.d) / 5.0f));

                DrawRing({cx + p.a, cy + p.b}, inner, outer, p.d, p.e, segments, color);
                break;
            }

            case PRIM_RECT:
                DrawRectangleRec(
                    {cx + p.a - p.c * 0.5f - expand, cy + p.b - p.d * 0.5f - expand,
                     p.c + expand * 2.0f, p.d + expand * 2.0f},
                    color
                );
                break;

            default:
            {
                Vector2 v0 = {cx + p.a, cy + p.b};
                Vector2 v1 = {cx + p.c, cy + p.d};
                Vector2 v2 = {cx + p.e, cy + p.f};

                DrawTriangle(v0, v1, v2, color);
                DrawTriangle(v0, v2, v1, color);

                if (expand > 0.0f)
                {
                    DrawLineEx(v0, v1, expand * 2.0f, color);
                    DrawLineEx(v1, v2, expand * 2.0f, color);
                    DrawLineEx(v2, v0, expand * 2.0f, color);
                }
                break;
            }
        }
    }
}

// Draws design `index` (1-based) with an optional black outline around it.
void DrawCrosshairDesign(
    int index,
    float cx,
    float cy,
    float scale,
    float thickness,
    float gap,
    float outline,
    Color color
)
{
    if (index <= 0 || index > crosshairCount)
        return;

    PrimList list;
    BuildCrosshairPrims(crosshairLibrary[index - 1], scale, thickness, gap, list);

    if (outline > 0.0f)
        DrawPrims(list, cx, cy, Color{0, 0, 0, 255}, outline);

    DrawPrims(list, cx, cy, color, 0.0f);
}

void DrawCrosshair()
{
    float centerX = GetScreenWidth() / 2.0f;
    float centerY = GetScreenHeight() / 2.0f;

    DrawCrosshairDesign(
        selectedCrosshair, centerX, centerY,
        crosshairSize, crosshairThickness, crosshairGap,
        crosshairOutline, GetCrosshairColor()
    );

    // Hit marker: four small ticks that spread out and fade.
    if (hitMarkerTimer > 0.0f)
    {
        float fade = hitMarkerTimer / 0.18f;
        float inner = 7.0f + (1.0f - fade) * 5.0f;
        float outer = inner + 7.0f;

        Color markerColor = Fade(hitMarkerColor, fade);

        DrawLineEx({centerX - inner, centerY - inner},
                   {centerX - outer, centerY - outer}, 2.0f, markerColor);

        DrawLineEx({centerX + inner, centerY - inner},
                   {centerX + outer, centerY - outer}, 2.0f, markerColor);

        DrawLineEx({centerX - inner, centerY + inner},
                   {centerX - outer, centerY + outer}, 2.0f, markerColor);

        DrawLineEx({centerX + inner, centerY + inner},
                   {centerX + outer, centerY + outer}, 2.0f, markerColor);
    }
}


// ============================================================
// CROSSHAIR SCREEN
// ============================================================

static const Color crosshairSwatches[24] =
{
    {255, 255, 255, 255}, {210, 210, 215, 255}, {140, 140, 150, 255}, {0, 0, 0, 255},
    {255, 0, 0, 255},     {255, 90, 0, 255},    {255, 160, 0, 255},   {255, 220, 0, 255},
    {255, 255, 0, 255},   {170, 255, 0, 255},   {80, 255, 0, 255},    {0, 255, 60, 255},
    {0, 255, 160, 255},   {0, 255, 255, 255},   {0, 170, 255, 255},   {0, 90, 255, 255},
    {40, 40, 255, 255},   {130, 60, 255, 255},  {200, 0, 255, 255},   {255, 0, 255, 255},
    {255, 0, 150, 255},   {255, 110, 190, 255}, {160, 100, 50, 255},  {0, 128, 128, 255}
};

static float pickerHue = 0.0f;
static float pickerSat = 0.0f;
static float pickerValue = 1.0f;
static int pickerDrag = 0;            // 0 none, 1 colour square, 2 hue bar
static float crosshairScroll = 0.0f;

static void SyncPickerFromColor()
{
    Vector3 hsv = ColorToHSV(crosshairColor);

    pickerHue = hsv.x;
    pickerSat = hsv.y;
    pickerValue = hsv.z;
}

static void ApplyPickerColor()
{
    crosshairColor = ColorFromHSV(pickerHue, pickerSat, pickerValue);
    crosshairRainbow = false;
}

// A label on the left, the value on the right, and a slider underneath.
static void DrawCrosshairSlider(
    const char* label,
    float* value,
    float minValue,
    float maxValue,
    const char* valueText,
    float x,
    float y,
    float width
)
{
    DrawTextCustom(label, x, y, 14, TEXT_GREY);

    DrawTextCustom(
        valueText,
        x + width - MeasureCustomText(valueText, 14), y, 14, WHITE
    );

    UiSlider(value, minValue, maxValue, {x, y + 26.0f, width, 6.0f});
}

void DrawCrosshairScreen()
{
    DrawBackground();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    Vector2 mouse = GetMousePosition();

    if (screenTime < 0.03f)
    {
        SyncPickerFromColor();
        pickerDrag = 0;
        crosshairScroll = -1.0f;      // flag: jump to the selected design
    }

    float intro = Intro(0.0f, 0.4f);

    DrawTextCustom("CROSSHAIR", 30.0f, 16.0f - (1.0f - intro) * 16.0f, 30, Alpha(RED_GLOW, intro));
    DrawTextCustom("PICK A DESIGN, A COLOUR AND DIAL IT IN", 30.0f, 54.0f, 13, Alpha(TEXT_GREY, intro));

    float panelY = 84.0f;
    float panelHeight = height - panelY - 24.0f;
    float leftWidth = std::min(520.0f, width * 0.46f);
    float rightX = 24.0f + leftWidth + 16.0f;
    float rightWidth = std::min(580.0f, width - rightX - 24.0f);

    Rectangle leftPanel = {24.0f, panelY, leftWidth, panelHeight};
    Rectangle rightPanel = {rightX, panelY, rightWidth, panelHeight};

    DrawRectangleRec(leftPanel, Fade(BLACK, 0.74f * intro));
    DrawRectangle((int)leftPanel.x, (int)leftPanel.y, (int)leftPanel.width, 2, Alpha(RED_MAIN, intro));
    DrawRectangleRec(rightPanel, Fade(BLACK, 0.74f * intro));
    DrawRectangle((int)rightPanel.x, (int)rightPanel.y, (int)rightPanel.width, 2, Alpha(RED_MAIN, intro));

    // ================= LEFT: design grid =================
    DrawTextCustom("DESIGNS", leftPanel.x + 18.0f, panelY + 14.0f, 20, RED_GLOW);

    const char* countText = TextFormat("%i UNIQUE", crosshairCount);

    DrawTextCustom(
        countText,
        leftPanel.x + leftPanel.width - MeasureCustomText(countText, 13) - 18.0f,
        panelY + 20.0f, 13, TEXT_GREY
    );

    Rectangle grid = {leftPanel.x + 16.0f, panelY + 56.0f, leftPanel.width - 32.0f, panelHeight - 72.0f};

    float gap = 8.0f;
    float scrollbarSpace = 12.0f;
    int columns = std::max(3, (int)((grid.width - scrollbarSpace + gap) / 104.0f));
    float cellWidth = (grid.width - scrollbarSpace - gap * (columns - 1)) / columns;
    float cellHeight = std::min(cellWidth * 0.86f, 92.0f);
    int rows = (crosshairCount + columns - 1) / columns;
    float contentHeight = rows * (cellHeight + gap);
    float maxScroll = std::max(0.0f, contentHeight - grid.height);

    if (crosshairScroll < 0.0f)
    {
        // First frame: bring the selected design into view.
        int selectedRow = std::max(0, selectedCrosshair - 1) / columns;

        crosshairScroll = selectedRow * (cellHeight + gap) - grid.height * 0.4f;
    }

    if (CheckCollisionPointRec(mouse, leftPanel))
        crosshairScroll -= GetMouseWheelMove() * 70.0f;

    crosshairScroll = std::clamp(crosshairScroll, 0.0f, maxScroll);

    Color previewColor = GetCrosshairColor();
    float luminance = previewColor.r * 0.3f + previewColor.g * 0.59f + previewColor.b * 0.11f;
    bool darkColor = luminance < 70.0f && crosshairOutline < 0.5f;

    BeginScissorMode((int)grid.x, (int)grid.y, (int)grid.width, (int)grid.height);

    for (int i = 0; i < crosshairCount; i++)
    {
        int row = i / columns;
        int column = i % columns;

        float cellY = grid.y + row * (cellHeight + gap) - crosshairScroll;

        if (cellY + cellHeight < grid.y || cellY > grid.y + grid.height)
            continue;

        Rectangle cell = {grid.x + column * (cellWidth + gap), cellY, cellWidth, cellHeight};

        bool hovered = CheckCollisionPointRec(mouse, grid) && CheckCollisionPointRec(mouse, cell);
        bool selected = selectedCrosshair == i + 1;
        float hover = HoverAnim(UiKey("XH", cell.x, (float)i), hovered);

        // Dark crosshair colours get a light tile so you can see them.
        Color tile = darkColor ? Color{150, 150, 160, 255} : Color{16, 16, 22, 255};

        DrawRectangleRec(cell, MixColor(tile, Color{34, 34, 44, 255}, hover * (darkColor ? 0.0f : 1.0f)));

        DrawRectangleLinesEx(
            cell,
            selected ? 3.0f : (hovered ? 2.0f : 1.0f),
            selected ? RED_MAIN : MixColor(Color{58, 58, 66, 255}, RED_GLOW, hover)
        );

        DrawCrosshairDesign(
            i + 1, cell.x + cell.width * 0.5f, cell.y + cell.height * 0.44f,
            0.9f, 2.0f, 5.0f, crosshairOutline, previewColor
        );

        DrawTextCentered(
            TextFormat("%03i", i + 1),
            cell.x + cell.width * 0.5f, cell.y + cell.height - 18.0f, 11,
            darkColor ? BLACK : (selected ? RED_GLOW : TEXT_GREY)
        );

        if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            SelectCrosshair(i + 1);
    }

    EndScissorMode();

    // Scroll bar.
    if (maxScroll > 0.0f)
    {
        float trackX = grid.x + grid.width - 6.0f;
        float handleHeight = std::max(30.0f, grid.height * grid.height / contentHeight);
        float handleY = grid.y + (grid.height - handleHeight) * (crosshairScroll / maxScroll);

        DrawRectangle((int)trackX, (int)grid.y, 4, (int)grid.height, Color{40, 40, 46, 255});
        DrawRectangle((int)trackX, (int)handleY, 4, (int)handleHeight, RED_MAIN);
    }

    // ================= RIGHT: preview, colour, sliders =================
    float x = rightPanel.x + 18.0f;
    float w = rightPanel.width - 36.0f;
    float y = panelY + 14.0f;

    DrawTextCustom("PREVIEW", x, y, 20, RED_GLOW);

    Rectangle preview = {x, y + 30.0f, w, 120.0f};

    DrawRectangleGradientV((int)preview.x, (int)preview.y, (int)preview.width, (int)preview.height,
        Color{44, 50, 64, 255}, Color{20, 22, 30, 255});

    // A couple of targets so you can judge size and visibility.
    DrawTargetShape2D({preview.x + preview.width * 0.2f, preview.y + 62.0f}, 30.0f, targetShape, targetPalettes[TT_NORMAL], 0.95f);
    DrawTargetShape2D({preview.x + preview.width * 0.82f, preview.y + 46.0f}, 18.0f, targetShape, targetPalettes[TT_NORMAL], 0.95f);
    DrawTargetShape2D({preview.x + preview.width * 0.66f, preview.y + 92.0f}, 12.0f, targetShape, targetPalettes[TT_NORMAL], 0.95f);

    DrawRectangleLinesEx(preview, 1.0f, Color{70, 70, 80, 255});

    Vector2 previewCenter = {preview.x + preview.width * 0.5f, preview.y + preview.height * 0.5f};

    if (selectedCrosshair > 0)
    {
        DrawCrosshairDesign(
            selectedCrosshair, previewCenter.x, previewCenter.y,
            crosshairSize, crosshairThickness, crosshairGap,
            crosshairOutline, GetCrosshairColor()
        );
    }
    else
    {
        DrawTextCentered("CROSSHAIR IS OFF", previewCenter.x, previewCenter.y - 8.0f, 16, TEXT_GREY);
    }

    DrawTextCustom("ACTUAL SIZE", preview.x + 8.0f, preview.y + preview.height - 18.0f, 11, Fade(WHITE, 0.45f));

    // ---- colour ----
    float colourTop = preview.y + preview.height + 16.0f;

    DrawTextCustom("COLOUR", x, colourTop, 20, RED_GLOW);

    Rectangle square = {x, colourTop + 30.0f, 150.0f, 104.0f};
    Color hueColor = ColorFromHSV(pickerHue, 1.0f, 1.0f);

    DrawRectangleGradientH((int)square.x, (int)square.y, (int)square.width, (int)square.height, WHITE, hueColor);
    DrawRectangleGradientV((int)square.x, (int)square.y, (int)square.width, (int)square.height, Fade(BLACK, 0.0f), BLACK);
    DrawRectangleLinesEx(square, 1.0f, Color{90, 90, 100, 255});

    Vector2 marker = {square.x + pickerSat * square.width, square.y + (1.0f - pickerValue) * square.height};

    DrawCircleV(marker, 6.0f, BLACK);
    DrawCircleV(marker, 4.5f, WHITE);
    DrawCircleV(marker, 3.0f, ColorFromHSV(pickerHue, pickerSat, pickerValue));

    Rectangle hueBar = {x, square.y + square.height + 12.0f, w, 16.0f};

    for (int i = 0; i < 48; i++)
    {
        float step = hueBar.width / 48.0f;

        DrawRectangleGradientH(
            (int)(hueBar.x + i * step), (int)hueBar.y, (int)ceilf(step) + 1, (int)hueBar.height,
            ColorFromHSV(i * 360.0f / 48.0f, 1.0f, 1.0f),
            ColorFromHSV((i + 1) * 360.0f / 48.0f, 1.0f, 1.0f)
        );
    }

    float hueX = hueBar.x + pickerHue / 360.0f * hueBar.width;

    DrawRectangleRec({hueX - 3.0f, hueBar.y - 4.0f, 6.0f, hueBar.height + 8.0f}, WHITE);
    DrawRectangleLinesEx({hueX - 3.0f, hueBar.y - 4.0f, 6.0f, hueBar.height + 8.0f}, 1.0f, BLACK);

    // Dragging the square / bar.
    if (inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        if (CheckCollisionPointRec(mouse, square))
            pickerDrag = 1;
        else if (CheckCollisionPointRec(mouse, {hueBar.x - 4.0f, hueBar.y - 6.0f, hueBar.width + 8.0f, hueBar.height + 12.0f}))
            pickerDrag = 2;
    }

    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        pickerDrag = 0;

    if (pickerDrag == 1)
    {
        pickerSat = std::clamp((mouse.x - square.x) / square.width, 0.0f, 1.0f);
        pickerValue = 1.0f - std::clamp((mouse.y - square.y) / square.height, 0.0f, 1.0f);
        ApplyPickerColor();
    }
    else if (pickerDrag == 2)
    {
        pickerHue = std::clamp((mouse.x - hueBar.x) / hueBar.width, 0.0f, 1.0f) * 359.99f;
        ApplyPickerColor();
    }

    // Quick swatches beside the colour square.
    float swatchSize = 24.0f;
    float swatchGap = 6.0f;
    float swatchX = square.x + square.width + 18.0f;
    int swatchColumns = std::max(4, std::min(6, (int)((x + w - swatchX + swatchGap) / (swatchSize + swatchGap))));

    for (int i = 0; i < 24; i++)
    {
        Rectangle swatch =
        {
            swatchX + (i % swatchColumns) * (swatchSize + swatchGap),
            square.y + (i / swatchColumns) * (swatchSize + swatchGap),
            swatchSize, swatchSize
        };

        bool hovered = CheckCollisionPointRec(mouse, swatch);
        float hover = HoverAnim(UiKey("SW", swatch.x, swatch.y), hovered);
        bool chosen = !crosshairRainbow &&
            crosshairColor.r == crosshairSwatches[i].r &&
            crosshairColor.g == crosshairSwatches[i].g &&
            crosshairColor.b == crosshairSwatches[i].b;

        Rectangle drawn = {swatch.x - hover * 2.0f, swatch.y - hover * 2.0f, swatch.width + hover * 4.0f, swatch.height + hover * 4.0f};

        DrawRectangleRec(drawn, crosshairSwatches[i]);
        DrawRectangleLinesEx(drawn, chosen ? 3.0f : 1.0f, chosen ? WHITE : Color{90, 90, 100, 255});

        if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            crosshairColor = crosshairSwatches[i];
            crosshairRainbow = false;
            SyncPickerFromColor();
        }
    }

    // Readout and rainbow switch.
    float readoutY = hueBar.y + hueBar.height + 14.0f;

    DrawTextCustom(
        TextFormat("#%02X%02X%02X     R %i   G %i   B %i",
            crosshairColor.r, crosshairColor.g, crosshairColor.b,
            crosshairColor.r, crosshairColor.g, crosshairColor.b),
        x, readoutY, 13, crosshairRainbow ? TEXT_GREY : WHITE
    );

    Rectangle rainbowRow = {x + w - 150.0f, readoutY - 6.0f, 150.0f, 26.0f};
    bool rainbowHovered = CheckCollisionPointRec(mouse, rainbowRow);

    DrawTextCustom("RAINBOW", rainbowRow.x, readoutY, 13, rainbowHovered ? WHITE : TEXT_GREY);
    UiSwitch(crosshairRainbow, {rainbowRow.x + rainbowRow.width - 46.0f, rainbowRow.y + 1.0f, 46.0f, 24.0f}, 0xC0FFEEu);

    if (rainbowHovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        crosshairRainbow = !crosshairRainbow;

    // ---- sliders ----
    float sliderTop = readoutY + 34.0f;
    float sliderStep = 40.0f;

    DrawCrosshairSlider("SIZE", &crosshairSize, 0.5f, 2.5f,
        TextFormat("%.2fx", crosshairSize), x, sliderTop, w);

    DrawCrosshairSlider("THICKNESS", &crosshairThickness, 1.0f, 6.0f,
        TextFormat("%.1f px", crosshairThickness), x, sliderTop + sliderStep, w);

    DrawCrosshairSlider("GAP", &crosshairGap, 0.0f, 15.0f,
        TextFormat("%.1f", crosshairGap), x, sliderTop + sliderStep * 2.0f, w);

    DrawCrosshairSlider("BLACK OUTLINE", &crosshairOutline, 0.0f, 4.0f,
        crosshairOutline < 0.05f ? "OFF" : TextFormat("%.1f px", crosshairOutline),
        x, sliderTop + sliderStep * 3.0f, w);

    // ---- bottom buttons ----
    float buttonY = panelY + panelHeight - 52.0f;
    float buttonWidth = (w - 12.0f) / 2.0f;

    if (RedButton("BACK", {x, buttonY, buttonWidth, 42.0f}))
    {
        SaveSettings();
        SetGameScreen(SETTINGS);
    }

    if (RedButton(
        selectedCrosshair > 0 ? "TURN CROSSHAIR OFF" : "TURN CROSSHAIR ON",
        {x + buttonWidth + 12.0f, buttonY, buttonWidth, 42.0f}
    ))
        SelectCrosshair(selectedCrosshair > 0 ? 0 : 1);
}


// ============================================================
// GAME WORLD (shooting ranges)
// ============================================================

static float Hash01(float x)
{
    float s = sinf(x * 12.9898f) * 43758.5453f;
    return s - floorf(s);
}

// Stars scattered on a big sphere around the player.
static void DrawStarField(int count, float radius, float time)
{
    for (int i = 0; i < count; i++)
    {
        float theta = Hash01(i * 3.0f + 1.0f) * 2.0f * PI;
        float phi = acosf(1.0f - 2.0f * Hash01(i * 3.0f + 2.0f));
        float size = 0.5f + Hash01(i * 3.0f + 3.0f) * 0.9f;

        float twinkle = 0.55f + 0.45f * sinf(time * (1.0f + Hash01((float)i)) * 2.0f + i);

        DrawCubeV(
            {radius * sinf(phi) * cosf(theta),
             2.0f + radius * cosf(phi),
             radius * sinf(phi) * sinf(theta)},
            {size, size, size},
            Fade(WHITE, twinkle)
        );
    }
}

// ---- indoor halls ----
static void DrawIndoorRange(const Range& range, Color strip, float glow, float time)
{
    DrawCubeV({0.0f, -1.25f, -16.0f}, {34.0f, 0.5f, 46.0f}, range.floor);
    DrawCubeV({-17.0f, 5.0f, -16.0f}, {0.6f, 12.0f, 46.0f}, range.wall);
    DrawCubeV({17.0f, 5.0f, -16.0f}, {0.6f, 12.0f, 46.0f}, range.wall);
    DrawCubeV({0.0f, 11.2f, -16.0f}, {34.0f, 0.5f, 46.0f}, range.ceiling);
    DrawCubeV({0.0f, 5.0f, -39.0f}, {34.0f, 12.0f, 0.7f}, range.back);

    for (int i = 0; range.panels && i < 6; i++)
    {
        float z = -3.0f - i * 6.0f;

        DrawCubeV({-16.62f, 5.0f, z}, {0.12f, 9.8f, 4.8f}, range.panel);
        DrawCubeV({16.62f, 5.0f, z}, {0.12f, 9.8f, 4.8f}, range.panel);
    }

    DrawCubeV({-16.55f, 8.9f, -16.0f}, {0.08f, 0.07f, 43.0f}, strip);
    DrawCubeV({16.55f, 8.9f, -16.0f}, {0.08f, 0.07f, 43.0f}, strip);

    // Extra floor-level strips that only light up on a hot streak.
    if (glow > 0.3f)
    {
        Color low = Fade(strip, glow);

        DrawCubeV({-16.55f, -0.7f, -16.0f}, {0.08f, 0.07f, 43.0f}, low);
        DrawCubeV({16.55f, -0.7f, -16.0f}, {0.08f, 0.07f, 43.0f}, low);
    }

    for (int i = 0; i < 5; i++)
    {
        float z = -4.0f - i * 7.0f;

        DrawCubeV({0.0f, 10.8f, z}, {3.8f, 0.035f, 0.12f}, strip);
    }

    if (range.gridFloor)
    {
        Color grid = Fade(strip, 0.85f);

        for (int i = -4; i <= 4; i++)
            DrawCubeV({i * 4.0f, -0.985f, -16.0f}, {0.06f, 0.02f, 46.0f}, grid);

        for (int i = 0; i < 10; i++)
            DrawCubeV({0.0f, -0.985f, -3.0f - i * 4.0f}, {34.0f, 0.02f, 0.06f}, grid);
    }

    if (range.backDisc)
    {
        // A dim sun on the back wall. Kept dark so it never hides targets.
        Color disc = MixColor(range.back, Color{255, 60, 200, 255}, 0.45f);

        DrawCylinderEx({0.0f, 6.0f, -38.62f}, {0.0f, 6.0f, -38.58f}, 6.5f, 6.5f, 48, disc);

        for (int k = 0; k < 5; k++)
        {
            DrawCubeV(
                {0.0f, 5.0f - k * 0.95f, -38.56f},
                {15.0f, 0.18f + k * 0.08f, 0.04f},
                range.back
            );
        }
    }

    if (range.columns)
    {
        // Glowing data columns along both walls.
        for (int side = 0; side < 2; side++)
        {
            for (int i = 0; i < 10; i++)
            {
                float h = 1.5f + Hash01(i * 1.7f + side * 9.1f) * 7.0f;
                float x = side == 0 ? -16.4f : 16.4f;

                DrawCubeV(
                    {x, -1.0f + h * 0.5f, -2.0f - i * 4.0f},
                    {0.12f, h, 0.3f},
                    Fade(strip, 0.35f + 0.5f * glow)
                );
            }
        }
    }

    if (range.snow)
    {
        for (int i = 0; i < 90; i++)
        {
            float x = (Hash01(i * 4.0f + 1.0f) - 0.5f) * 30.0f;
            float z = -2.0f - Hash01(i * 4.0f + 2.0f) * 34.0f;
            float fall = 0.5f + Hash01(i * 4.0f + 3.0f) * 0.9f;
            float y = 11.0f - fmodf(Hash01(i * 4.0f + 4.0f) * 12.0f + time * fall, 12.0f);

            DrawCubeV(
                {x + sinf(time * 0.7f + i) * 0.3f, y, z},
                {0.07f, 0.07f, 0.07f},
                Fade(WHITE, 0.85f)
            );
        }
    }

    // ---- special scenery for some halls ----
    if (range.feature == FEAT_CRATES)
    {
        // Crates stacked along both walls, steel beams and hanging lights.
        for (int i = 0; i < 16; i++)
        {
            float side = (i % 2 == 0) ? -1.0f : 1.0f;
            float z = -3.0f - (i / 2) * 4.6f;
            float size = 1.8f + Hash01(i * 5.3f) * 1.4f;
            float h = 1.4f + Hash01(i * 3.1f) * 1.8f;
            float x = side * (16.4f - size * 0.5f);

            Color c = MixColor(range.panel, BLACK, 0.15f + 0.3f * Hash01(i * 7.7f));

            DrawCubeV({x, -1.0f + h * 0.5f, z}, {size, h, size}, c);

            if (Hash01(i * 2.9f) > 0.5f)
                DrawCubeV({x, -1.0f + h + 0.5f, z}, {size * 0.8f, 1.0f, size * 0.8f}, MixColor(c, WHITE, 0.08f));
        }

        for (int i = 0; i < 6; i++)
            DrawCubeV({0.0f, 10.4f, -4.0f - i * 6.5f}, {34.0f, 0.5f, 0.7f}, MixColor(range.wall, BLACK, 0.4f));

        for (int i = 0; i < 4; i++)
        {
            for (int side = -1; side <= 1; side += 2)
            {
                float z = -6.0f - i * 9.0f;

                DrawCubeV({side * 7.0f, 10.0f, z}, {0.05f, 1.6f, 0.05f}, BLACK);
                DrawCubeV({side * 7.0f, 9.1f, z}, {1.6f, 0.25f, 1.6f}, strip);
            }
        }
    }
    else if (range.feature == FEAT_LAVA)
    {
        // Glowing lava channels, rock pillars and rising embers.
        Color lava = Fade(strip, 0.55f + 0.4f * glow);

        DrawCubeV({-12.5f, -0.97f, -16.0f}, {3.0f, 0.04f, 44.0f}, lava);
        DrawCubeV({12.5f, -0.97f, -16.0f}, {3.0f, 0.04f, 44.0f}, lava);

        for (int i = 0; i < 8; i++)
        {
            float x = (Hash01(i * 4.7f) - 0.5f) * 16.0f;

            DrawCubeV(
                {x, -0.98f, -5.0f - i * 4.2f},
                {1.5f + Hash01(i * 1.9f) * 3.0f, 0.03f, 0.16f},
                Fade(strip, 0.45f)
            );
        }

        for (int side = 0; side < 2; side++)
        {
            for (int i = 0; i < 10; i++)
            {
                float h = 2.0f + Hash01(i * 2.3f + side * 6.1f) * 8.0f;
                float w = 0.8f + Hash01(i * 3.9f + side) * 1.2f;

                DrawCubeV(
                    {side == 0 ? -15.8f : 15.8f, -1.0f + h * 0.5f, -2.0f - i * 4.0f},
                    {w, h, w}, range.panel
                );
            }
        }

        for (int i = 0; i < 60; i++)
        {
            float x = (Hash01(i * 4.0f + 1.0f) - 0.5f) * 28.0f;
            float z = -2.0f - Hash01(i * 4.0f + 2.0f) * 34.0f;
            float rise = 0.5f + Hash01(i * 4.0f + 3.0f) * 1.0f;
            float y = -1.0f + fmodf(Hash01(i * 4.0f + 4.0f) * 11.0f + time * rise, 11.0f);

            DrawCubeV({x + sinf(time + i) * 0.3f, y, z}, {0.07f, 0.07f, 0.07f}, Fade(MixColor(strip, YELLOW, 0.5f), 0.85f));
        }
    }
    else if (range.feature == FEAT_ARCADE)
    {
        // Checkerboard floor and rainbow neon stripes on the walls.
        for (int ix = 0; ix < 8; ix++)
        {
            for (int iz = 0; iz < 9; iz++)
            {
                if ((ix + iz) % 2 == 0)
                    DrawCubeV({-14.0f + ix * 4.0f, -0.985f, -5.0f - iz * 4.0f}, {4.0f, 0.02f, 4.0f}, Color{46, 34, 84, 255});
            }
        }

        for (int k = 0; k < 6; k++)
        {
            Color c = Fade(ColorFromHSV(k * 60.0f, 0.85f, 1.0f), 0.55f + 0.4f * glow);

            DrawCubeV({-16.5f, 1.5f + k * 1.35f, -16.0f}, {0.1f, 0.22f, 43.0f}, c);
            DrawCubeV({16.5f, 1.5f + k * 1.35f, -16.0f}, {0.1f, 0.22f, 43.0f}, c);
        }
    }
}

// ---- sky used by the outdoor and space ranges ----
static void DrawSkyBackdrop(const Range& range)
{
    const int slabs = 14;

    // Stacked bands fake a gradient. Each band sits a hair behind the one
    // below it, so overlaps never flicker.
    for (int i = 0; i < slabs; i++)
    {
        float f = i / (slabs - 1.0f);
        Color c = MixColor(range.skyHorizon, range.skyTop, powf(f, 0.7f));

        DrawCubeV(
            {0.0f, -1.0f + i * 9.0f + 5.0f, -150.0f - i * 0.3f},
            {700.0f, 10.0f, 0.5f},
            c
        );
    }

    Color mid = MixColor(range.skyHorizon, range.skyTop, 0.5f);

    DrawCubeV({0.0f, 140.0f, -50.0f}, {700.0f, 1.0f, 500.0f}, range.skyTop);
    DrawCubeV({-350.0f, 60.0f, -50.0f}, {1.0f, 200.0f, 500.0f}, mid);
    DrawCubeV({350.0f, 60.0f, -50.0f}, {1.0f, 200.0f, 500.0f}, mid);
    DrawCubeV({0.0f, 60.0f, 250.0f}, {700.0f, 200.0f, 1.0f}, mid);
}

// Scenery that makes each outdoor range its own place.
static void DrawOutdoorFeature(const Range& range, Color strip, float time)
{
    switch (range.feature)
    {
        case FEAT_FOREST:
            for (int i = 0; i < 46; i++)
            {
                float side = (i % 2 == 0) ? -1.0f : 1.0f;
                float x = side * (21.0f + Hash01(i * 4.1f) * 38.0f);
                float z = -4.0f - Hash01(i * 6.7f) * 110.0f;
                float h = 6.0f + Hash01(i * 2.3f) * 8.0f;

                Color leaf = MixColor(range.floor, BLACK, 0.25f + 0.3f * Hash01(i * 9.1f));

                DrawCylinderEx({x, -1.0f, z}, {x, -1.0f + h * 0.35f, z}, 0.5f, 0.4f, 6, range.wall);
                DrawCylinderEx({x, -1.0f + h * 0.25f, z}, {x, -1.0f + h, z}, h * 0.32f, 0.0f, 7, leaf);
                DrawCylinderEx({x, -1.0f + h * 0.55f, z}, {x, -1.0f + h * 1.15f, z}, h * 0.22f, 0.0f, 7, MixColor(leaf, WHITE, 0.06f));
            }
            break;

        case FEAT_SNOWPEAKS:
            for (int i = 0; i < 100; i++)
            {
                float x = (Hash01(i * 4.0f + 1.0f) - 0.5f) * 40.0f;
                float z = -2.0f - Hash01(i * 4.0f + 2.0f) * 40.0f;
                float fall = 0.6f + Hash01(i * 4.0f + 3.0f) * 1.0f;
                float y = 12.0f - fmodf(Hash01(i * 4.0f + 4.0f) * 13.0f + time * fall, 13.0f);

                DrawCubeV({x + sinf(time * 0.7f + i) * 0.4f, y, z}, {0.08f, 0.08f, 0.08f}, Fade(WHITE, 0.9f));
            }
            break;

        case FEAT_CITY:
            DrawStarField(90, 125.0f, time);

            for (int i = 0; i < 28; i++)
            {
                float bw = 6.0f + Hash01(i * 3.7f) * 7.0f;
                float bh = 14.0f + Hash01(i * 5.1f) * 50.0f;
                float x = -190.0f + i * 14.0f + Hash01(i * 1.3f) * 6.0f;
                float z = -118.0f - Hash01(i * 8.3f) * 22.0f;

                Color c = MixColor(range.panel, range.skyHorizon, 0.12f + 0.3f * Hash01(i * 2.1f));

                DrawCubeV({x, -1.0f + bh * 0.5f, z}, {bw, bh, bw}, c);

                int rows = (int)(bh / 3.2f);

                for (int r = 0; r < rows; r++)
                {
                    for (int col = 0; col < 3; col++)
                    {
                        if (Hash01(i * 31.0f + r * 7.0f + col * 3.0f) < 0.55f)
                            continue;

                        Color window = Hash01(i * 11.0f + r) > 0.5f
                            ? Color{255, 220, 150, 255}
                            : MixColor(range.stripBase, WHITE, 0.3f);

                        DrawCubeV(
                            {x - bw * 0.5f + (col + 0.5f) * bw / 3.0f, 1.0f + r * 3.2f, z + bw * 0.5f + 0.05f},
                            {0.9f, 1.2f, 0.05f}, window
                        );
                    }
                }
            }
            break;

        case FEAT_UNDERWATER:
            for (int i = 0; i < 30; i++)
            {
                float side = (i % 2 == 0) ? -1.0f : 1.0f;
                float x = side * (19.0f + Hash01(i * 4.4f) * 16.0f);
                float z = -4.0f - Hash01(i * 6.1f) * 38.0f;
                float h = 1.5f + Hash01(i * 2.7f) * 4.0f;

                Color coral = MixColor(range.panel, Color{255, 110, 150, 255}, Hash01(i * 8.8f) * 0.8f);

                DrawCylinderEx({x, -1.0f, z}, {x, -1.0f + h, z}, 0.9f, 0.1f, 6, coral);
            }

            for (int i = 0; i < 70; i++)
            {
                float x = (Hash01(i * 4.0f + 1.0f) - 0.5f) * 30.0f;
                float z = -2.0f - Hash01(i * 4.0f + 2.0f) * 36.0f;
                float rise = 0.5f + Hash01(i * 4.0f + 3.0f);
                float y = -1.0f + fmodf(Hash01(i * 4.0f + 4.0f) * 12.0f + time * rise, 12.0f);

                DrawCubeV({x + sinf(time * 1.3f + i) * 0.25f, y, z}, {0.1f, 0.1f, 0.1f}, Fade(WHITE, 0.55f));
            }
            break;

        case FEAT_CANYON:
            // Stepped rock walls that lean back as they climb.
            for (int side = -1; side <= 1; side += 2)
            {
                for (int k = 0; k < 5; k++)
                {
                    Color c = MixColor(range.wall, range.panel, k / 4.0f * 0.7f);

                    DrawCubeV(
                        {side * (29.0f + k * 3.0f), -1.0f + k * 5.0f + 2.5f, -30.0f},
                        {10.0f, 5.0f, 100.0f}, c
                    );
                }
            }

            for (int i = 0; i < 8; i++)
            {
                float h = 20.0f + Hash01(i * 3.3f) * 30.0f;

                DrawCubeV(
                    {-160.0f + i * 45.0f + Hash01(i * 1.1f) * 10.0f, -1.0f + h * 0.5f, -112.0f},
                    {22.0f, h, 14.0f}, MixColor(range.panel, range.skyHorizon, 0.3f)
                );
            }
            break;

        default:
            break;
    }

    (void)strip;
}

// ---- outdoor ranges ----
static void DrawOutdoorRange(const Range& range, Color strip, float time)
{
    DrawSkyBackdrop(range);

    // Ground, earth berms and the lane you shoot down.
    DrawCubeV({0.0f, -1.25f, -50.0f}, {700.0f, 0.5f, 500.0f}, range.floor);
    DrawCubeV({-17.5f, 0.3f, -16.0f}, {3.0f, 2.6f, 46.0f}, range.wall);
    DrawCubeV({17.5f, 0.3f, -16.0f}, {3.0f, 2.6f, 46.0f}, range.wall);

    DrawCubeV(
        {0.0f, -0.995f, -16.0f}, {14.0f, 0.01f, 46.0f},
        MixColor(range.floor, BLACK, 0.12f)
    );

    DrawCubeV({-5.0f, -0.985f, -20.0f}, {0.12f, 0.02f, 38.0f}, strip);
    DrawCubeV({5.0f, -0.985f, -20.0f}, {0.12f, 0.02f, 38.0f}, strip);

    for (int k = 0; k < 5; k++)
        DrawCubeV({0.0f, -0.985f, -5.0f - k * 8.0f}, {10.0f, 0.02f, 0.12f}, strip);

    // Distant mountains (low-poly cones). The city has a skyline instead.
    for (int i = 0; range.feature != FEAT_CITY && i < 10; i++)
    {
        float h = 16.0f + Hash01(i * 7.1f) * 34.0f;
        float x = -170.0f + i * 38.0f + Hash01(i * 3.3f) * 12.0f;
        float z = -110.0f - Hash01(i * 5.9f) * 20.0f;

        Color m = MixColor(range.panel, range.skyHorizon, 0.18f + 0.25f * Hash01(i * 2.2f));

        DrawCylinderEx({x, -1.0f, z}, {x, -1.0f + h, z}, h * 1.15f, 0.0f, 5, m);
    }

    // The sun: high and bright by day, low and orange at dusk.
    if (range.feature == FEAT_CITY)
    {
        DrawSphere({-60.0f, 62.0f, -150.0f}, 9.0f, Color{235, 238, 255, 255});   // the moon
    }
    else if (range.feature != FEAT_UNDERWATER)
    {
        if (range.clouds)
            DrawSphere({50.0f, 75.0f, -140.0f}, 8.0f, range.stripPeak);
        else
            DrawSphere({30.0f, 22.0f, -138.0f}, 12.0f, range.stripPeak);
    }

    DrawOutdoorFeature(range, strip, time);

    if (range.clouds)
    {
        Color cloud = Color{255, 255, 255, 255};

        for (int i = 0; i < 8; i++)
        {
            float x = fmodf(i * 55.0f + time * 1.5f, 440.0f) - 220.0f;
            float y = 48.0f + Hash01(i * 9.7f) * 30.0f;
            float z = -125.0f - Hash01(i * 1.9f) * 15.0f;

            DrawCubeV({x, y, z}, {30.0f, 3.5f, 10.0f}, cloud);
            DrawCubeV({x + 8.0f, y + 2.5f, z}, {18.0f, 3.0f, 9.0f}, cloud);
            DrawCubeV({x - 9.0f, y + 1.5f, z}, {14.0f, 2.5f, 8.0f}, cloud);
        }
    }
}

// ---- space platform ----
static void DrawSpaceRange(const Range& range, Color strip, float time)
{
    DrawSkyBackdrop(range);

    DrawStarField(160, 120.0f, time);

    // Ringed planet, shaded with stacked offset spheres.
    Vector3 planet = {-75.0f, 38.0f, -130.0f};

    DrawSphere(planet, 30.0f, MixColor(range.panel, BLACK, 0.35f));
    DrawSphere({planet.x - 5.0f, planet.y + 5.0f, planet.z + 4.0f}, 26.0f, range.panel);
    DrawSphere({planet.x - 10.0f, planet.y + 10.0f, planet.z + 8.0f}, 17.0f, MixColor(range.panel, WHITE, 0.25f));

    for (int i = 0; i < 6; i++)
        DrawCircle3D(planet, 40.0f + i * 2.2f, {1.0f, 0.0f, 0.0f}, 72.0f, Fade(range.stripPeak, 0.8f - i * 0.1f));

    // The floating platform.
    DrawCubeV({0.0f, -1.25f, -16.0f}, {34.0f, 0.5f, 46.0f}, range.floor);

    DrawCubeV({-16.9f, -0.98f, -16.0f}, {0.2f, 0.06f, 46.0f}, strip);
    DrawCubeV({16.9f, -0.98f, -16.0f}, {0.2f, 0.06f, 46.0f}, strip);
    DrawCubeV({0.0f, -0.98f, -38.9f}, {34.0f, 0.06f, 0.2f}, strip);
    DrawCubeV({0.0f, -0.985f, -16.0f}, {0.1f, 0.02f, 46.0f}, Fade(strip, 0.5f));

    const float pylonZ[4] = {-3.0f, -15.0f, -27.0f, -38.0f};

    for (int i = 0; i < 4; i++)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            DrawCubeV({side * 16.6f, 0.4f, pylonZ[i]}, {0.35f, 2.8f, 0.35f}, range.wall);
            DrawSphere({side * 16.6f, 2.0f, pylonZ[i]}, 0.28f, strip);
        }
    }
}

void DrawEnvironment(const Range& range, float glow, float time)
{
    Color strip = MixColor(range.stripBase, range.stripPeak, glow);

    if (range.style == 1)
        DrawOutdoorRange(range, strip, time);
    else if (range.style == 2)
        DrawSpaceRange(range, strip, time);
    else
        DrawIndoorRange(range, strip, glow, time);
}

// ---- targets ----
static int ShapeSegments()
{
    const int segmentOptions[] = {16, 24, 36, 48};

    return segmentOptions[graphicsQuality];
}

static void DrawTargets3D()
{
    int active = GetActiveTargetCount();
    int segments = ShapeSegments();

    // Targets stay hidden during the 3-2-1 and pop in on GO.
    if (countdown <= 0.0f)
    {
        for (int i = 0; i < active; i++)
        {
            const Target& target = targets[i];
            const TargetPalette& palette = targetPalettes[target.type];

            Vector3 p = target.position;

            // Targets pop in when they spawn.
            float t = std::min(1.0f, target.age / 0.15f);
            float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);

            float r = target.radius * TargetScale(target) * (0.25f + 0.75f * eased);

            Color ring = palette.ring;
            Color core = palette.core;

            // Flash white when about to escape.
            if (target.lifetime > 0.0f && target.lifetime - target.age < 0.7f)
            {
                float flash = 0.5f + 0.5f * sinf(target.age * 24.0f);

                ring = MixColor(ring, WHITE, flash * 0.7f);
                core = MixColor(core, WHITE, flash * 0.7f);
            }

            // Tracking mode: turns green while you're locked on.
            if (currentMode == GM_TRACKING && trackOnNow)
            {
                ring = Color{90, 255, 130, 255};
                core = Color{210, 255, 220, 255};
            }

            DrawTargetShape3D(p, r, targetShape, palette, ring, core, 1.0f, segments);

            // Expanding ring when a target appears.
            if (target.age < 0.35f)
            {
                float fraction = 1.0f - target.age / 0.35f;

                DrawCircle3D(
                    {p.x, p.y, p.z + 0.42f},
                    target.radius * (1.0f + fraction),
                    {1.0f, 0.0f, 0.0f},
                    0.0f,
                    Fade(ring, fraction)
                );
            }
        }
    }

    // Broken targets swell and fade away.
    for (int i = 0; i < MAX_GHOSTS; i++)
    {
        const HitGhost& ghost = ghosts[i];

        if (ghost.age >= 0.3f)
            continue;

        float progress = ghost.age / 0.3f;
        const TargetPalette& palette = targetPalettes[ghost.type];

        DrawTargetShape3D(
            {ghost.position.x, ghost.position.y, ghost.position.z + 0.45f},
            ghost.radius * (1.0f + progress * 0.55f),
            targetShape, palette, palette.ring, palette.core,
            (1.0f - progress) * 0.8f, segments
        );
    }
}

void DrawWorld()
{
    BeginMode3D(camera);

    DrawEnvironment(ranges[currentRange], worldGlow, (float)GetTime());
    DrawTargets3D();
    DrawParticles();

    EndMode3D();
}

// ---- live preview used by the Customize screen ----
void DrawRangePreview(int rangeIndex, bool showTypes)
{
    float time = (float)GetTime();

    // A slow look-around so you can judge the range.
    float yaw = sinf(time * 0.35f) * 0.22f;

    Camera3D preview = {};
    preview.position = {0.0f, 2.0f, 0.0f};
    preview.target = {sinf(yaw) * 20.0f, 2.3f, -cosf(yaw) * 20.0f};
    preview.up = {0.0f, 1.0f, 0.0f};
    preview.fovy = 75.0f;
    preview.projection = CAMERA_PERSPECTIVE;

    ClearBackground(BLACK);

    BeginMode3D(preview);

    DrawEnvironment(ranges[rangeIndex], 0.25f + 0.2f * sinf(time * 1.2f), time);

    int segments = ShapeSegments();

    if (showTypes)
    {
        // Normal, gold and decoy side by side.
        for (int i = 0; i < 3; i++)
        {
            const TargetPalette& palette = targetPalettes[i];

            Vector3 p = {-4.6f + i * 4.6f, 3.4f + sinf(time * 1.3f + i) * 0.3f, -18.0f};

            DrawTargetShape3D(p, 1.25f, targetShape, palette, palette.ring, palette.core, 1.0f, segments);
        }
    }
    else
    {
        const float xs[5] = {-9.0f, -4.5f, 0.0f, 4.5f, 9.0f};
        const float ys[5] = {2.2f, 4.6f, 3.2f, 5.0f, 2.6f};

        for (int i = 0; i < 5; i++)
        {
            const TargetPalette& palette = targetPalettes[TT_NORMAL];

            Vector3 p = {xs[i], ys[i] + sinf(time * 1.3f + i) * 0.3f, -18.0f};

            DrawTargetShape3D(p, 0.85f, targetShape, palette, palette.ring, palette.core, 1.0f, segments);
        }
    }

    EndMode3D();
}


// ============================================================
// HUD
// ============================================================

void DrawPopups()
{
    Vector3 forward =
    {
        camera.target.x - camera.position.x,
        camera.target.y - camera.position.y,
        camera.target.z - camera.position.z
    };

    for (int i = 0; i < MAX_POPUPS; i++)
    {
        const Popup& popup = popups[i];

        if (popup.life <= 0.0f)
            continue;

        float progress = 1.0f - popup.life / popup.maxLife;

        Vector2 screen;

        if (popup.screenSpace)
        {
            screen = {popup.position.x, popup.position.y - progress * 40.0f};
        }
        else
        {
            Vector3 toPopup =
            {
                popup.position.x - camera.position.x,
                popup.position.y - camera.position.y,
                popup.position.z - camera.position.z
            };

            // Skip anything behind the camera.
            if (forward.x * toPopup.x +
                forward.y * toPopup.y +
                forward.z * toPopup.z <= 0.0f)
                continue;

            screen = GetWorldToScreen(popup.position, camera);
            screen.y -= progress * 45.0f;
        }

        float alpha = progress > 0.6f ? (1.0f - progress) / 0.4f : 1.0f;

        // Quick pop-in.
        float scale = progress < 0.12f ? 0.6f + progress / 0.12f * 0.4f : 1.0f;
        float size = popup.size * scale;

        DrawTextCentered(
            popup.text,
            screen.x + 2.0f,
            screen.y - size / 2.0f + 2.0f,
            size,
            Fade(BLACK, alpha * 0.8f)
        );

        DrawTextCentered(
            popup.text,
            screen.x,
            screen.y - size / 2.0f,
            size,
            Fade(popup.color, alpha)
        );
    }
}

void DrawEdgeGlow()
{
    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();

    // Red light creeps in from the sides as your combo builds.
    float alpha = worldGlow * 0.30f;

    if (alpha > 0.01f)
    {
        float width = w * 0.12f;
        Color strong = Fade(RED_MAIN, alpha);
        Color none = Fade(RED_MAIN, 0.0f);

        DrawRectangleGradientH(0, 0, (int)width, (int)h, strong, none);
        DrawRectangleGradientH((int)(w - width), 0, (int)width, (int)h, none, strong);
    }

    // Pulsing border in the last 5 seconds.
    if (TimedSession() && remainingTime <= 5.0f && remainingTime > 0.0f &&
        countdown <= 0.0f)
    {
        float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 10.0f);

        DrawRectangleLinesEx(
            {0.0f, 0.0f, w, h},
            6.0f,
            Fade(RED_MAIN, 0.35f * pulse)
        );
    }
}

void DrawCountdown()
{
    float cx = GetScreenWidth() / 2.0f;
    float cy = GetScreenHeight() * 0.22f;

    if (countdown > 0.0f)
    {
        int number = (int)ceilf(countdown);
        float progress = (float)number - countdown;

        DrawTextCentered(
            TextFormat("%i", number),
            cx, cy,
            140.0f - 40.0f * progress,
            Fade(WHITE, 1.0f - 0.6f * progress)
        );

        DrawTextCentered(modeNames[currentMode], cx, cy + 160.0f, 34, RED_GLOW);
        DrawTextCentered(modeHints[currentMode], cx, cy + 205.0f, 16, TEXT_GREY);

        DrawTextCentered(
            TextFormat("DIFFICULTY: %s", difficultyNames[difficulty]),
            cx, cy + 232.0f, 14, TEXT_GREY
        );

        DrawTextCentered(
            TextFormat("RANGE: %s", ranges[currentRange].name),
            cx, cy + 254.0f, 14, TEXT_GREY
        );
    }
    else if (goFlash > 0.0f)
    {
        float fraction = goFlash / 0.7f;

        DrawTextCentered(
            "GO!",
            cx, cy,
            120.0f + (1.0f - fraction) * 40.0f,
            Fade(RED_GLOW, fraction)
        );
    }
}

void DrawHUD()
{
    int width = GetScreenWidth();
    int multiplier = GetScoreMultiplier();
    bool tracking = currentMode == GM_TRACKING;
    bool timed = TimedSession();

    // ---- left panel: score, accuracy, combo ----
    DrawRectangle(15, 15, 270, 170, Fade(BLACK, 0.65f));
    DrawRectangle(15, 15, 3, 170, RED_MAIN);

    // Score counts up smoothly and pulses when you hit.
    float scoreSize = 26.0f * (1.0f + 0.22f * scoreBump);

    DrawTextCustom(
        TextFormat("SCORE  %i", (int)(displayScore + 0.5f)),
        30, 24.0f - (scoreSize - 26.0f) * 0.4f, scoreSize,
        MixColor(WHITE, GOLD_TARGET, scoreBump * 0.7f)
    );

    if (!tracking)
    {
        DrawTextCustom(TextFormat("HITS: %i", hits), 30, 62, 18, GREEN);
        DrawTextCustom(TextFormat("MISSES: %i", misses), 140, 62, 18, RED_MAIN);

        DrawTextCustom(
            TextFormat("ACCURACY: %.1f%%", GetAccuracy()),
            30, 90, 18, WHITE
        );

        DrawTextCustom(
            TextFormat("STREAK: %i", streak),
            30, 118, 18, multiplier > 1 ? RED_GLOW : TEXT_GREY
        );
    }
    else
    {
        DrawTextCustom(
            TextFormat("ON TARGET: %.0f%%", GetAccuracy()),
            30, 62, 18, trackOnNow ? GREEN : WHITE
        );

        DrawTextCustom(
            TextFormat("LOCK TIME: %.1fs", trackStreakTime),
            30, 90, 18, WHITE
        );

        DrawTextCustom(
            TextFormat("BEST LOCK: %.1fs", bestTrackStreakTime),
            30, 118, 18, TEXT_GREY
        );
    }

    // Multiplier and a bar showing progress to the next level of it.
    DrawTextCustom(
        TextFormat("x%i", multiplier),
        200, 112, 28, GetComboColor(multiplier)
    );

    float comboFill = multiplier >= 8 ? 1.0f : (streak % 5) / 5.0f;

    DrawRectangle(30, 154, 240, 8, Color{55, 55, 55, 255});
    DrawRectangle(30, 154, (int)(240.0f * comboFill), 8, GetComboColor(multiplier));

    // ---- right panel: clock ----
    int panelX = width - 205;

    if (timed)
    {
        bool low = remainingTime <= 5.0f && countdown <= 0.0f;
        float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 10.0f);

        Color timeColor = low ? MixColor(WHITE, RED_MAIN, pulse) : WHITE;

        float capacity =
            currentMode == GM_SURVIVAL ? SURVIVAL_CAP : gameDuration;

        DrawRectangle(panelX, 15, 190, 78, Fade(BLACK, 0.65f));

        DrawTextCustom(
            currentMode == GM_SURVIVAL ? "SURVIVE" : "TIME",
            (float)(panelX + 15), 22, 14, TEXT_GREY
        );

        DrawTextCustom(
            TextFormat("%.1f", std::max(remainingTime, 0.0f)),
            (float)(panelX + 15), 38, 28, timeColor
        );

        float fraction = std::clamp(remainingTime / capacity, 0.0f, 1.0f);

        DrawRectangle(panelX + 15, 76, 160, 6, Color{55, 55, 55, 255});

        DrawRectangle(
            panelX + 15, 76,
            (int)(160.0f * fraction), 6,
            fraction < 0.2f ? RED_MAIN : RED_GLOW
        );

        if (currentMode == GM_SURVIVAL)
        {
            DrawTextCustom(
                TextFormat("%.0fs", sessionElapsed),
                (float)(panelX + 125), 26, 18, TEXT_GREY
            );
        }

        // "+0.7s" / "-2.0s" flash under the clock.
        if (timeDeltaTimer > 0.0f)
        {
            Color deltaColor = timeDeltaValue >= 0.0f ? GREEN : RED_MAIN;

            DrawTextCustom(
                TextFormat("%+.1fs", timeDeltaValue),
                (float)(panelX + 15), 98, 22,
                Fade(deltaColor, std::min(1.0f, timeDeltaTimer / 0.4f))
            );
        }
    }
    else
    {
        DrawRectangle(panelX, 15, 190, 56, Fade(BLACK, 0.65f));
        DrawTextCustom("PRACTICE", (float)(panelX + 15), 22, 14, TEXT_GREY);

        DrawTextCustom(
            TextFormat("%.0fs", sessionElapsed),
            (float)(panelX + 15), 38, 24, WHITE
        );
    }

    // ---- top centre: mode + the score you're chasing ----
    float cx = width / 2.0f;

    DrawTextCentered(
        TextFormat("%s  -  %s", modeNames[currentMode], difficultyNames[difficulty]),
        cx, 14, 14, TEXT_GREY
    );

    if (timed)
    {
        int best = *BestRef();

        if (best > 0)
        {
            if (score > best)
            {
                float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 8.0f);

                DrawTextCentered(
                    "NEW BEST!", cx, 34, 22,
                    MixColor(YELLOW, WHITE, pulse)
                );
            }
            else
            {
                DrawTextCentered(
                    TextFormat("BEST  %i", best),
                    cx, 34, 20, TEXT_GREY
                );
            }
        }
    }

    // ---- multiplier below the crosshair ----
    if (multiplier > 1 && countdown <= 0.0f)
    {
        DrawTextCentered(
            TextFormat("x%i", multiplier),
            width / 2.0f,
            GetScreenHeight() / 2.0f + 48.0f,
            24.0f + comboPulse * 16.0f,
            GetComboColor(multiplier)
        );
    }

    DrawTextCustom(
        TextFormat("FPS: %i", GetFPS()),
        (float)(width - 100),
        (float)(GetScreenHeight() - 35),
        18,
        RED_GLOW
    );
}


// ============================================================
// MAIN MENU
// ============================================================

static int DailiesCompleted()
{
    int count = 0;

    for (int i = 0; i < 3; i++)
        count += dailyDone[i] ? 1 : 0;

    return count;
}

// ---- attract mode ----------------------------------------------------------
// A ghost crosshair "plays" in the background: it glides to a floating target,
// shoots it, and moves on. Uses your own target shape and colour.
struct MenuTarget
{
    float x, y, radius, phase, age, respawn;
    bool alive;
};

struct MenuBurst
{
    Vector2 position;
    float radius;
    float age;
};

static MenuTarget menuTargets[6];
static MenuBurst menuBursts[8];
static Vector2 ghostPosition = {0.0f, 0.0f};
static int ghostAim = -1;
static float ghostWait = 1.0f;
static float ghostFlash = 0.0f;
static bool attractReady = false;

static void RespawnMenuTarget(MenuTarget& target, float width, float height)
{
    float scale = std::max(0.8f, height / 720.0f);

    target.x = RandomFloat(0.05f, 0.95f) * width;
    target.y = RandomFloat(0.18f, 0.88f) * height;
    target.radius = RandomFloat(26.0f, 46.0f) * scale;
    target.phase = RandomFloat(0.0f, 6.28f);
    target.age = 0.0f;
    target.respawn = 0.0f;
    target.alive = true;
}

static void DrawAttractMode(float width, float height, float deltaTime)
{
    if (!attractReady)
    {
        for (int i = 0; i < 6; i++)
        {
            RespawnMenuTarget(menuTargets[i], width, height);
            menuTargets[i].age = -0.15f * i;   // pop in one after another
        }

        for (int i = 0; i < 8; i++)
            menuBursts[i].age = 99.0f;

        ghostPosition = {width * 0.5f, height * 0.5f};
        attractReady = true;
    }

    float time = (float)GetTime();
    const TargetPalette& palette = targetPalettes[TT_NORMAL];

    for (int i = 0; i < 6; i++)
    {
        MenuTarget& target = menuTargets[i];

        if (!target.alive)
        {
            target.respawn -= deltaTime;

            if (target.respawn <= 0.0f)
                RespawnMenuTarget(target, width, height);

            continue;
        }

        target.age += deltaTime;

        if (target.age <= 0.0f)
            continue;

        Vector2 center = {target.x, target.y + sinf(time * 0.9f + target.phase) * 7.0f};
        float pop = EaseOutBack(target.age / 0.4f);

        DrawTargetShape2D(center, target.radius * pop, targetShape, palette, 0.5f);
    }

    // Choose something to shoot at.
    if (ghostAim < 0 || !menuTargets[ghostAim].alive)
    {
        ghostAim = -1;

        int start = GetRandomValue(0, 5);

        for (int k = 0; k < 6; k++)
        {
            int index = (start + k) % 6;

            if (menuTargets[index].alive && menuTargets[index].age > 0.3f)
            {
                ghostAim = index;
                break;
            }
        }
    }

    if (ghostAim >= 0)
    {
        MenuTarget& target = menuTargets[ghostAim];

        Vector2 aim = {target.x, target.y + sinf(time * 0.9f + target.phase) * 7.0f};

        ghostPosition.x += (aim.x - ghostPosition.x) * std::min(1.0f, deltaTime * 4.0f);
        ghostPosition.y += (aim.y - ghostPosition.y) * std::min(1.0f, deltaTime * 4.0f);

        ghostWait -= deltaTime;

        float dx = aim.x - ghostPosition.x;
        float dy = aim.y - ghostPosition.y;

        if (ghostWait <= 0.0f && dx * dx + dy * dy < 100.0f && target.age > 0.5f)
        {
            target.alive = false;
            target.respawn = 0.8f + RandomFloat(0.0f, 0.8f);

            for (int i = 0; i < 8; i++)
            {
                if (menuBursts[i].age >= 0.5f)
                {
                    menuBursts[i] = {aim, target.radius, 0.0f};
                    break;
                }
            }

            ghostFlash = 1.0f;
            ghostWait = 0.25f;
            ghostAim = -1;
        }
    }

    // Hit bursts.
    for (int i = 0; i < 8; i++)
    {
        MenuBurst& burst = menuBursts[i];

        burst.age += deltaTime;

        if (burst.age >= 0.5f)
            continue;

        float progress = burst.age / 0.5f;
        float radius = burst.radius * (1.0f + progress * 1.4f);

        DrawCircleLines((int)burst.position.x, (int)burst.position.y, radius, Fade(RED_GLOW, (1.0f - progress) * 0.8f));
        DrawCircleLines((int)burst.position.x, (int)burst.position.y, radius * 0.7f, Fade(WHITE, (1.0f - progress) * 0.5f));

        for (int k = 0; k < 8; k++)
        {
            float angle = k * PI / 4.0f;
            float inner = burst.radius * (0.6f + progress * 1.2f);
            float outer = inner + 10.0f;

            DrawLineEx(
                {burst.position.x + cosf(angle) * inner, burst.position.y + sinf(angle) * inner},
                {burst.position.x + cosf(angle) * outer, burst.position.y + sinf(angle) * outer},
                2.0f, Fade(RED_GLOW, 1.0f - progress)
            );
        }
    }

    // The ghost crosshair.
    ghostFlash = std::max(0.0f, ghostFlash - deltaTime * 4.0f);

    float gap = 6.0f + 6.0f * ghostFlash;
    float length = 12.0f;
    Color crosshair = Fade(MixColor(RED_GLOW, WHITE, ghostFlash), 0.9f);
    Vector2 g = ghostPosition;

    DrawLineEx({g.x - gap - length, g.y}, {g.x - gap, g.y}, 2.0f, crosshair);
    DrawLineEx({g.x + gap, g.y}, {g.x + gap + length, g.y}, 2.0f, crosshair);
    DrawLineEx({g.x, g.y - gap - length}, {g.x, g.y - gap}, 2.0f, crosshair);
    DrawLineEx({g.x, g.y + gap}, {g.x, g.y + gap + length}, 2.0f, crosshair);
    DrawCircleV(g, 1.8f, crosshair);
}

// ---- menu widgets ------------------------------------------------------------
static bool NavTab(const char* text, float x, float y, float width, float height, bool badge)
{
    Rectangle bounds = {x, y, width, height};
    bool hovered = CheckCollisionPointRec(GetMousePosition(), bounds);

    float hover = HoverAnim(UiKey(text, x, y), hovered);
    float textWidth = MeasureCustomText(text, 17);

    DrawTextCustom(
        text,
        x + (width - textWidth) * 0.5f,
        y + (height - 17.0f) * 0.5f - hover * 1.5f,
        17.0f,
        MixColor(TEXT_GREY, WHITE, hover)
    );

    // Underline grows out from the middle.
    float lineWidth = (textWidth + 6.0f) * hover;

    DrawRectangle(
        (int)(x + (width - lineWidth) * 0.5f),
        (int)(y + height - 6.0f),
        (int)lineWidth, 2, RED_MAIN
    );

    if (badge)
    {
        float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 4.0f);

        DrawCircleV({x + (width + textWidth) * 0.5f + 5.0f, y + 12.0f}, 4.0f + pulse * 1.5f, Fade(RED_MAIN, 0.4f + 0.6f * pulse));
        DrawCircleV({x + (width + textWidth) * 0.5f + 5.0f, y + 12.0f}, 3.0f, RED_GLOW);
    }

    return hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void DrawPanelFrame(Rectangle bounds, float amount, bool highlight)
{
    DrawRectangleRec(bounds, Alpha(Fade(BLACK, highlight ? 0.72f : 0.58f), amount));
    DrawRectangle((int)bounds.x, (int)bounds.y, 3, (int)bounds.height, Alpha(RED_MAIN, amount));

    DrawRectangle(
        (int)bounds.x, (int)bounds.y, (int)bounds.width, 1,
        Alpha(highlight ? RED_MAIN : RED_DARK, amount)
    );
}

// The big call-to-action. Pulses, shines and grows when hovered.
static bool DrawPlayButton(Rectangle rect, const char* subtitle, float intro)
{
    float time = (float)GetTime();

    rect.x -= (1.0f - intro) * 70.0f;

    bool hovered = intro > 0.85f && CheckCollisionPointRec(GetMousePosition(), rect);
    float hover = HoverAnim(UiKey("PLAY_HERO", rect.x, rect.y), hovered);
    float pulse = 0.5f + 0.5f * sinf(time * 2.4f);

    float grow = hover * 8.0f;
    Rectangle b = {rect.x - grow * 0.5f, rect.y - grow * 0.5f, rect.width + grow, rect.height + grow};

    // Soft pulsing glow behind the button.
    float halo = 6.0f + pulse * 6.0f + hover * 6.0f;

    DrawRectangleRec(
        {b.x - halo, b.y - halo, b.width + halo * 2.0f, b.height + halo * 2.0f},
        Alpha(Fade(RED_MAIN, 0.10f + 0.08f * pulse + 0.12f * hover), intro)
    );

    DrawRectangleGradientH(
        (int)b.x, (int)b.y, (int)b.width, (int)b.height,
        Alpha(MixColor(RED_MAIN, BLACK, 0.10f), intro),
        Alpha(MixColor(RED_DARK, RED_MAIN, 0.30f), intro)
    );

    // A shine sweeps across every couple of seconds.
    BeginScissorMode((int)b.x, (int)b.y, (int)b.width, (int)b.height);

    float sweep = fmodf(time * 0.5f, 2.0f);
    float shineX = b.x - 120.0f + sweep * (b.width + 240.0f);

    DrawRectangleGradientH((int)shineX, (int)b.y, 60, (int)b.height, Fade(WHITE, 0.0f), Fade(WHITE, 0.22f));
    DrawRectangleGradientH((int)shineX + 60, (int)b.y, 60, (int)b.height, Fade(WHITE, 0.22f), Fade(WHITE, 0.0f));

    EndScissorMode();

    DrawRectangleLinesEx(b, 2.0f, Alpha(Fade(WHITE, 0.30f + 0.45f * hover), intro));

    DrawTextCentered("PLAY", b.x + b.width * 0.5f - 14.0f, b.y + 8.0f, 42.0f, Alpha(WHITE, intro));
    DrawTextCentered(subtitle, b.x + b.width * 0.5f - 14.0f, b.y + b.height - 28.0f, 14.0f, Alpha(Fade(WHITE, 0.85f), intro));

    // Chevrons slide to the right.
    float slide = hover * 6.0f + sinf(time * 5.0f) * 3.0f;

    for (int i = 0; i < 3; i++)
    {
        float cx = b.x + b.width - 62.0f + i * 14.0f + slide;
        float cy = b.y + b.height * 0.5f;

        DrawLineEx({cx, cy - 11.0f}, {cx + 9.0f, cy}, 3.0f, Alpha(Fade(WHITE, 0.35f + 0.22f * i), intro));
        DrawLineEx({cx + 9.0f, cy}, {cx, cy + 11.0f}, 3.0f, Alpha(Fade(WHITE, 0.35f + 0.22f * i), intro));
    }

    return hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static const char* menuTips[] =
{
    "Gold targets are worth 3x - hit them before they shrink away.",
    "Blue decoys cost you points. Let them pass.",
    "Aim for the centre: a bullseye scores 50% more.",
    "Chain 5 hits in a row to raise your combo multiplier.",
    "Flick mode trains fast, precise target switching.",
    "Survival mode adds time for every hit. Stay accurate!",
    "Finish the daily challenges for bonus XP.",
    "Change the shooting range and target look in CUSTOMIZE.",
    "Press R after a run to play again instantly.",
    "Tracking mode: hold the mouse and stay locked on."
};

void DrawMenu()
{
    DrawBackground();

    float deltaTime = std::min(GetFrameTime(), 0.05f);
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float time = (float)GetTime();

    DrawAttractMode(width, height, deltaTime);

    // Soft shading keeps text readable over the moving targets.
    DrawRectangleGradientH(0, 0, (int)(width * 0.55f), (int)height, Fade(BLACK, 0.55f), Fade(BLACK, 0.0f));
    DrawRectangleGradientH((int)(width * 0.6f), 0, (int)(width * 0.4f), (int)height, Fade(BLACK, 0.0f), Fade(BLACK, 0.45f));

    // ---- top bar: player badge + navigation ----
    float barIntro = Intro(0.05f);

    DrawRectangleGradientV(0, 0, (int)width, 84, Fade(BLACK, 0.75f * barIntro), Fade(BLACK, 0.0f));
    DrawRectangle(0, 72, (int)(width * EaseOutCubic((screenTime - 0.1f) / 0.8f)), 1, Fade(RED_MAIN, 0.55f));

    int into = 0;
    int needed = 1;
    int level = GetLevelFromXP(totalXP, &into, &needed);
    float fill = std::clamp((float)into / (float)needed, 0.0f, 1.0f);

    Vector2 badge = {56.0f, 38.0f - (1.0f - barIntro) * 24.0f};

    DrawCircleV(badge, 27.0f, Alpha(Fade(BLACK, 0.65f), barIntro));
    DrawRing(badge, 24.0f, 27.5f, 0.0f, 360.0f, 48, Fade(WHITE, 0.12f * barIntro));
    DrawRing(badge, 24.0f, 27.5f, -90.0f, -90.0f + 360.0f * fill * barIntro, 48, Alpha(RED_MAIN, barIntro));

    DrawTextCentered(TextFormat("%i", level), badge.x, badge.y - 12.0f, 24, Alpha(WHITE, barIntro));
    DrawTextCustom(GetRankTitle(level), badge.x + 42.0f, badge.y - 19.0f, 18, Alpha(WHITE, barIntro));
    DrawTextCustom(TextFormat("%i / %i XP", into, needed), badge.x + 42.0f, badge.y + 4.0f, 12, Alpha(TEXT_GREY, barIntro));

    // Navigation tabs, right-aligned.
    const char* tabNames[5] = {"MODES", "PROFILE", "CUSTOMIZE", "SETTINGS", "EXIT"};
    float padding = width < 1100.0f ? 16.0f : 26.0f;
    float tabWidths[5];
    float totalTabs = 0.0f;

    for (int i = 0; i < 5; i++)
    {
        tabWidths[i] = MeasureCustomText(tabNames[i], 17) + padding * 2.0f;
        totalTabs += tabWidths[i];
    }

    float tabX = width - 24.0f - totalTabs;
    bool dailyBadge = DailiesCompleted() < 3;

    for (int i = 0; i < 5; i++)
    {
        float a = Intro(0.15f + i * 0.05f, 0.4f);
        float yOffset = (1.0f - a) * -20.0f;

        if (a > 0.6f &&
            NavTab(tabNames[i], tabX, 18.0f + yOffset, tabWidths[i], 40.0f, i == 1 && dailyBadge))
        {
            if (i == 0) SetGameScreen(MODE_SELECT);
            else if (i == 1) SetGameScreen(PROFILE_SCREEN);
            else if (i == 2) { customizeReturn = MENU; SetGameScreen(CUSTOMIZE_SCREEN); }
            else if (i == 3) { settingsReturn = MENU; SetGameScreen(SETTINGS); }
            else shouldExit = true;
        }

        tabX += tabWidths[i];
    }

    // ---- hero: title and play button ----
    float heroX = std::max(56.0f, width * 0.06f);
    float heroTop = std::max(96.0f, (height - 380.0f) * 0.5f + 10.0f);

    float labelIntro = Intro(0.10f);

    DrawRectangle((int)heroX, (int)heroTop + 8, (int)(28.0f * labelIntro), 3, RED_MAIN);

    DrawTextCustom(
        "FIRST PERSON AIM TRAINER",
        heroX + 40.0f, heroTop, 14, Alpha(RED_GLOW, labelIntro)
    );

    float aimIntro = Intro(0.15f, 0.55f);

    DrawTextCustom(
        "AIM",
        heroX - (1.0f - aimIntro) * 90.0f, heroTop + 22.0f, 120,
        Alpha(WHITE, aimIntro)
    );

    // TRAINER3D drops in letter by letter, then shimmers.
    const char* title = "TRAINER3D";
    const float titleSize = 66.0f;
    char prefix[16];

    for (int i = 0; title[i]; i++)
    {
        float a = EaseOutBack((screenTime - (0.30f + i * 0.045f)) / 0.45f);
        float opacity = Intro(0.30f + i * 0.045f, 0.25f);

        snprintf(prefix, sizeof(prefix), "%.*s", i, title);

        float offsetX = i > 0 ? MeasureCustomText(prefix, titleSize) + TextSpacing(titleSize) : 0.0f;

        char letter[2] = {title[i], 0};
        float shimmer = 0.5f + 0.5f * sinf(time * 2.2f - i * 0.55f);

        DrawTextCustom(
            letter,
            heroX + offsetX,
            heroTop + 142.0f + (1.0f - a) * 45.0f,
            titleSize,
            Alpha(MixColor(RED_MAIN, WHITE, shimmer * 0.30f), opacity)
        );
    }

    DrawTextCustom(
        "PRECISION  //  SPEED  //  ACCURACY",
        heroX, heroTop + 222.0f, 16, Alpha(TEXT_GREY, Intro(0.65f))
    );

    const char* subtitle =
        currentMode == GM_SURVIVAL
            ? TextFormat("%s  -  %s", modeNames[currentMode], difficultyNames[difficulty])
            : (timerEnabled
                ? TextFormat("%s  -  %s  -  %.0fs", modeNames[currentMode], difficultyNames[difficulty], gameDuration)
                : TextFormat("%s  -  %s  -  PRACTICE", modeNames[currentMode], difficultyNames[difficulty]));

    if (DrawPlayButton({heroX, heroTop + 262.0f, 400.0f, 92.0f}, subtitle, Intro(0.55f, 0.6f)) ||
        IsKeyPressed(KEY_ENTER))
        StartGame();

    // "Change mode" text link.
    Rectangle link = {heroX, heroTop + 368.0f, 150.0f, 24.0f};
    float linkIntro = Intro(0.85f);
    bool linkHovered = linkIntro > 0.8f && CheckCollisionPointRec(GetMousePosition(), link);
    float linkHover = HoverAnim(UiKey("CHANGE_MODE", link.x, link.y), linkHovered);

    DrawTextCustom(
        "CHANGE MODE",
        heroX + linkHover * 5.0f, heroTop + 370.0f, 15,
        Alpha(MixColor(TEXT_GREY, WHITE, linkHover), linkIntro)
    );

    DrawTextCustom(
        ">",
        heroX + 106.0f + linkHover * 9.0f, heroTop + 370.0f, 15,
        Alpha(RED_GLOW, linkIntro)
    );

    if (linkHovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        SetGameScreen(MODE_SELECT);

    // ---- right: daily challenges + personal best ----
    float panelWidth = std::min(400.0f, width * 0.33f);
    float panelX = width - panelWidth - 36.0f;

    float dailyIntro = Intro(0.35f, 0.55f);
    Rectangle daily = {panelX + (1.0f - dailyIntro) * 90.0f, heroTop + 4.0f, panelWidth, 184.0f};
    bool dailyHovered = dailyIntro > 0.85f && CheckCollisionPointRec(GetMousePosition(), daily);

    DrawPanelFrame(daily, dailyIntro, dailyHovered);

    DrawTextCustom("DAILY CHALLENGES", daily.x + 18.0f, daily.y + 12.0f, 15, Alpha(RED_GLOW, dailyIntro));

    const char* countText = TextFormat("%i / 3", DailiesCompleted());

    DrawTextCustom(
        countText,
        daily.x + daily.width - MeasureCustomText(countText, 15) - 16.0f,
        daily.y + 12.0f, 15,
        Alpha(DailiesCompleted() == 3 ? GREEN : WHITE, dailyIntro)
    );

    for (int i = 0; i < 3; i++)
    {
        float rowY = daily.y + 44.0f + i * 34.0f;
        char text[80];

        DailyText(i, text, sizeof(text));

        Rectangle box = {daily.x + 18.0f, rowY + 2.0f, 16.0f, 16.0f};

        if (dailyDone[i])
        {
            DrawRectangleRec(box, Alpha(GREEN, dailyIntro));
            DrawLineEx({box.x + 3.0f, box.y + 8.0f}, {box.x + 7.0f, box.y + 12.0f}, 2.0f, Alpha(BLACK, dailyIntro));
            DrawLineEx({box.x + 7.0f, box.y + 12.0f}, {box.x + 13.0f, box.y + 4.0f}, 2.0f, Alpha(BLACK, dailyIntro));
        }
        else
        {
            DrawRectangleLinesEx(box, 2.0f, Alpha(TEXT_GREY, dailyIntro));
        }

        DrawTextCustom(text, daily.x + 46.0f, rowY, 13, Alpha(dailyDone[i] ? GREEN : WHITE, dailyIntro));

        DrawTextCustom(
            dailyDone[i] ? "DONE" : "+150 XP",
            daily.x + 46.0f, rowY + 15.0f, 11,
            Alpha(dailyDone[i] ? GREEN : GOLD_TARGET, dailyIntro)
        );
    }

    long long secondsToReset = 86400LL - ((long long)::time(nullptr) % 86400LL);

    DrawTextCustom(
        TextFormat("RESETS IN %lldh %02lldm", secondsToReset / 3600, (secondsToReset % 3600) / 60),
        daily.x + 18.0f, daily.y + daily.height - 24.0f, 12, Alpha(TEXT_GREY, dailyIntro)
    );

    if (dailyHovered)
    {
        DrawTextCustom(
            "VIEW  >",
            daily.x + daily.width - 70.0f, daily.y + daily.height - 24.0f, 12,
            Alpha(RED_GLOW, dailyIntro)
        );
    }

    if (dailyHovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        SetGameScreen(PROFILE_SCREEN);

    // Personal best card.
    float bestIntro = Intro(0.5f, 0.55f);
    Rectangle best = {panelX + (1.0f - bestIntro) * 90.0f, daily.y + daily.height + 14.0f, panelWidth, 138.0f};

    DrawPanelFrame(best, bestIntro, false);

    DrawTextCustom("PERSONAL BEST", best.x + 18.0f, best.y + 12.0f, 15, Alpha(RED_GLOW, bestIntro));

    if (TimedSession())
    {
        // The number counts up when the menu opens.
        int shown = (int)(*BestRef() * EaseOutCubic((screenTime - 0.7f) / 1.0f));

        DrawTextCustom(TextFormat("%i", shown), best.x + 18.0f, best.y + 36.0f, 46, Alpha(WHITE, bestIntro));

        DrawTextCustom(
            currentMode == GM_SURVIVAL
                ? TextFormat("%s", modeNames[currentMode])
                : TextFormat("%s  -  %.0fs", modeNames[currentMode], gameDuration),
            best.x + 18.0f, best.y + 86.0f, 12, Alpha(TEXT_GREY, bestIntro)
        );
    }
    else
    {
        DrawTextCustom("PRACTICE", best.x + 18.0f, best.y + 40.0f, 34, Alpha(WHITE, bestIntro));
        DrawTextCustom("TIMER IS OFF - NO HIGH SCORES", best.x + 18.0f, best.y + 86.0f, 12, Alpha(TEXT_GREY, bestIntro));
    }

    float colWidth = (panelWidth - 36.0f) / 3.0f;

    const char* labels[3] = {"SESSIONS", "ACCURACY", "DAY STREAK"};

    const char* values[3] =
    {
        TextFormat("%i", sessionsPlayed),
        TextFormat("%.0f%%", lifetimeShots > 0 ? (float)lifetimeHits / lifetimeShots * 100.0f : 0.0f),
        TextFormat("%i", dayStreak)
    };

    // TextFormat shares buffers, so copy the values before drawing.
    char valueCopies[3][24];

    for (int i = 0; i < 3; i++)
        snprintf(valueCopies[i], sizeof(valueCopies[i]), "%s", values[i]);

    for (int i = 0; i < 3; i++)
    {
        float x = best.x + 18.0f + i * colWidth;

        DrawTextCustom(valueCopies[i], x, best.y + best.height - 44.0f, 20, Alpha(i == 2 && dayStreak > 1 ? GOLD_TARGET : WHITE, bestIntro));
        DrawTextCustom(labels[i], x, best.y + best.height - 20.0f, 11, Alpha(TEXT_GREY, bestIntro));
    }

    // ---- footer ----
    int tipIndex = (int)(time / 7.0f) % (int)(sizeof(menuTips) / sizeof(menuTips[0]));
    float tipPhase = fmodf(time, 7.0f) / 7.0f;
    float tipAlpha = std::min(1.0f, std::min(tipPhase * 8.0f, (1.0f - tipPhase) * 8.0f));

    DrawTextCentered(
        TextFormat("TIP  -  %s", menuTips[tipIndex]),
        width * 0.5f, height - 62.0f, 14,
        Alpha(TEXT_GREY, tipAlpha * Intro(1.0f))
    );

    DrawTextCustom("VERSION 1.0", 24.0f, height - 30.0f, 12, Alpha(TEXT_GREY, 0.7f));

    DrawTextCustom(
        "PRESS ENTER TO PLAY",
        width - 24.0f - MeasureCustomText("PRESS ENTER TO PLAY", 12), height - 30.0f, 12,
        Alpha(TEXT_GREY, 0.7f)
    );
}

// ============================================================
// MODE SELECT
// ============================================================

// Little animated icon for each mode card.
static void DrawModeIcon(int mode, Vector2 c, float time, float amount)
{
    const TargetPalette& palette = targetPalettes[TT_NORMAL];

    if (mode == GM_CLASSIC)
    {
        DrawTargetShape2D({c.x - 14.0f, c.y + 8.0f}, 10.0f, targetShape, palette, amount);
        DrawTargetShape2D({c.x + 12.0f, c.y + 10.0f}, 12.0f, targetShape, palette, amount);
        DrawTargetShape2D({c.x, c.y - 12.0f}, 11.0f, targetShape, palette, amount);
    }
    else if (mode == GM_FLICK)
    {
        float jump = sinf(time * 3.0f) > 0.0f ? 14.0f : -14.0f;

        DrawTargetShape2D({c.x + jump, c.y}, 14.0f, targetShape, palette, amount);

        DrawLineEx({c.x - 22.0f, c.y + 24.0f}, {c.x + 22.0f, c.y + 24.0f}, 2.0f, Fade(WHITE, 0.4f * amount));
    }
    else if (mode == GM_SURVIVAL)
    {
        float fillAngle = 360.0f * (0.5f + 0.5f * sinf(time * 1.4f));

        DrawRing(c, 15.0f, 20.0f, 0.0f, 360.0f, 40, Fade(WHITE, 0.12f * amount));
        DrawRing(c, 15.0f, 20.0f, -90.0f, -90.0f + fillAngle, 40, Fade(RED_MAIN, amount));
        DrawCircleV(c, 4.0f, Fade(WHITE, amount));
    }
    else
    {
        Vector2 p = {c.x + cosf(time * 1.6f) * 16.0f, c.y + sinf(time * 3.2f) * 9.0f};

        for (int i = 3; i >= 1; i--)
        {
            Vector2 trail = {c.x + cosf(time * 1.6f - i * 0.18f) * 16.0f, c.y + sinf((time - i * 0.06f) * 3.2f) * 9.0f};

            DrawCircleV(trail, 6.0f, Fade(RED_GLOW, 0.12f * (4 - i) * amount));
        }

        DrawTargetShape2D(p, 11.0f, targetShape, palette, amount);
    }
}

void DrawModeSelect()
{
    DrawBackground();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;
    float time = (float)GetTime();

    float titleIntro = Intro(0.0f, 0.5f);

    DrawTextCentered("SELECT MODE", cx, 22.0f - (1.0f - titleIntro) * 20.0f, 36, Alpha(RED_GLOW, titleIntro));
    DrawTextCentered("CHOOSE YOUR CHALLENGE", cx, 65, 15, Alpha(TEXT_GREY, titleIntro));

    // Difficulty and duration quick settings.
    const float optionWidth = 300.0f;

    if (RedButton(
        TextFormat("DIFFICULTY: %s", difficultyNames[difficulty]),
        {cx - optionWidth - 15.0f, 100, optionWidth, 40}
    ))
        difficulty = (difficulty + 1) % 4;

    if (RedButton(
        TextFormat("DURATION: %.0fs", gameDuration),
        {cx + 15.0f, 100, optionWidth, 40}
    ))
    {
        gameDuration += 30.0f;

        if (gameDuration > 180.0f)
            gameDuration = 30.0f;
    }

    DrawTextCentered(
        TextFormat(
            "%s:  TARGETS x%.2f SIZE  -  x%.1f SPEED  -  x%.2f SCORE",
            difficultyNames[difficulty],
            difficultySize[difficulty],
            difficultySpeed[difficulty],
            difficultyScore[difficulty]
        ),
        cx, 148, 13, TEXT_GREY
    );

    float cardWidth = std::min(450.0f, (width - 90.0f) / 2.0f);
    float cardHeight = 195.0f;
    float gap = 25.0f;
    float gridX = cx - (cardWidth * 2.0f + gap) / 2.0f;
    float gridY = 185.0f;

    Vector2 mouse = GetMousePosition();

    for (int m = 0; m < GM_COUNT; m++)
    {
        float a = Intro(0.10f + m * 0.07f, 0.45f);

        float x = gridX + (m % 2) * (cardWidth + gap);
        float y = gridY + (m / 2) * (cardHeight + gap) + (1.0f - a) * 34.0f;

        Rectangle card = {x, y, cardWidth, cardHeight};

        bool hovered = a > 0.8f && CheckCollisionPointRec(mouse, card);
        float hover = HoverAnim(UiKey(modeNames[m], x, gridY), hovered);

        // Cards lift slightly on hover.
        card.y -= hover * 5.0f;
        y = card.y;

        DrawRectangleRec(card, Alpha(Fade(BLACK, 0.7f), a));
        DrawRectangleRec(card, Alpha(Fade(RED_MAIN, 0.12f * hover), a));

        DrawRectangleLinesEx(
            card,
            1.0f + hover * 2.0f,
            Alpha(
                MixColor(m == currentMode ? RED_DARK : Color{50, 50, 50, 255}, RED_MAIN, hover),
                a
            )
        );

        DrawTextCustom(modeNames[m], x + 22, y + 18, 30, Alpha(MixColor(WHITE, RED_MAIN, hover), a));
        DrawTextCustom(modeTaglines[m], x + 22, y + 56, 13, Alpha(RED_GLOW, a));

        DrawTextCustom(modeDescriptions[m][0], x + 22, y + 88, 15, Alpha(TEXT_GREY, a));
        DrawTextCustom(modeDescriptions[m][1], x + 22, y + 112, 15, Alpha(TEXT_GREY, a));

        DrawModeIcon(m, {x + cardWidth - 56.0f, y + 50.0f}, time, a);

        if (m == GM_SURVIVAL)
        {
            DrawTextCustom(
                TextFormat("BEST: %i", GetBestFor(m)),
                x + 22, y + cardHeight - 40, 16, Alpha(WHITE, a)
            );
        }
        else
        {
            DrawTextCustom(
                TextFormat("BEST (%.0fs): %i", gameDuration, GetBestFor(m)),
                x + 22, y + cardHeight - 40, 16, Alpha(WHITE, a)
            );
        }

        DrawTextCustom(
            hovered ? "CLICK TO PLAY" : (m == currentMode ? "LAST PLAYED" : ""),
            x + cardWidth - 150, y + cardHeight - 38, 13,
            Alpha(hovered ? RED_MAIN : TEXT_GREY, a)
        );

        if (hovered &&
            inputLockTimer <= 0.0f &&
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            currentMode = m;
            StartGame();
            return;
        }
    }

    if (RedButton("BACK", {cx - 140.0f, height - 70.0f, 280, 50}))
        SetGameScreen(MENU);
}


// ============================================================
// PROFILE
// ============================================================

static void FormatPlayTime(int seconds, char* out, int size)
{
    if (seconds >= 3600)
        snprintf(out, size, "%dh %02dm", seconds / 3600, (seconds % 3600) / 60);
    else
        snprintf(out, size, "%dm %02ds", seconds / 60, seconds % 60);
}

// A label on the left and a value on the right, used by the results screen.
static void DrawStatRow(
    const char* label,
    const char* value,
    float x,
    float y,
    float width,
    float alpha = 1.0f
)
{
    DrawTextCustom(label, x, y, 15, Alpha(TEXT_GREY, alpha));

    float valueWidth = MeasureCustomText(value, 17);
    DrawTextCustom(value, x + width - valueWidth, y - 1, 17, Alpha(WHITE, alpha));

    DrawRectangle((int)x, (int)(y + 24), (int)width, 1, Alpha(Color{35, 35, 35, 255}, alpha));
}

static void DrawProfileCard(Rectangle bounds, float amount)
{
    DrawRectangleRec(bounds, Alpha(Fade(BLACK, 0.62f), amount));
    DrawRectangle((int)bounds.x, (int)bounds.y, (int)bounds.width, 2, Alpha(RED_MAIN, amount));
}

static void DrawStatTile(
    Rectangle tile,
    const char* value,
    const char* label,
    Color valueColor,
    float amount
)
{
    DrawRectangleRec(tile, Alpha(Fade(WHITE, 0.05f), amount));
    DrawRectangle((int)tile.x, (int)tile.y, 3, (int)tile.height, Alpha(RED_DARK, amount));

    DrawTextCustom(value, tile.x + 16.0f, tile.y + 8.0f, 24, Alpha(valueColor, amount));
    DrawTextCustom(label, tile.x + 16.0f, tile.y + tile.height - 20.0f, 11, Alpha(TEXT_GREY, amount));
}

void DrawProfile()
{
    DrawBackground();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;
    Vector2 mouse = GetMousePosition();

    float titleIntro = Intro(0.0f, 0.5f);

    DrawTextCentered("PROFILE", cx, 20.0f - (1.0f - titleIntro) * 18.0f, 36, Alpha(RED_GLOW, titleIntro));
    DrawTextCentered("YOUR PROGRESS", cx, 64.0f, 14, Alpha(TEXT_GREY, titleIntro));

    float contentWidth = std::min(1060.0f, width - 64.0f);
    float left = cx - contentWidth / 2.0f;

    // ================= hero card: level ring + lifetime stats =================
    float heroIntro = Intro(0.08f, 0.5f);
    Rectangle hero = {left, 96.0f + (1.0f - heroIntro) * 24.0f, contentWidth, 150.0f};

    DrawProfileCard(hero, heroIntro);

    int into = 0;
    int needed = 1;
    int level = GetLevelFromXP(totalXP, &into, &needed);
    float fill = std::clamp((float)into / (float)needed, 0.0f, 1.0f);

    Vector2 ring = {hero.x + 96.0f, hero.y + 75.0f};
    float ringFill = fill * EaseOutCubic((screenTime - 0.25f) / 1.0f);

    DrawRing(ring, 54.0f, 62.0f, 0.0f, 360.0f, 64, Alpha(Fade(WHITE, 0.10f), heroIntro));
    DrawRing(ring, 54.0f, 62.0f, -90.0f, -90.0f + 360.0f * ringFill, 64, Alpha(RED_MAIN, heroIntro));

    DrawTextCentered("LEVEL", ring.x, ring.y - 30.0f, 11, Alpha(TEXT_GREY, heroIntro));
    DrawTextCentered(TextFormat("%i", level), ring.x, ring.y - 22.0f, 46, Alpha(WHITE, heroIntro));

    float textX = hero.x + 190.0f;

    DrawTextCustom("RANK", textX, hero.y + 24.0f, 12, Alpha(TEXT_GREY, heroIntro));
    DrawTextCustom(GetRankTitle(level), textX, hero.y + 40.0f, 30, Alpha(RED_GLOW, heroIntro));
    DrawTextCustom(TextFormat("%i / %i XP TO LEVEL %i", into, needed, level + 1), textX, hero.y + 84.0f, 14, Alpha(WHITE, heroIntro));
    DrawTextCustom(TextFormat("%i XP TOTAL", totalXP), textX, hero.y + 108.0f, 12, Alpha(TEXT_GREY, heroIntro));

    // Stat tiles: 3 across, 2 down.
    float tilesX = hero.x + 420.0f;
    float tilesWidth = hero.x + hero.width - 20.0f - tilesX;
    float tileGap = 12.0f;
    float tileWidth = (tilesWidth - tileGap * 2.0f) / 3.0f;
    float tileHeight = 58.0f;

    char playTime[32];
    FormatPlayTime(totalPlaySeconds, playTime, sizeof(playTime));

    float countUp = EaseOutCubic((screenTime - 0.3f) / 1.0f);
    float lifetimeAccuracy = lifetimeShots > 0 ? (float)lifetimeHits / lifetimeShots * 100.0f : 0.0f;

    char values[6][32];
    snprintf(values[0], sizeof(values[0]), "%d", (int)(sessionsPlayed * countUp));
    snprintf(values[1], sizeof(values[1]), "%d", (int)(lifetimeHits * countUp));
    snprintf(values[2], sizeof(values[2]), "%.1f%%", lifetimeAccuracy * countUp);
    snprintf(values[3], sizeof(values[3]), "%d", (int)(lifetimeBestStreak * countUp));
    snprintf(values[4], sizeof(values[4]), "%s", playTime);
    snprintf(values[5], sizeof(values[5]), "%d", (int)(dayStreak * countUp));

    const char* labels[6] =
    {
        "SESSIONS PLAYED", "TARGETS HIT", "LIFETIME ACCURACY",
        "BEST STREAK", "TIME PLAYED", "DAY STREAK"
    };

    for (int i = 0; i < 6; i++)
    {
        float a = Intro(0.2f + i * 0.06f, 0.4f);

        Rectangle tile =
        {
            tilesX + (i % 3) * (tileWidth + tileGap),
            hero.y + 16.0f + (i / 3) * (tileHeight + tileGap) + (1.0f - a) * 12.0f,
            tileWidth, tileHeight
        };

        DrawStatTile(tile, values[i], labels[i], (i == 5 && dayStreak > 1) ? GOLD_TARGET : WHITE, a);
    }

    // ================= lower half =================
    float columnGap = 28.0f;
    float lowerTop = 266.0f;

    float leftWidth = (contentWidth - columnGap) * 0.44f;
    float rightWidth = contentWidth - columnGap - leftWidth;
    float rightX = left + leftWidth + columnGap;

    // ---- daily challenges ----
    float dailyIntro = Intro(0.3f, 0.4f);

    DrawTextCustom("DAILY CHALLENGES", left, lowerTop, 20, Alpha(RED_GLOW, dailyIntro));

    long long secondsToReset = 86400LL - ((long long)time(nullptr) % 86400LL);
    const char* resetText = TextFormat("RESETS IN %lldh %02lldm", secondsToReset / 3600, (secondsToReset % 3600) / 60);

    DrawTextCustom(
        resetText,
        left + leftWidth - MeasureCustomText(resetText, 12),
        lowerTop + 6.0f, 12, Alpha(TEXT_GREY, dailyIntro)
    );

    DrawRectangle((int)left, (int)lowerTop + 32, (int)leftWidth, 1, Alpha(RED_DARK, dailyIntro));

    for (int i = 0; i < 3; i++)
    {
        float a = Intro(0.4f + i * 0.09f, 0.45f);

        Rectangle row = {left - (1.0f - a) * 40.0f, lowerTop + 46.0f + i * 76.0f, leftWidth, 66.0f};

        DrawRectangleRec(row, Alpha(dailyDone[i] ? Color{10, 44, 18, 255} : Fade(BLACK, 0.58f), a));
        DrawRectangle((int)row.x, (int)row.y, 3, (int)row.height, Alpha(dailyDone[i] ? GREEN : RED_DARK, a));

        // Round check box.
        Vector2 box = {row.x + 30.0f, row.y + row.height * 0.5f};

        if (dailyDone[i])
        {
            DrawCircleV(box, 14.0f, Alpha(GREEN, a));
            DrawLineEx({box.x - 6.0f, box.y}, {box.x - 2.0f, box.y + 5.0f}, 3.0f, Alpha(BLACK, a));
            DrawLineEx({box.x - 2.0f, box.y + 5.0f}, {box.x + 7.0f, box.y - 5.0f}, 3.0f, Alpha(BLACK, a));
        }
        else
        {
            DrawRing(box, 11.0f, 14.0f, 0.0f, 360.0f, 28, Alpha(TEXT_GREY, a));
        }

        char text[96];
        DailyText(i, text, sizeof(text));

        DrawTextCustom(text, row.x + 60.0f, row.y + 14.0f, 15, Alpha(dailyDone[i] ? GREEN : WHITE, a));

        DrawTextCustom(
            dailyDone[i] ? "COMPLETED" : "REWARD  +150 XP",
            row.x + 60.0f, row.y + 38.0f, 12,
            Alpha(dailyDone[i] ? GREEN : GOLD_TARGET, a)
        );
    }

    DrawTextCustom(
        "FINISH ALL THREE TO UNLOCK DAILY GRIND",
        left, lowerTop + 46.0f + 3 * 76.0f + 4.0f, 12, Alpha(TEXT_GREY, dailyIntro)
    );

    // ---- achievements ----
    int unlocked = 0;

    for (int i = 0; i < ACH_COUNT; i++)
        unlocked += achievements[i] ? 1 : 0;

    DrawTextCustom(
        TextFormat("ACHIEVEMENTS   %i / %i", unlocked, ACH_COUNT),
        rightX, lowerTop, 20, Alpha(RED_GLOW, dailyIntro)
    );

    DrawRectangle((int)rightX, (int)lowerTop + 32, (int)rightWidth, 1, Alpha(RED_DARK, dailyIntro));

    float cellGap = 10.0f;
    float cellWidth = (rightWidth - cellGap) / 2.0f;
    float cellHeight = 36.0f;
    int hoveredAchievement = -1;

    for (int i = 0; i < ACH_COUNT; i++)
    {
        float a = Intro(0.4f + i * 0.035f, 0.4f);

        Rectangle cell =
        {
            rightX + (i % 2) * (cellWidth + cellGap),
            lowerTop + 46.0f + (i / 2) * (cellHeight + 8.0f),
            cellWidth, cellHeight
        };

        bool hovered = a > 0.8f && CheckCollisionPointRec(mouse, cell);
        float hover = HoverAnim(UiKey(achievementNames[i], cell.x, cell.y), hovered);

        if (hovered)
            hoveredAchievement = i;

        bool got = achievements[i];

        DrawRectangleRec(cell, Alpha(got ? Fade(RED_MAIN, 0.16f + 0.08f * hover) : Fade(BLACK, 0.55f + 0.1f * hover), a));
        DrawRectangleLinesEx(cell, 1.0f, Alpha(got ? RED_MAIN : MixColor(Color{44, 44, 50, 255}, RED_GLOW, hover), a));

        // Medal.
        Vector2 medal = {cell.x + 20.0f, cell.y + cell.height * 0.5f};

        if (got)
        {
            DrawCircleV(medal, 9.0f, Alpha(GOLD_TARGET, a));
            DrawCircleV(medal, 5.0f, Alpha(Color{255, 240, 170, 255}, a));
        }
        else
        {
            DrawRing(medal, 6.0f, 8.5f, 0.0f, 360.0f, 24, Alpha(Color{90, 90, 100, 255}, a));
        }

        DrawTextCustom(
            achievementNames[i],
            cell.x + 40.0f, cell.y + 9.0f, 14,
            Alpha(got ? WHITE : Color{110, 110, 120, 255}, a)
        );
    }

    float tooltipY = lowerTop + 46.0f + 7 * (cellHeight + 8.0f) + 4.0f;

    if (hoveredAchievement >= 0)
    {
        DrawTextCustom(
            TextFormat("%s:  %s", achievementNames[hoveredAchievement], achievementDescs[hoveredAchievement]),
            rightX, tooltipY, 13, TEXT_WHITE
        );
    }
    else
    {
        DrawTextCustom("HOVER AN ACHIEVEMENT TO SEE HOW TO UNLOCK IT", rightX, tooltipY, 12, Color{100, 100, 110, 255});
    }

    if (RedButton("BACK", {cx - 130.0f, height - 62.0f, 260.0f, 44.0f}))
        SetGameScreen(MENU);
}


// ============================================================
// CUSTOMIZE: shooting range, targets, menu theme, sounds
// ============================================================

struct PreviewNote
{
    float time;
    int id;
};

// A short "fake round" so you can hear how a sound pack feels.
static const PreviewNote previewNotes[] =
{
    {0.00f, SND_SHOT}, {0.10f, SND_HIT},
    {0.55f, SND_SHOT}, {0.65f, SND_BULLSEYE},
    {1.10f, SND_SHOT}, {1.20f, SND_MISS},
    {1.60f, SND_GOLD}
};

static const int previewNoteCount = (int)(sizeof(previewNotes) / sizeof(previewNotes[0]));
static float previewClock = -1.0f;
static int previewNext = 0;

static void StartSoundPreview()
{
    previewClock = 0.0f;
    previewNext = 0;
}

static void UpdateSoundPreview(float deltaTime)
{
    if (previewClock < 0.0f)
        return;

    previewClock += deltaTime;

    while (previewNext < previewNoteCount &&
           previewClock >= previewNotes[previewNext].time)
    {
        PlaySfx(previewNotes[previewNext].id);
        previewNext++;
    }

    if (previewNext >= previewNoteCount)
        previewClock = -1.0f;
}

static const char* customizeTabNames[4] = {"RANGE", "TARGETS", "MENU THEME", "SOUND"};

static float tabLineX = -1.0f;
static float tabLineWidth = 0.0f;
static float tabTime = 0.0f;
static int lastTab = -1;
static bool draggingHue = false;

// One selectable row (used for ranges, themes and sound packs).
// Returns true on click. `selected` rows get the accent border.
static bool DrawOptionRow(
    Rectangle row,
    const char* name,
    const char* description,
    Color nameColor,
    bool selected,
    float amount,
    bool* hoveredOut,
    bool interactive = true
)
{
    (void)description;
    (void)nameColor;

    bool hovered = interactive && amount > 0.8f && CheckCollisionPointRec(GetMousePosition(), row);
    float hover = HoverAnim(UiKey(name, row.x, row.y), hovered);

    DrawRectangleRec(row, Alpha(selected ? Fade(RED_MAIN, 0.20f) : Fade(BLACK, 0.55f), amount));
    DrawRectangleRec(row, Alpha(Fade(WHITE, 0.05f * hover), amount));

    DrawRectangleLinesEx(
        row,
        selected || hovered ? 2.0f : 1.0f,
        Alpha(selected ? RED_MAIN : MixColor(Color{55, 55, 55, 255}, RED_GLOW, hover), amount)
    );

    if (hoveredOut)
        *hoveredOut = hovered;

    return hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void DrawRowTag(Rectangle row, bool selected, bool hovered, float amount)
{
    const char* tag = selected ? "ACTIVE" : (hovered ? "CLICK TO USE" : "");

    DrawTextCustom(
        tag,
        row.x + row.width - MeasureCustomText(tag, 13) - 14.0f,
        row.y + row.height * 0.5f - 8.0f, 13,
        Alpha(selected ? RED_GLOW : TEXT_GREY, amount)
    );
}

// A hue bar you can click and drag.
static void DrawHueBar(Rectangle bar)
{
    const int steps = 64;
    float stepWidth = bar.width / steps;

    for (int i = 0; i < steps; i++)
    {
        Color left = ColorFromHSV(HueFromSlider((float)i / steps), 0.87f, 1.0f);
        Color right = ColorFromHSV(HueFromSlider((float)(i + 1) / steps), 0.87f, 1.0f);

        DrawRectangleGradientH(
            (int)(bar.x + i * stepWidth), (int)bar.y,
            (int)ceilf(stepWidth) + 1, (int)bar.height, left, right
        );
    }

    Vector2 mouse = GetMousePosition();
    Rectangle grab = {bar.x - 6.0f, bar.y - 8.0f, bar.width + 12.0f, bar.height + 16.0f};

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, grab))
        draggingHue = true;

    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        draggingHue = false;

    if (draggingHue)
    {
        targetHueSlider = std::clamp((mouse.x - bar.x) / bar.width, 0.0f, 1.0f);
        RebuildTargetPalettes();
    }

    float handleX = bar.x + targetHueSlider * bar.width;

    DrawRectangleRec({handleX - 4.0f, bar.y - 5.0f, 8.0f, bar.height + 10.0f}, WHITE);
    DrawRectangleLinesEx({handleX - 4.0f, bar.y - 5.0f, 8.0f, bar.height + 10.0f}, 1.0f, BLACK);
}

static float rangeScroll = 0.0f;
static float themeScroll = 0.0f;

// Scrollable list helper: clamps the scroll position and draws a scroll bar.
static void UpdateListScroll(float& scroll, Rectangle list, float contentHeight, Rectangle wheelArea)
{
    float maxScroll = std::max(0.0f, contentHeight - list.height);

    if (CheckCollisionPointRec(GetMousePosition(), wheelArea))
        scroll -= GetMouseWheelMove() * 58.0f;

    scroll = std::clamp(scroll, 0.0f, maxScroll);
}

static void DrawListScrollBar(float scroll, Rectangle list, float contentHeight)
{
    float maxScroll = contentHeight - list.height;

    if (maxScroll <= 0.0f)
        return;

    float handleHeight = std::max(30.0f, list.height * list.height / contentHeight);
    float handleY = list.y + (list.height - handleHeight) * (scroll / maxScroll);
    float trackX = list.x + list.width - 4.0f;

    DrawRectangle((int)trackX, (int)list.y, 4, (int)list.height, Color{40, 40, 46, 255});
    DrawRectangle((int)trackX, (int)handleY, 4, (int)handleHeight, RED_MAIN);
}

void DrawCustomize()
{
    float deltaTime = std::min(GetFrameTime(), 0.05f);
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();

    UpdateSoundPreview(deltaTime);

    // Restart the entrance animation whenever the tab changes.
    bool freshTab = customizeTab != lastTab || screenTime < 0.03f;

    if (freshTab)
    {
        tabTime = 0.0f;
        lastTab = customizeTab;
    }

    tabTime += deltaTime;

    auto rowIntro = [](int index)
    {
        return EaseOutCubic((tabTime - 0.035f * std::min(index, 10)) / 0.35f);
    };

    // ---- backdrop: the real 3D range for RANGE/TARGETS, menu theme otherwise ----
    static int hoveredRange = -1;
    static int lastRange = 0;

    if (customizeTab == 0)
    {
        lastRange = hoveredRange >= 0 ? hoveredRange : currentRange;
        DrawRangePreview(lastRange, false);
    }
    else if (customizeTab == 1)
    {
        DrawRangePreview(currentRange, true);
    }
    else
    {
        DrawBackground();
    }

    hoveredRange = -1;

    // ---- title and tabs ----
    DrawRectangleGradientV(0, 0, (int)width, 80, Fade(BLACK, 0.8f), Fade(BLACK, 0.0f));

    DrawTextCustom("CUSTOMIZE", 30.0f, 20.0f, 30.0f, RED_GLOW);

    float tabX = 250.0f;
    float tabPadding = 22.0f;
    Vector2 mouse = GetMousePosition();

    for (int i = 0; i < 4; i++)
    {
        float textWidth = MeasureCustomText(customizeTabNames[i], 18);
        Rectangle tab = {tabX, 14.0f, textWidth + tabPadding * 2.0f, 44.0f};

        bool hovered = CheckCollisionPointRec(mouse, tab);
        float hover = HoverAnim(UiKey(customizeTabNames[i], tab.x, tab.y), hovered);
        bool active = i == customizeTab;

        DrawTextCustom(
            customizeTabNames[i],
            tab.x + tabPadding, tab.y + 12.0f, 18,
            active ? WHITE : MixColor(TEXT_GREY, WHITE, hover)
        );

        if (active)
        {
            // The underline glides to the active tab.
            if (tabLineX < 0.0f)
            {
                tabLineX = tab.x + tabPadding;
                tabLineWidth = textWidth;
            }

            float ease = std::min(1.0f, deltaTime * 14.0f);

            tabLineX += (tab.x + tabPadding - tabLineX) * ease;
            tabLineWidth += (textWidth - tabLineWidth) * ease;
        }

        if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            customizeTab = i;

        tabX += tab.width;
    }

    DrawRectangle((int)tabLineX, 56, (int)tabLineWidth, 3, RED_MAIN);

    // ---- left panel (wider on the sound tab, which has two lists) ----
    float panelX = 24.0f;
    float panelY = 84.0f;
    float panelWidth = customizeTab == 3
        ? std::min(920.0f, width - 48.0f)
        : std::min(480.0f, width * 0.45f);
    float panelHeight = height - panelY - 24.0f;

    float panelIntro = EaseOutCubic(tabTime / 0.3f);

    DrawRectangle((int)panelX, (int)panelY, (int)panelWidth, (int)panelHeight, Fade(BLACK, 0.74f * panelIntro));
    DrawRectangle((int)panelX, (int)panelY, (int)panelWidth, 2, Alpha(RED_MAIN, panelIntro));

    float contentX = panelX + 16.0f;
    float contentWidth = panelWidth - 32.0f;
    float listTop = panelY + 70.0f;
    float backTop = height - 24.0f - 52.0f;
    Rectangle wheelArea = {panelX, panelY, panelWidth, panelHeight};

    const float rowStep = 58.0f;

    if (customizeTab == 0)
    {
        // ================= RANGE =================
        DrawTextCustom("SHOOTING RANGE", contentX, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("HOVER TO PREVIEW IN 3D  -  CLICK TO SELECT  -  SCROLL FOR MORE", contentX, panelY + 42.0f, 12, TEXT_GREY);

        Rectangle list = {contentX, listTop, contentWidth, backTop - 12.0f - listTop};
        float contentHeight = RANGE_COUNT * rowStep;

        if (freshTab)
            rangeScroll = currentRange * rowStep - list.height * 0.4f;

        UpdateListScroll(rangeScroll, list, contentHeight, wheelArea);

        BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

        for (int r = 0; r < RANGE_COUNT; r++)
        {
            const Range& range = ranges[r];
            float a = rowIntro(r);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, list.y + r * rowStep - rangeScroll, contentWidth - 10.0f, 52.0f};

            if (row.y + row.height < list.y || row.y > list.y + list.height)
                continue;

            bool hovered = false;
            bool visible = CheckCollisionPointRec(mouse, list);

            bool clicked = DrawOptionRow(
                row, range.name, range.description, WHITE,
                r == currentRange, a, &hovered, visible
            );

            if (hovered)
                hoveredRange = r;

            // Swatch: sky above, ground below, light line between.
            Rectangle swatch = {row.x + 8.0f, row.y + 6.0f, 64.0f, 40.0f};
            Color sky = range.style == 0 ? range.ceiling : range.skyTop;
            Color horizon = range.style == 0 ? range.back : range.skyHorizon;

            DrawRectangleGradientV((int)swatch.x, (int)swatch.y, 64, 26, Alpha(sky, a), Alpha(horizon, a));
            DrawRectangle((int)swatch.x, (int)swatch.y + 26, 64, 14, Alpha(range.floor, a));
            DrawRectangle((int)swatch.x, (int)swatch.y + 25, 64, 2, Alpha(range.stripBase, a));
            DrawRectangleLinesEx(swatch, 1.0f, Alpha(Color{90, 90, 90, 255}, a));

            DrawTextCustom(range.name, row.x + 84.0f, row.y + 7.0f, 18, Alpha(WHITE, a));
            DrawTextCustom(range.description, row.x + 84.0f, row.y + 30.0f, 12, Alpha(TEXT_GREY, a));
            DrawRowTag(row, r == currentRange, hovered, a);

            if (clicked)
            {
                currentRange = r;

                if (menuFollowsRange)
                    ApplyTheme(r);
            }
        }

        EndScissorMode();

        DrawListScrollBar(rangeScroll, list, contentHeight);
    }
    else if (customizeTab == 1)
    {
        // ================= TARGETS =================
        DrawTextCustom("TARGET SHAPE", contentX, panelY + 14.0f, 21, RED_GLOW);

        float tileGap = 8.0f;
        int perRow = 6;
        float tileSize = (contentWidth - tileGap * (perRow - 1)) / perRow;
        float tileHeight = tileSize + 18.0f;

        for (int s = 0; s < SHAPE_COUNT; s++)
        {
            float a = rowIntro(s);

            Rectangle tile =
            {
                contentX + (s % perRow) * (tileSize + tileGap),
                panelY + 50.0f + (s / perRow) * (tileHeight + tileGap) + (1.0f - a) * 20.0f,
                tileSize, tileHeight
            };

            bool hovered = a > 0.8f && CheckCollisionPointRec(mouse, tile);
            float hover = HoverAnim(UiKey(shapeNames[s], tile.x, tile.y), hovered);
            bool selected = s == targetShape;

            DrawRectangleRec(tile, Alpha(selected ? Fade(RED_MAIN, 0.22f) : Fade(BLACK, 0.55f), a));

            DrawRectangleLinesEx(
                tile, selected || hovered ? 2.0f : 1.0f,
                Alpha(selected ? RED_MAIN : MixColor(Color{55, 55, 55, 255}, RED_GLOW, hover), a)
            );

            // The icon always draws that shape's own outline, in your colour.
            DrawTargetShape2D(
                {tile.x + tile.width * 0.5f, tile.y + tileSize * 0.5f},
                tileSize * (0.26f + hover * 0.03f), s, targetPalettes[TT_NORMAL], a
            );

            DrawTextCentered(shapeNames[s], tile.x + tile.width * 0.5f, tile.y + tileSize - 2.0f, 11, Alpha(selected ? WHITE : TEXT_GREY, a));

            if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                targetShape = s;
        }

        int shapeRows = (SHAPE_COUNT + perRow - 1) / perRow;
        float colourTop = panelY + 50.0f + shapeRows * (tileHeight + tileGap) + 12.0f;

        DrawTextCustom("TARGET COLOUR", contentX, colourTop, 21, RED_GLOW);

        Rectangle bar = {contentX, colourTop + 44.0f, contentWidth, 22.0f};

        DrawHueBar(bar);

        // Quick swatches.
        const float presetHues[8] = {0.0f, 20.0f, 130.0f, 175.0f, 215.0f, 270.0f, 305.0f, 340.0f};
        float swatchSize = 28.0f;
        float swatchGap = (contentWidth - swatchSize * 8.0f) / 7.0f;

        for (int i = 0; i < 8; i++)
        {
            Vector2 center =
            {
                contentX + swatchSize * 0.5f + i * (swatchSize + swatchGap),
                bar.y + 56.0f
            };

            float value = SliderFromHue(presetHues[i]);
            bool hovered = CheckCollisionPointCircle(mouse, center, swatchSize * 0.6f);
            bool selected = fabsf(targetHueSlider - value) < 0.012f;

            DrawCircleV(center, swatchSize * 0.5f + hovered * 2.0f, ColorFromHSV(presetHues[i], 0.87f, 1.0f));

            if (selected)
                DrawRing(center, swatchSize * 0.5f + 2.0f, swatchSize * 0.5f + 4.5f, 0.0f, 360.0f, 32, WHITE);

            if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            {
                targetHueSlider = value;
                RebuildTargetPalettes();
            }
        }

        float infoY = bar.y + 100.0f;

        DrawTextCustom("PREVIEW SHOWS NORMAL, GOLD AND DECOY TARGETS.", contentX, infoY, 12, TEXT_GREY);
        DrawTextCustom("GOLD KEEPS ITS LOOK. DECOYS SWITCH TO A CONTRASTING COLOUR.", contentX, infoY + 18.0f, 12, TEXT_GREY);
        DrawTextCustom("EVERY SHAPE HAS AN ACCURATE HIT AREA, SO EDGES COUNT AS SHOWN.", contentX, infoY + 36.0f, 12, TEXT_GREY);

        if (RedButton("RESET TO DEFAULT", {contentX, infoY + 62.0f, contentWidth, 42.0f}))
        {
            targetShape = SHAPE_CIRCLE;
            targetHueSlider = 0.0f;
            RebuildTargetPalettes();
        }
    }
    else if (customizeTab == 2)
    {
        // ================= MENU THEME =================
        DrawTextCustom("MENU THEME", contentX, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("RESTYLES THE MENUS AND THE UI COLOUR  -  SCROLL FOR MORE", contentX, panelY + 42.0f, 12, TEXT_GREY);

        float followHeight = 44.0f;
        float followY = backTop - 12.0f - followHeight;

        Rectangle list = {contentX, listTop, contentWidth, followY - 10.0f - listTop};
        float contentHeight = THEME_COUNT * rowStep;

        if (freshTab)
            themeScroll = currentTheme * rowStep - list.height * 0.4f;

        UpdateListScroll(themeScroll, list, contentHeight, wheelArea);

        BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

        for (int t = 0; t < THEME_COUNT; t++)
        {
            const Theme& theme = themes[t];
            float a = rowIntro(t);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, list.y + t * rowStep - themeScroll, contentWidth - 10.0f, 52.0f};

            if (row.y + row.height < list.y || row.y > list.y + list.height)
                continue;

            bool hovered = false;

            bool clicked = DrawOptionRow(
                row, theme.name, theme.description, theme.accentGlow,
                t == currentTheme, a, &hovered, CheckCollisionPointRec(mouse, list)
            );

            Rectangle swatch = {row.x + 8.0f, row.y + 6.0f, 64.0f, 40.0f};

            DrawRectangleGradientV((int)swatch.x, (int)swatch.y, 64, 40, Alpha(theme.bgTop, a), Alpha(theme.bgBottom, a));
            DrawRectangle((int)swatch.x, (int)swatch.y + 26, 64, 2, Alpha(theme.accent, a));
            DrawCircleV({swatch.x + 46.0f, swatch.y + 14.0f}, 6.0f, Alpha(theme.accentGlow, a));
            DrawRectangleLinesEx(swatch, 1.0f, Alpha(Color{90, 90, 90, 255}, a));

            DrawTextCustom(theme.name, row.x + 84.0f, row.y + 7.0f, 18, Alpha(theme.accentGlow, a));
            DrawTextCustom(theme.description, row.x + 84.0f, row.y + 30.0f, 12, Alpha(TEXT_GREY, a));
            DrawRowTag(row, t == currentTheme, hovered, a);

            if (clicked)
            {
                ApplyTheme(t);
                menuFollowsRange = false;     // picking one yourself turns auto-match off
            }
        }

        EndScissorMode();

        DrawListScrollBar(themeScroll, list, contentHeight);

        // Auto-match the menu to the shooting range.
        Rectangle follow = {contentX, followY, contentWidth, followHeight};
        bool followHovered = CheckCollisionPointRec(mouse, follow);
        float followHover = HoverAnim(UiKey("FOLLOW", follow.x, follow.y), followHovered);

        DrawRectangleRec(follow, Fade(BLACK, 0.55f + 0.1f * followHover));
        DrawRectangleLinesEx(follow, 1.0f, MixColor(Color{55, 55, 55, 255}, RED_GLOW, followHover));
        DrawTextCustom("MATCH MY SHOOTING RANGE", follow.x + 16.0f, follow.y + 8.0f, 16, WHITE);
        DrawTextCustom("THE MENU ALWAYS LOOKS LIKE YOUR RANGE", follow.x + 16.0f, follow.y + 27.0f, 11, TEXT_GREY);

        UiSwitch(menuFollowsRange, {follow.x + follow.width - 66.0f, follow.y + 10.0f, 50.0f, 24.0f}, 0xF0110u);

        if (followHovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            menuFollowsRange = !menuFollowsRange;

            if (menuFollowsRange)
                ApplyTheme(currentRange);
        }
    }
    else
    {
        // ================= SOUND =================
        float half = (contentWidth - 24.0f) / 2.0f;
        float rightColumn = contentX + half + 24.0f;

        DrawTextCustom("SOUND PACK", contentX, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("HITS, MISSES AND COMBOS", contentX, panelY + 42.0f, 12, TEXT_GREY);

        for (int p = 0; p < SOUND_PACKS; p++)
        {
            float a = rowIntro(p);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, listTop + p * rowStep, half, 52.0f};
            bool hovered = false;

            bool clicked = DrawOptionRow(
                row, soundPackNames[p], soundPackDescriptions[p], WHITE,
                p == soundPack, a, &hovered
            );

            DrawTextCustom(soundPackNames[p], row.x + 16.0f, row.y + 7.0f, 19, Alpha(WHITE, a));
            DrawTextCustom(soundPackDescriptions[p], row.x + 16.0f, row.y + 31.0f, 12, Alpha(TEXT_GREY, a));
            DrawRowTag(row, p == soundPack, hovered, a);

            if (clicked && p != soundPack)
            {
                ApplySoundPack(p);
                StartSoundPreview();
            }
        }

        float buttonsY = listTop + SOUND_PACKS * rowStep + 8.0f;

        if (RedButton(
            TextFormat("SHOT SOUND: %s", shotSoundEnabled ? "ON" : "OFF"),
            {contentX, buttonsY, half / 2.0f - 5.0f, 44.0f}
        ))
        {
            shotSoundEnabled = !shotSoundEnabled;
            PlaySfx(SND_SHOT);
        }

        if (RedButton("PREVIEW", {contentX + half / 2.0f + 5.0f, buttonsY, half / 2.0f - 5.0f, 44.0f}))
            StartSoundPreview();

        if (!soundEnabled)
            DrawTextCustom("SOUND IS OFF IN SETTINGS", contentX, buttonsY + 56.0f, 13, GOLD_TARGET);

        // Gun sounds.
        DrawTextCustom("GUN SOUND", rightColumn, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("PICK HOW EVERY SHOT SOUNDS", rightColumn, panelY + 42.0f, 12, TEXT_GREY);

        float chipGap = 8.0f;
        float chipWidth = (half - chipGap) / 2.0f;
        float chipHeight = 42.0f;

        for (int g = 0; g < GUN_COUNT; g++)
        {
            float a = rowIntro(g / 2);

            Rectangle chip =
            {
                rightColumn + (g % 2) * (chipWidth + chipGap) - (1.0f - a) * 20.0f,
                listTop + (g / 2) * (chipHeight + chipGap),
                chipWidth, chipHeight
            };

            bool hovered = a > 0.8f && CheckCollisionPointRec(mouse, chip);
            float hover = HoverAnim(UiKey(gunNames[g], chip.x, chip.y), hovered);
            bool selected = g == gunSound;

            DrawRectangleRec(chip, Alpha(selected ? Fade(RED_MAIN, 0.22f) : Fade(BLACK, 0.55f), a));

            DrawRectangleLinesEx(
                chip, selected || hovered ? 2.0f : 1.0f,
                Alpha(selected ? RED_MAIN : MixColor(Color{55, 55, 55, 255}, RED_GLOW, hover), a)
            );

            DrawTextCentered(gunNames[g], chip.x + chip.width * 0.5f, chip.y + 12.0f, 15, Alpha(selected ? WHITE : MixColor(TEXT_GREY, WHITE, hover), a));

            if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            {
                ApplyGunSound(g);
                StartSoundPreview();
            }
        }
    }

    // Names the range you're looking at.
    if (customizeTab <= 1)
    {
        const char* label = customizeTab == 0
            ? TextFormat("%s", ranges[lastRange].name)
            : TextFormat("%s  -  %s", ranges[currentRange].name, shapeNames[targetShape]);

        DrawTextCentered(label, panelX + panelWidth + (width - panelX - panelWidth) * 0.5f, height - 56.0f, 22, Fade(WHITE, 0.9f));
    }

    if (RedButton("BACK", {contentX, backTop, contentWidth, 46.0f}))
    {
        SaveSettings();
        SetGameScreen(customizeReturn);
    }
}


// ============================================================
// WINDOW AND DISPLAY MODES
// ============================================================

static void EnablePerMonitorDpi()
{
    HMODULE user32 = GetModuleHandleA("user32.dll");

    if (!user32)
        return;

    auto setContext = (BOOL (WINAPI *)(void*))
        GetProcAddress(user32, "SetProcessDpiAwarenessContext");

    // -4 is PER_MONITOR_AWARE_V2. Stops Windows putting the
    // window on the wrong screen when the displays use different scaling.
    if (setContext)
        setContext((void*)(LONG_PTR)-4);
}

static int FindPrimaryMonitor()
{
    int count = GetMonitorCount();

    for (int i = 0; i < count; i++)
    {
        Vector2 position = GetMonitorPosition(i);

        // Main display (Windows monitor 1) is the one at (0, 0).
        // Raylib's monitor 0 is often your second screen.
        if (fabsf(position.x) < 1.0f && fabsf(position.y) < 1.0f)
            return i;
    }

    return 0;
}

// Applies the chosen display mode (windowed / windowed fullscreen / fullscreen).
//
// "Windowed fullscreen" is a borderless window the size of the screen. We build
// it ourselves instead of using raylib's own borderless mode, because raylib's
// version also forces the window to stay on top of EVERYTHING, which is why
// other apps couldn't be seen while the game was open.
void ApplyDisplayMode()
{
    bool playing = currentScreen == GAME;

    if (playing)
        EnableCursor();

    int monitor = FindPrimaryMonitor();
    Vector2 origin = GetMonitorPosition(monitor);
    int monitorWidth = GetMonitorWidth(monitor);
    int monitorHeight = GetMonitorHeight(monitor);

    // Leave any special mode first.
    if (IsWindowFullscreen())
        ToggleFullscreen();

    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
        ToggleBorderlessWindowed();

    ClearWindowState(FLAG_WINDOW_TOPMOST);
    ClearWindowState(FLAG_WINDOW_UNDECORATED);

    int width = std::min(resolutions[resolutionIndex].width, monitorWidth);
    int height = std::min(resolutions[resolutionIndex].height, monitorHeight);

    if (displayMode == DISPLAY_BORDERLESS)
    {
        SetWindowState(FLAG_WINDOW_UNDECORATED);
        SetWindowSize(monitorWidth, monitorHeight);
        SetWindowPosition((int)origin.x, (int)origin.y);
    }
    else
    {
        SetWindowSize(width, height);

        SetWindowPosition(
            (int)origin.x + (monitorWidth - width) / 2,
            (int)origin.y + (monitorHeight - height) / 2
        );

        if (displayMode == DISPLAY_FULLSCREEN)
            ToggleFullscreen();
    }

    if (playing)
    {
        DisableCursor();
        GetMouseDelta();
    }
}

// Startup: show the window on the main monitor, then apply the saved mode.
static void OpenWindowOnMainMonitor()
{
    int monitor = FindPrimaryMonitor();

    if (IsWindowFullscreen())
        ToggleFullscreen();

    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
        ToggleBorderlessWindowed();

    // Park a normal window on the main display first, so the chosen mode
    // uses that monitor instead of whichever one the cursor is on.
    SetWindowMonitor(monitor);

    ClearWindowState(FLAG_WINDOW_HIDDEN);
    SetWindowFocused();

    BeginDrawing();
    ClearBackground(BACKGROUND);
    EndDrawing();

    SetWindowMonitor(monitor);

    ApplyDisplayMode();

    SetWindowFocused();
}

// F11: quick switch between windowed and windowed fullscreen.
static void ToggleGameFullscreen()
{
    displayMode = displayMode == DISPLAY_WINDOWED
        ? DISPLAY_BORDERLESS
        : DISPLAY_WINDOWED;

    ApplyDisplayMode();
}


// ============================================================
// SETTINGS
// ============================================================

static const char* settingsTabNames[4] = {"GAMEPLAY", "DISPLAY", "AUDIO", "CROSSHAIR"};

static const char* displayModeNames[DISPLAY_COUNT] =
{
    "WINDOWED", "WINDOWED FULLSCREEN", "FULLSCREEN"
};

static const char* displayModeHints[DISPLAY_COUNT] =
{
    "A normal window you can move and resize",
    "Fills the screen, other apps still work (Alt+Tab)",
    "Exclusive fullscreen for the best performance"
};

static const char* graphicsNames[4] = {"LOW", "MEDIUM", "HIGH", "ULTRA"};

static float settingsLineX = -1.0f;
static float settingsLineWidth = 0.0f;
static float settingsTabTime = 0.0f;
static int settingsLastTab = -1;

// ---- row widgets -------------------------------------------------------------
static const float ROW_HEIGHT = 60.0f;
static const float SLIDER_ROW_HEIGHT = 72.0f;
static const float ROW_GAP = 10.0f;

// A row's rectangle plus how far its entrance animation has progressed.
struct RowSlot
{
    Rectangle row;
    float amount;
};

static void RowFrame(Rectangle row, float amount, float hover)
{
    DrawRectangleRec(row, Alpha(Fade(BLACK, 0.58f + 0.12f * hover), amount));

    DrawRectangleLinesEx(
        row, 1.0f,
        Alpha(MixColor(Color{46, 46, 54, 255}, RED_MAIN, hover), amount)
    );

    // Accent bar grows from the middle on hover.
    float barHeight = row.height * hover;

    DrawRectangle(
        (int)row.x, (int)(row.y + (row.height - barHeight) * 0.5f),
        3, (int)barHeight, Alpha(RED_MAIN, amount)
    );
}

static bool SettingToggle(
    const char* label, const char* hint, bool* value, RowSlot slot
)
{
    Rectangle row = slot.row;
    float amount = slot.amount;

    unsigned int key = UiKey(label, row.x, row.y);
    bool hovered = amount > 0.8f && CheckCollisionPointRec(GetMousePosition(), row);
    float hover = HoverAnim(key, hovered);

    RowFrame(row, amount, hover);

    DrawTextCustom(label, row.x + 20.0f, row.y + 10.0f, 17, Alpha(WHITE, amount));
    DrawTextCustom(hint, row.x + 20.0f, row.y + 34.0f, 12, Alpha(TEXT_GREY, amount));

    UiSwitch(
        *value,
        {row.x + row.width - 20.0f - 50.0f, row.y + (row.height - 26.0f) * 0.5f, 50.0f, 26.0f},
        key
    );

    if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        *value = !*value;
        return true;
    }

    return false;
}

static bool SettingSlider(
    const char* label,
    const char* hint,
    float* value,
    float minValue,
    float maxValue,
    const char* valueText,
    RowSlot slot
)
{
    Rectangle row = slot.row;
    float amount = slot.amount;

    bool hovered = amount > 0.8f && CheckCollisionPointRec(GetMousePosition(), row);
    float hover = HoverAnim(UiKey(label, row.x, row.y), hovered);

    RowFrame(row, amount, hover);

    DrawTextCustom(label, row.x + 20.0f, row.y + 10.0f, 17, Alpha(WHITE, amount));
    DrawTextCustom(hint, row.x + 20.0f, row.y + 32.0f, 12, Alpha(TEXT_GREY, amount));

    float pillWidth = MeasureCustomText(valueText, 15) + 24.0f;
    Rectangle pill = {row.x + row.width - 20.0f - pillWidth, row.y + 10.0f, pillWidth, 26.0f};

    DrawRectangleRounded(pill, 0.5f, 8, Alpha(Fade(RED_MAIN, 0.22f), amount));

    DrawTextCustom(
        valueText,
        pill.x + (pill.width - MeasureCustomText(valueText, 15)) * 0.5f,
        pill.y + 4.0f, 15, Alpha(RED_GLOW, amount)
    );

    return UiSlider(value, minValue, maxValue, {row.x + 20.0f, row.y + row.height - 20.0f, row.width - 40.0f, 6.0f});
}

// "<  VALUE  >" stepper. Returns -1 (previous), +1 (next) or 0.
static int SettingChoice(
    const char* label,
    const char* hint,
    const char* valueText,
    RowSlot slot
)
{
    Rectangle row = slot.row;
    float amount = slot.amount;

    Vector2 mouse = GetMousePosition();
    bool hovered = amount > 0.8f && CheckCollisionPointRec(mouse, row);
    float hover = HoverAnim(UiKey(label, row.x, row.y), hovered);

    RowFrame(row, amount, hover);

    DrawTextCustom(label, row.x + 20.0f, row.y + 10.0f, 17, Alpha(WHITE, amount));
    DrawTextCustom(hint, row.x + 20.0f, row.y + 34.0f, 12, Alpha(TEXT_GREY, amount));

    float boxWidth = std::max(170.0f, MeasureCustomText(valueText, 16) + 76.0f);
    Rectangle box = {row.x + row.width - 20.0f - boxWidth, row.y + (row.height - 34.0f) * 0.5f, boxWidth, 34.0f};

    DrawRectangleRounded(box, 0.3f, 8, Alpha(Fade(WHITE, 0.06f + 0.05f * hover), amount));

    Rectangle leftArrow = {box.x, box.y, 32.0f, box.height};
    Rectangle rightArrow = {box.x + box.width - 32.0f, box.y, 32.0f, box.height};

    bool overLeft = hovered && CheckCollisionPointRec(mouse, leftArrow);
    bool overRight = hovered && CheckCollisionPointRec(mouse, rightArrow);

    DrawTextCustom("<", leftArrow.x + 11.0f, box.y + 6.0f, 20, Alpha(overLeft ? WHITE : TEXT_GREY, amount));
    DrawTextCustom(">", rightArrow.x + 11.0f, box.y + 6.0f, 20, Alpha(overRight ? WHITE : TEXT_GREY, amount));

    DrawTextCentered(valueText, box.x + box.width * 0.5f, box.y + 8.0f, 16, Alpha(WHITE, amount));

    if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        return overLeft ? -1 : 1;

    return 0;
}

// A row that opens another screen.
static bool SettingLink(
    const char* label, const char* hint, const char* valueText, RowSlot slot
)
{
    Rectangle row = slot.row;
    float amount = slot.amount;

    bool hovered = amount > 0.8f && CheckCollisionPointRec(GetMousePosition(), row);
    float hover = HoverAnim(UiKey(label, row.x, row.y), hovered);

    RowFrame(row, amount, hover);

    DrawTextCustom(label, row.x + 20.0f, row.y + 10.0f, 17, Alpha(WHITE, amount));
    DrawTextCustom(hint, row.x + 20.0f, row.y + 34.0f, 12, Alpha(TEXT_GREY, amount));

    float arrowX = row.x + row.width - 40.0f + hover * 6.0f;

    DrawTextCustom(">", arrowX, row.y + (row.height - 24.0f) * 0.5f, 24, Alpha(MixColor(TEXT_GREY, RED_MAIN, hover), amount));

    DrawTextCustom(
        valueText,
        arrowX - 16.0f - MeasureCustomText(valueText, 15),
        row.y + (row.height - 15.0f) * 0.5f, 15,
        Alpha(RED_GLOW, amount)
    );

    return hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void SettingHeader(float x, float& y, const char* text, float amount)
{
    DrawTextCustom(text, x + 4.0f, y, 15, Alpha(RED_GLOW, amount));
    DrawRectangle((int)x + 4, (int)y + 24, (int)(34.0f * amount), 2, Alpha(RED_MAIN, amount));

    y += 38.0f;
}

static void Cycle(int& value, int direction, int count)
{
    value = (value + direction + count) % count;
}

void DrawSettings()
{
    DrawBackground();

    float deltaTime = std::min(GetFrameTime(), 0.05f);
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;

    if (screenTime < 0.03f)
        settingsLastTab = -1;

    if (settingsTab != settingsLastTab)
    {
        settingsTabTime = 0.0f;
        settingsLastTab = settingsTab;
    }

    settingsTabTime += deltaTime;

    auto reveal = [](int index)
    {
        return EaseOutCubic((settingsTabTime - 0.05f * index) / 0.35f);
    };

    float titleIntro = Intro(0.0f, 0.5f);

    DrawTextCentered("SETTINGS", cx, 18.0f - (1.0f - titleIntro) * 18.0f, 36, Alpha(RED_GLOW, titleIntro));

    DrawTextCentered(
        settingsReturn == PAUSED ? "CHANGES APPLY TO YOUR CURRENT SESSION" : "MAKE THE GAME YOURS",
        cx, 62.0f, 14, Alpha(TEXT_GREY, titleIntro)
    );

    // ---- tabs ----
    float tabPadding = 26.0f;
    float tabsWidth = 0.0f;

    for (int i = 0; i < 4; i++)
        tabsWidth += MeasureCustomText(settingsTabNames[i], 18) + tabPadding * 2.0f;

    float tabX = cx - tabsWidth * 0.5f;
    Vector2 mouse = GetMousePosition();

    for (int i = 0; i < 4; i++)
    {
        float textWidth = MeasureCustomText(settingsTabNames[i], 18);
        Rectangle tab = {tabX, 90.0f, textWidth + tabPadding * 2.0f, 40.0f};

        bool hovered = CheckCollisionPointRec(mouse, tab);
        float hover = HoverAnim(UiKey(settingsTabNames[i], tab.x, tab.y), hovered);
        bool active = i == settingsTab;

        DrawTextCustom(
            settingsTabNames[i],
            tab.x + tabPadding, tab.y + 8.0f - hover * 1.5f, 18,
            active ? WHITE : MixColor(TEXT_GREY, WHITE, hover)
        );

        if (active)
        {
            if (settingsLineX < 0.0f)
            {
                settingsLineX = tab.x + tabPadding;
                settingsLineWidth = textWidth;
            }

            float ease = std::min(1.0f, deltaTime * 14.0f);

            settingsLineX += (tab.x + tabPadding - settingsLineX) * ease;
            settingsLineWidth += (textWidth - settingsLineWidth) * ease;
        }

        if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            // The crosshair tab opens the full crosshair editor.
            if (i == 3)
                SetGameScreen(CROSSHAIR);
            else
                settingsTab = i;
        }

        tabX += tab.width;
    }

    DrawRectangle((int)settingsLineX, 126, (int)settingsLineWidth, 3, RED_MAIN);
    DrawRectangle((int)(cx - tabsWidth * 0.5f), 129, (int)tabsWidth, 1, Fade(WHITE, 0.10f));

    // ---- two columns ----
    float contentWidth = std::min(1040.0f, width - 64.0f);
    float columnGap = 32.0f;
    float columnWidth = (contentWidth - columnGap) / 2.0f;
    float leftX = cx - contentWidth / 2.0f;
    float rightX = leftX + columnWidth + columnGap;

    float yLeft = 152.0f;
    float yRight = 152.0f;
    int index = 0;

    auto place = [&](float x, float& y, float rowHeight) -> RowSlot
    {
        float amount = reveal(index++);

        Rectangle row = {x - (1.0f - amount) * 30.0f, y, columnWidth, rowHeight};

        y += rowHeight + ROW_GAP;

        return {row, amount};
    };

    if (settingsTab == 0)
    {
        // ================= GAMEPLAY =================
        SettingHeader(leftX, yLeft, "MOUSE", reveal(0));

        SettingSlider("HORIZONTAL SENSITIVITY", "How far the view turns left and right",
            &mouseSensitivity, 0.1f, 3.0f, TextFormat("%.2f", mouseSensitivity),
            place(leftX, yLeft, SLIDER_ROW_HEIGHT));

        SettingSlider("VERTICAL SENSITIVITY", "Up and down, relative to horizontal",
            &verticalSensitivityMultiplier, 0.1f, 1.5f, TextFormat("x%.2f", verticalSensitivityMultiplier),
            place(leftX, yLeft, SLIDER_ROW_HEIGHT));

        yLeft += 8.0f;
        SettingHeader(leftX, yLeft, "TARGETS", reveal(3));

        SettingToggle("MOVING TARGETS", "Targets drift around instead of staying still",
            &targetMovementEnabled, place(leftX, yLeft, ROW_HEIGHT));

        SettingSlider("MOVEMENT SPEED", "How fast moving targets travel",
            &targetMovementSpeed, 0.0f, 10.0f, TextFormat("%.1f", targetMovementSpeed),
            place(leftX, yLeft, SLIDER_ROW_HEIGHT));

        SettingSlider("TARGET SIZE", "Bigger is easier, smaller is a challenge",
            &targetRadius, 0.3f, 1.2f, TextFormat("%.2f", targetRadius),
            place(leftX, yLeft, SLIDER_ROW_HEIGHT));

        index = 1;
        SettingHeader(rightX, yRight, "SESSION", reveal(0));

        SettingToggle("TIMER", "Off gives endless practice with no high score",
            &timerEnabled, place(rightX, yRight, ROW_HEIGHT));

        int step = SettingChoice("SESSION LENGTH", "How long a timed run lasts",
            TextFormat("%.0f SECONDS", gameDuration),
            place(rightX, yRight, ROW_HEIGHT));

        if (step != 0)
            gameDuration = std::clamp(gameDuration + step * 30.0f, 30.0f, 180.0f);

        step = SettingChoice("DIFFICULTY", "Target size, speed and score bonus",
            difficultyNames[difficulty],
            place(rightX, yRight, ROW_HEIGHT));

        if (step != 0)
            Cycle(difficulty, step, 4);

        yRight += 8.0f;
        SettingHeader(rightX, yRight, "LOOK", reveal(4));

        if (SettingLink("SHOOTING RANGE", "Pick the 3D arena you play in",
                ranges[currentRange].name, place(rightX, yRight, ROW_HEIGHT)))
        {
            customizeTab = 0;
            customizeReturn = SETTINGS;
            SetGameScreen(CUSTOMIZE_SCREEN);
        }

        if (SettingLink("TARGET SHAPE AND COLOUR", "Change what targets look like",
                shapeNames[targetShape], place(rightX, yRight, ROW_HEIGHT)))
        {
            customizeTab = 1;
            customizeReturn = SETTINGS;
            SetGameScreen(CUSTOMIZE_SCREEN);
        }
    }
    else if (settingsTab == 1)
    {
        // ================= DISPLAY =================
        SettingHeader(leftX, yLeft, "WINDOW", reveal(0));

        int step = SettingChoice("DISPLAY MODE", displayModeHints[displayMode],
            displayModeNames[displayMode], place(leftX, yLeft, ROW_HEIGHT));

        if (step != 0)
        {
            Cycle(displayMode, step, DISPLAY_COUNT);
            ApplyDisplayMode();
        }

        step = SettingChoice(
            "RESOLUTION",
            displayMode == DISPLAY_BORDERLESS ? "Not used - fills your screen" : "Size of the window or screen",
            TextFormat("%i x %i", resolutions[resolutionIndex].width, resolutions[resolutionIndex].height),
            place(leftX, yLeft, ROW_HEIGHT)
        );

        if (step != 0)
        {
            Cycle(resolutionIndex, step, RESOLUTION_COUNT);
            ApplyDisplayMode();
        }

        yLeft += 6.0f;

        DrawTextCustom(
            "TIP: PRESS F11 TO SWITCH BETWEEN WINDOWED AND",
            leftX + 4.0f, yLeft, 12, Alpha(TEXT_GREY, reveal(2))
        );

        DrawTextCustom(
            "WINDOWED FULLSCREEN AT ANY TIME.",
            leftX + 4.0f, yLeft + 18.0f, 12, Alpha(TEXT_GREY, reveal(2))
        );

        index = 1;
        SettingHeader(rightX, yRight, "PERFORMANCE", reveal(0));

        step = SettingChoice("FPS LIMIT", "Cap the frame rate",
            TextFormat("%i FPS", fpsLimit),
            place(rightX, yRight, ROW_HEIGHT));

        if (step != 0)
        {
            const int limits[4] = {60, 120, 144, 240};
            int current = 2;

            for (int i = 0; i < 4; i++)
                if (limits[i] == fpsLimit)
                    current = i;

            Cycle(current, step, 4);
            fpsLimit = limits[current];
        }

        step = SettingChoice("GRAPHICS QUALITY", "Shape smoothness and menu effects",
            graphicsNames[graphicsQuality],
            place(rightX, yRight, ROW_HEIGHT));

        if (step != 0)
            Cycle(graphicsQuality, step, 4);

        SettingToggle("UNLIMITED FPS", "Ignore the limit (benchmark mode)",
            &benchmarkMode, place(rightX, yRight, ROW_HEIGHT));
    }
    else
    {
        // ================= AUDIO =================
        SettingHeader(leftX, yLeft, "VOLUME", reveal(0));

        SettingToggle("SOUND", "Turn every game sound on or off",
            &soundEnabled, place(leftX, yLeft, ROW_HEIGHT));

        SettingSlider("MASTER VOLUME", "Overall loudness",
            &masterVolume, 0.0f, 1.0f, TextFormat("%.0f%%", masterVolume * 100.0f),
            place(leftX, yLeft, SLIDER_ROW_HEIGHT));

        SettingToggle("SHOT SOUND", "A sound on every click",
            &shotSoundEnabled, place(leftX, yLeft, ROW_HEIGHT));

        index = 1;
        SettingHeader(rightX, yRight, "SOUND LIBRARY", reveal(0));

        if (SettingLink("SOUND PACK", "Hits, misses and combos",
                soundPackNames[soundPack], place(rightX, yRight, ROW_HEIGHT)))
        {
            customizeTab = 3;
            customizeReturn = SETTINGS;
            SetGameScreen(CUSTOMIZE_SCREEN);
        }

        if (SettingLink("GUN SOUND", "Choose how every shot sounds",
                gunNames[gunSound], place(rightX, yRight, ROW_HEIGHT)))
        {
            customizeTab = 3;
            customizeReturn = SETTINGS;
            SetGameScreen(CUSTOMIZE_SCREEN);
        }
    }

    // ---- bottom buttons ----
    float buttonWidth = 230.0f;
    float buttonY = height - 62.0f;

    if (RedButton("BACK", {cx - buttonWidth - 10.0f, buttonY, buttonWidth, 44.0f}))
        SetGameScreen(settingsReturn);

    if (settingsReturn == PAUSED)
    {
        if (RedButton("RESUME GAME", {cx + 10.0f, buttonY, buttonWidth, 44.0f}))
            SetGameScreen(GAME);
    }
    else if (RedButton("PLAY", {cx + 10.0f, buttonY, buttonWidth, 44.0f}))
    {
        StartGame();
    }
}


// ============================================================
// GAME UPDATE
// ============================================================

void UpdateGame()
{
    // Clamp so a long hitch (alt-tab, window drag) can't skip the whole run.
    float deltaTime = std::min(GetFrameTime(), 0.05f);

    if (IsKeyPressed(KEY_ESCAPE))
    {
        hitMarkerTimer = 0.0f;
        missFlashTimer = 0.0f;

        SetGameScreen(PAUSED);
        return;
    }

    UpdateCamera();
    UpdateParticles(deltaTime);
    UpdatePopups(deltaTime);
    UpdateGhosts(deltaTime);

    // Rolling score counter and hit pulse.
    displayScore += ((float)score - displayScore) * std::min(1.0f, deltaTime * 10.0f);

    if (fabsf((float)score - displayScore) < 0.5f)
        displayScore = (float)score;

    scoreBump = std::max(0.0f, scoreBump - deltaTime * 5.0f);

    hitMarkerTimer = std::max(0.0f, hitMarkerTimer - deltaTime);
    missFlashTimer = std::max(0.0f, missFlashTimer - deltaTime);
    comboPulse = std::max(0.0f, comboPulse - deltaTime * 3.0f);
    timeDeltaTimer = std::max(0.0f, timeDeltaTimer - deltaTime);
    goFlash = std::max(0.0f, goFlash - deltaTime);

    // Arena glow follows your combo smoothly.
    float glowTarget = (GetScoreMultiplier() - 1) / 7.0f;
    worldGlow += (glowTarget - worldGlow) * std::min(1.0f, deltaTime * 3.0f);

    // 3-2-1 countdown: you can look around but not shoot yet.
    if (countdown > 0.0f)
    {
        countdown -= deltaTime;

        int number = (int)ceilf(std::max(countdown, 0.0f));

        if (countdown > 0.0f && number != lastCountdownNumber)
        {
            lastCountdownNumber = number;
            PlaySfx(SND_BEEP);
        }

        if (countdown <= 0.0f)
        {
            countdown = 0.0f;
            goFlash = 0.7f;
            PlaySfx(SND_GO);

            int active = GetActiveTargetCount();

            for (int i = 0; i < active; i++)
                targets[i].age = 0.0f;
        }

        return;
    }

    sessionElapsed += deltaTime;

    UpdateTargets(deltaTime);

    if (currentMode == GM_TRACKING)
        UpdateTracking(deltaTime);
    else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        ShootTarget();

    if (TimedSession())
    {
        float previous = remainingTime;

        remainingTime -= deltaTime;

        // Tick in the last five seconds.
        if (remainingTime > 0.0f && remainingTime <= 5.0f &&
            ceilf(previous) != ceilf(remainingTime))
            PlaySfx(SND_TICK);

        if (remainingTime <= 0.0f)
        {
            remainingTime = 0.0f;
            FinishGame();
        }
    }
}

void DrawGame()
{
    ClearBackground(BLACK);

    DrawWorld();
    DrawEdgeGlow();

    // Faint red flash when you miss.
    if (missFlashTimer > 0.0f)
    {
        DrawRectangle(
            0, 0,
            GetScreenWidth(),
            GetScreenHeight(),
            Fade(RED_MAIN, missFlashTimer / 0.12f * 0.08f)
        );
    }

    DrawPopups();
    DrawCrosshair();
    DrawHUD();
    DrawCountdown();
}

// ============================================================
// PAUSE MENU
// ============================================================

void DrawPaused()
{
    DrawGame();

    float intro = Intro(0.0f, 0.3f);

    DrawRectangle(
        0, 0,
        GetScreenWidth(),
        GetScreenHeight(),
        Color{0, 0, 0, (unsigned char)(220.0f * intro)}
    );

    int centerX = GetScreenWidth() / 2;
    int centerY = GetScreenHeight() / 2;
    float slide = (1.0f - intro) * 24.0f;

    DrawTextCentered("GAME PAUSED", (float)centerX, (float)(centerY - 250) - slide, 38, Alpha(RED_GLOW, intro));

    DrawTextCentered(
        TextFormat("%s  -  %s", modeNames[currentMode], difficultyNames[difficulty]),
        (float)centerX, (float)(centerY - 200), 16, Alpha(TEXT_GREY, intro)
    );

    DrawTextCentered(
        TextFormat("SCORE: %i", score),
        (float)centerX, (float)(centerY - 168), 20, Alpha(WHITE, intro)
    );

    DrawTextCentered(
        TextFormat(
            currentMode == GM_TRACKING ? "ON TARGET: %.1f%%" : "ACCURACY: %.1f%%",
            GetAccuracy()
        ),
        (float)centerX, (float)(centerY - 138), 18, Alpha(TEXT_GREY, intro)
    );

    float buttonX = (float)(centerX - 160);
    float firstY = (float)(centerY - 95);
    const float step = 62.0f;

    if (RedButton("RESUME", {buttonX, firstY, 320, 50}))
        SetGameScreen(GAME);

    if (RedButton("RESTART  (R)", {buttonX, firstY + step, 320, 50}) ||
        IsKeyPressed(KEY_R))
    {
        StartGame();
        return;
    }

    // Settings open from here and come straight back to the pause menu.
    if (RedButton("SETTINGS", {buttonX, firstY + step * 2.0f, 320, 50}))
    {
        settingsReturn = PAUSED;
        SetGameScreen(SETTINGS);
        return;
    }

    if (RedButton("END SESSION", {buttonX, firstY + step * 3.0f, 320, 50}))
    {
        FinishGame();
        return;
    }

    if (RedButton("MAIN MENU", {buttonX, firstY + step * 4.0f, 320, 50}))
        SetGameScreen(MENU);

    DrawTextCentered(
        "PRESS ESC TO RESUME",
        (float)centerX, firstY + step * 4.0f + 74.0f, 14, Alpha(TEXT_GREY, intro)
    );
}

// ============================================================
// RESULTS
// ============================================================

static const char* GetGrade(Color* color)
{
    float rating;

    if (currentMode == GM_TRACKING)
    {
        float a = GetAccuracy();
        rating = a >= 85 ? 4 : a >= 70 ? 3 : a >= 55 ? 2 : a >= 40 ? 1 : 0;
    }
    else if (currentMode == GM_SURVIVAL)
    {
        float t = sessionElapsed;
        rating = t >= 120 ? 4 : t >= 90 ? 3 : t >= 65 ? 2 : t >= 45 ? 1 : 0;
    }
    else
    {
        float perMinute = sessionElapsed > 0.0f ? hits / sessionElapsed * 60.0f : 0.0f;
        float mix = GetAccuracy() * 0.65f + std::min(100.0f, perMinute / 1.1f) * 0.35f;

        rating = mix >= 90 ? 4 : mix >= 80 ? 3 : mix >= 68 ? 2 : mix >= 55 ? 1 : 0;
    }

    static const char* letters[5] = {"D", "C", "B", "A", "S"};
    static const Color colors[5] =
    {
        {130, 130, 130, 255}, {230, 230, 230, 255}, {90, 190, 255, 255},
        {90, 255, 130, 255}, {255, 205, 50, 255}
    };

    int index = (int)rating;
    *color = colors[index];

    return letters[index];
}

void DrawResults()
{
    DrawBackground();

    resultsTimer += GetFrameTime();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;
    float oy = std::max(0.0f, (height - 720.0f) * 0.3f);

    DrawTextCentered("SESSION COMPLETE", cx, 28 + oy, 34, RED_GLOW);

    DrawTextCentered(
        TextFormat(
            TimedSession() && currentMode != GM_SURVIVAL
                ? "%s  -  %s  -  %.0fs"
                : "%s  -  %s",
            modeNames[currentMode], difficultyNames[difficulty], gameDuration
        ),
        cx, 70 + oy, 15, TEXT_GREY
    );

    // ---- grade + score ----
    Color gradeColor;
    const char* grade = GetGrade(&gradeColor);

    // Grade pops in.
    float pop = std::min(1.0f, resultsTimer / 0.35f);
    float gradeSize = 110.0f * (0.6f + 0.4f * pop);

    DrawTextCentered(grade, cx - 280, 88 + oy, gradeSize, Fade(gradeColor, pop));
    DrawTextCentered("GRADE", cx - 280, 200 + oy, 13, TEXT_GREY);

    // The score rolls up from zero.
    int shownScore = (int)(score * EaseOutCubic((resultsTimer - 0.2f) / 1.0f));

    DrawTextCentered(TextFormat("%i", shownScore), cx + 40, 98 + oy, 64, WHITE);
    DrawTextCentered("SCORE", cx + 40, 168 + oy, 14, TEXT_GREY);

    if (newHighScore)
    {
        float pulse = 0.5f + 0.5f * sinf(resultsTimer * 6.0f);

        DrawTextCentered(
            "NEW HIGH SCORE!", cx + 40, 192 + oy, 22,
            MixColor(YELLOW, WHITE, pulse)
        );
    }
    else if (TimedSession() && previousBest > 0)
    {
        DrawTextCentered(
            TextFormat("BEST: %i  (%i TO GO)", previousBest, previousBest - score + 1),
            cx + 40, 194 + oy, 16, TEXT_GREY
        );
    }

    // ---- stat grid ----
    const char* labels[8];
    char values[8][32];
    int rows = 0;

    auto addRow = [&](const char* label, const char* fmt, double value)
    {
        labels[rows] = label;
        snprintf(values[rows], sizeof(values[rows]), fmt, value);
        rows++;
    };

    float avgHit = hits > 0 ? totalHitInterval / hits : 0.0f;
    float perMinute = sessionElapsed > 0.0f ? hits / sessionElapsed * 60.0f : 0.0f;

    if (currentMode == GM_TRACKING)
    {
        addRow("TIME ON TARGET", "%.1fs", trackOnTime);
        addRow("TOTAL TIME", "%.1fs", trackTotalTime);
        addRow("TRACKING ACCURACY", "%.1f%%", GetAccuracy());
        addRow("BEST LOCK", "%.1fs", bestTrackStreakTime);
        addRow("PEAK MULTIPLIER", "x%.0f", (double)std::min(1 + bestStreak / 5, 8));
        addRow("SCORE / SECOND", "%.0f", sessionElapsed > 0.0f ? score / sessionElapsed : 0.0f);
    }
    else
    {
        addRow("HITS", "%.0f", hits);
        addRow("MISSES", "%.0f", misses);
        addRow("ACCURACY", "%.1f%%", GetAccuracy());
        addRow("BEST STREAK", "%.0f", bestStreak);
        addRow("BULLSEYES", "%.0f", bullseyes);

        if (currentMode == GM_CLASSIC)
        {
            addRow("GOLD TARGETS", "%.0f", goldHits);
            addRow("DECOYS HIT", "%.0f", decoyHits);
        }
        else if (currentMode == GM_SURVIVAL)
        {
            addRow("TIME SURVIVED", "%.1fs", sessionElapsed);
            addRow("ESCAPED", "%.0f", escaped);
        }
        else
        {
            addRow("ESCAPED", "%.0f", escaped);
            addRow("HITS / MIN", "%.0f", perMinute);
        }

        if (rows < 8)
            addRow("AVG TIME / HIT", "%.2fs", avgHit);
    }

    float colWidth = std::min(300.0f, (width - 100.0f) / 2.0f);
    float gridLeft = cx - colWidth - 20.0f;
    float gridRight = cx + 20.0f;
    int perColumn = (rows + 1) / 2;

    for (int i = 0; i < rows; i++)
    {
        float x = i < perColumn ? gridLeft : gridRight;
        float y = 232.0f + oy + (i % perColumn) * 30.0f;

        // Rows slide in one after another.
        float rowAlpha = Clamp01((resultsTimer - 0.35f - i * 0.07f) / 0.25f);

        DrawStatRow(labels[i], values[i], x, y + (1.0f - rowAlpha) * 10.0f, colWidth, rowAlpha);
    }

    // ---- performance over time ----
    float graphTop = 232.0f + oy + perColumn * 30.0f + 14.0f;

    int buckets = std::clamp((int)ceilf(sessionElapsed / 5.0f), 1, GRAPH_BUCKETS);
    float maxActivity = 0.001f;

    for (int i = 0; i < buckets; i++)
        maxActivity = std::max(maxActivity, activityOverTime[i]);

    float graphWidth = std::min(620.0f, width - 120.0f);
    float barWidth = std::min(40.0f, graphWidth / buckets);
    float graphX = cx - barWidth * buckets / 2.0f;
    float graphHeight = 56.0f;

    DrawTextCentered("PERFORMANCE OVER TIME", cx, graphTop, 12, TEXT_GREY);

    for (int i = 0; i < buckets; i++)
    {
        float h = std::max(2.0f, activityOverTime[i] / maxActivity * graphHeight);
        bool peak = activityOverTime[i] >= maxActivity - 0.0001f;

        DrawRectangle(
            (int)(graphX + i * barWidth + 1),
            (int)(graphTop + 20 + graphHeight - h),
            (int)std::max(1.0f, barWidth - 2.0f),
            (int)h,
            peak ? RED_GLOW : RED_DARK
        );
    }

    // ---- XP and level ----
    float xpTop = graphTop + graphHeight + 36.0f;

    if (sessionCounted)
    {
        // Count the XP up so levelling feels earned.
        float t = std::clamp((resultsTimer - 0.4f) / 1.4f, 0.0f, 1.0f);
        float eased = 1.0f - (1.0f - t) * (1.0f - t);
        int shownXP = xpBefore + (int)(sessionXP * eased);

        int into = 0;
        int needed = 1;
        int shownLevel = GetLevelFromXP(shownXP, &into, &needed);

        DrawTextCentered(
            TextFormat("+%i XP", (int)(sessionXP * eased)),
            cx, xpTop, 26, GOLD_TARGET
        );

        DrawTextCentered(
            TextFormat("LEVEL %i  -  %s", shownLevel, GetRankTitle(shownLevel)),
            cx, xpTop + 32, 15, WHITE
        );

        float barW = std::min(520.0f, width - 140.0f);

        DrawRectangle((int)(cx - barW / 2), (int)(xpTop + 56), (int)barW, 12, Color{45, 45, 45, 255});

        DrawRectangle(
            (int)(cx - barW / 2), (int)(xpTop + 56),
            (int)(barW * std::clamp((float)into / needed, 0.0f, 1.0f)), 12,
            RED_MAIN
        );

        if (t >= 1.0f && levelAfter > levelBefore)
        {
            float pulse = 0.5f + 0.5f * sinf(resultsTimer * 7.0f);

            DrawTextCentered(
                TextFormat("LEVEL UP!  %i", levelAfter),
                cx + barW / 2 - 90, xpTop + 28, 22,
                MixColor(GOLD_TARGET, WHITE, pulse)
            );
        }

        // Breakdown, kept compact.
        char line[160];

        snprintf(
            line, sizeof(line), "SCORE +%i   ACCURACY +%i   STREAK +%i%s%s",
            xpScoreGain, xpAccuracyGain, xpStreakGain,
            xpBestGain > 0 ? "   NEW BEST +" : "",
            xpBestGain > 0 ? TextFormat("%i", xpBestGain) : ""
        );

        DrawTextCentered(line, cx, xpTop + 76, 13, TEXT_GREY);

        if (!TimedSession())
        {
            DrawTextCentered(
                "PRACTICE RUN - HALF XP, NO DAILY CHALLENGES",
                cx, xpTop + 94, 12, Color{110, 110, 110, 255}
            );
        }

        // Rewards worth shouting about.
        float noteY = xpTop + 114;
        int notes = 0;

        if (xpDailyGain > 0)
        {
            DrawTextCentered(
                TextFormat("DAILY BONUS  +%i XP   (DAY STREAK %i)", xpDailyGain, dayStreak),
                cx, noteY, 15, GOLD_TARGET
            );
            noteY += 22;
            notes++;
        }

        for (int i = 0; i < 3 && notes < 3; i++)
        {
            if (!dailyJustDone[i])
                continue;

            char text[80];
            DailyText(i, text, sizeof(text));

            DrawTextCentered(
                TextFormat("CHALLENGE COMPLETE: %s  +150", text),
                cx, noteY, 14, GREEN
            );

            noteY += 22;
            notes++;
        }

        for (int i = 0; i < ACH_COUNT && notes < 3; i++)
        {
            if (!achievementsNew[i])
                continue;

            DrawTextCentered(
                TextFormat("ACHIEVEMENT UNLOCKED: %s  +100", achievementNames[i]),
                cx, noteY, 15, RED_GLOW
            );

            noteY += 22;
            notes++;
        }
    }
    else
    {
        DrawTextCentered(
            "SESSION TOO SHORT TO EARN XP (10s MINIMUM)",
            cx, xpTop + 10, 15, TEXT_GREY
        );
    }

    // ---- buttons ----
    float buttonWidth = std::min(220.0f, (width - 80.0f) / 3.0f - 10.0f);
    float buttonY = std::max(height - 75.0f, xpTop + 150.0f);
    float spacing = buttonWidth + 15.0f;

    if (RedButton("PLAY AGAIN  (R)", {cx - spacing - buttonWidth / 2, buttonY, buttonWidth, 50}) ||
        (inputLockTimer <= 0.0f && (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER))))
    {
        StartGame();
        return;
    }

    if (RedButton("CHANGE MODE", {cx - buttonWidth / 2, buttonY, buttonWidth, 50}))
        SetGameScreen(MODE_SELECT);

    if (RedButton("MAIN MENU", {cx + spacing - buttonWidth / 2, buttonY, buttonWidth, 50}))
        SetGameScreen(MENU);
}


// ============================================================
// MAIN
// ============================================================

int main()
{
    SetRandomSeed((unsigned int)time(nullptr));

    LoadSettings();
    ApplyTheme(currentTheme);
    RebuildTargetPalettes();
    BuildShapePolygons();
    BuildCrosshairLibrary();
    ResolveSelectedCrosshair();

    if (menuFollowsRange)
        ApplyTheme(currentRange);

    RefreshDaily();

    EnablePerMonitorDpi();

    SetConfigFlags(
        FLAG_MSAA_4X_HINT |
        FLAG_WINDOW_RESIZABLE |
        FLAG_WINDOW_HIDDEN
    );

    InitWindow(
        resolutions[resolutionIndex].width,
        resolutions[resolutionIndex].height,
        "Aim Trainer 3D"
    );

    SetExitKey(KEY_NULL);
    SetWindowMinSize(960, 720);

    OpenWindowOnMainMonitor();

    SetTargetFPS(fpsLimit);

    LoadGameFont();
    LoadGameSounds();
    InitializeStars();
    InitializeTargets();

    camera.position = {0.0f, 2.0f, 0.0f};
    camera.target = {0.0f, 2.0f, -20.0f};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 75.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    while (!WindowShouldClose() && !shouldExit)
    {
        if (IsKeyPressed(KEY_F11))
            ToggleGameFullscreen();

        if (benchmarkMode)
            SetTargetFPS(0);
        else
            SetTargetFPS(fpsLimit);

        if (audioReady)
            SetMasterVolume(masterVolume);

        inputLockTimer = std::max(0.0f, inputLockTimer - GetFrameTime());

        // Clamped so a slow first frame (loading) can't skip the intro animations.
        screenTime += std::min(GetFrameTime(), 0.05f);

        // Daily challenges roll over at midnight even if the game stays open.
        if (dailyDoneDay != GetToday() && currentScreen != GAME)
            RefreshDaily();

        // Alt-Tabbing away mid-run pauses instead of losing your streak.
        if (currentScreen == GAME && !IsWindowFocused())
            SetGameScreen(PAUSED);

        if (currentScreen == GAME)
        {
            UpdateGame();
        }
        else if (IsKeyPressed(KEY_ESCAPE))
        {
            // ESC works as "back" everywhere.
            if (currentScreen == PAUSED)
                SetGameScreen(GAME);
            else if (currentScreen == SETTINGS)
                SetGameScreen(settingsReturn);
            else if (currentScreen == CUSTOMIZE_SCREEN)
                SetGameScreen(customizeReturn);
            else if (currentScreen == RESULTS ||
                     currentScreen == MODE_SELECT ||
                     currentScreen == PROFILE_SCREEN)
                SetGameScreen(MENU);
            else if (currentScreen == CROSSHAIR)
                SetGameScreen(SETTINGS);
        }

        BeginDrawing();

        switch (currentScreen)
        {
            case MENU:
                DrawMenu();
                break;

            case MODE_SELECT:
                DrawModeSelect();
                break;

            case SETTINGS:
                DrawSettings();
                break;

            case CROSSHAIR:
                DrawCrosshairScreen();
                break;

            case PROFILE_SCREEN:
                DrawProfile();
                break;

            case CUSTOMIZE_SCREEN:
                DrawCustomize();
                break;

            case GAME:
                DrawGame();
                break;

            case PAUSED:
                DrawPaused();
                break;

            case RESULTS:
                DrawResults();
                break;
        }

        // Every screen fades in from black (except pausing and resuming).
        if (screenFade && screenTime < 0.30f)
        {
            DrawRectangle(
                0, 0, GetScreenWidth(), GetScreenHeight(),
                Fade(BLACK, 1.0f - EaseOutCubic(screenTime / 0.30f))
            );
        }

        EndDrawing();
    }

    EnableCursor();

    SaveSettings();
    UnloadGameSounds();

    if (customFontLoaded)
        UnloadFont(gameFont);

    CloseWindow();

    return 0;
}
