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
};

struct HitGhost
{
    Vector3 position;
    float radius;
    float age;
    int type;
};

const int TARGET_COUNT = 6;
const int THEME_COUNT = 6;
const int RANGE_COUNT = 8;
const int MAX_GHOSTS = 10;
const int SOUND_PACKS = 5;
const int VOICES = 3;
const int CROSSHAIR_COUNT = 120;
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
    {1600, 900},
    {1920, 1080}
};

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
    SHAPE_COUNT
};

// Menu themes. They restyle the menus and the UI accent colour. The 3D
// shooting range is chosen separately (see ranges below).
const Theme themes[THEME_COUNT] =
{
    {   // 0 - the original look
        "CRIMSON", "Classic dark menu with red accents",
        Color{255, 32, 32, 255}, Color{255, 69, 69, 255}, Color{90, 0, 0, 255},
        Color{5, 5, 5, 255}, Color{5, 5, 5, 255},
        Color{255, 255, 255, 255}, 1, 1.0f, 0
    },
    {   // 1 - synthwave
        "NEON GRID", "Synthwave sunset with a glowing grid floor",
        Color{255, 60, 200, 255}, Color{255, 120, 225, 255}, Color{110, 10, 90, 255},
        Color{12, 0, 34, 255}, Color{48, 4, 72, 255},
        Color{210, 170, 255, 255}, 1, 0.55f, 1
    },
    {   // 2 - minimal, zero distractions
        "VOID", "Minimal and dark, nothing to distract you",
        Color{90, 150, 255, 255}, Color{140, 185, 255, 255}, Color{20, 40, 90, 255},
        Color{3, 3, 5, 255}, Color{9, 9, 14, 255},
        Color{255, 255, 255, 255}, 0, 1.0f, 3
    },
    {   // 3 - icy
        "ARCTIC", "Cool blue menu with drifting snow",
        Color{70, 200, 255, 255}, Color{130, 225, 255, 255}, Color{10, 70, 100, 255},
        Color{8, 22, 40, 255}, Color{24, 62, 96, 255},
        Color{255, 255, 255, 255}, 3, 1.0f, 0
    },
    {   // 4 - hacker green
        "TOXIC", "Green digital rain",
        Color{60, 255, 110, 255}, Color{130, 255, 160, 255}, Color{0, 80, 30, 255},
        Color{0, 6, 2, 255}, Color{2, 26, 10, 255},
        Color{80, 255, 130, 255}, 2, 1.0f, 0
    },
    {   // 5 - warm dusk
        "SUNSET", "Warm purple dusk with a setting sun",
        Color{255, 150, 60, 255}, Color{255, 195, 110, 255}, Color{110, 45, 10, 255},
        Color{16, 6, 40, 255}, Color{40, 12, 54, 255},
        Color{255, 220, 200, 255}, 1, 0.5f, 2
    }
};

// Shooting ranges: the actual 3D arena. Targets keep their own colours in all of them.
const Range ranges[RANGE_COUNT] =
{
    {   // 0 - the original indoor hall
        "CLASSIC HALL", "The original arena with red lights",
        Color{20, 20, 20, 255}, Color{25, 25, 25, 255}, Color{34, 34, 34, 255},
        Color{11, 11, 11, 255}, Color{25, 25, 25, 255},
        Color{200, 28, 28, 255}, Color{255, 95, 95, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, false, false, false, false, false
    },
    {   // 1
        "NEON GRID", "Glowing grid floor and a synthwave sun",
        Color{14, 6, 30, 255}, Color{22, 10, 48, 255}, Color{32, 14, 66, 255},
        Color{8, 4, 22, 255}, Color{20, 8, 44, 255},
        Color{0, 200, 255, 255}, Color{130, 240, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, true, true, false, false, false
    },
    {   // 2
        "VOID", "Minimal dark room, zero distractions",
        Color{10, 10, 12, 255}, Color{12, 12, 15, 255}, Color{16, 16, 20, 255},
        Color{6, 6, 8, 255}, Color{10, 10, 13, 255},
        Color{50, 90, 170, 255}, Color{130, 175, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, false, false, false
    },
    {   // 3
        "ARCTIC BASE", "Cold blue facility with falling snow",
        Color{52, 68, 84, 255}, Color{70, 90, 112, 255}, Color{88, 110, 134, 255},
        Color{40, 54, 70, 255}, Color{66, 86, 108, 255},
        Color{150, 225, 255, 255}, Color{235, 250, 255, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, true, false, false, false, true, false
    },
    {   // 4
        "DATA CENTER", "Dark server hall with glowing green columns",
        Color{8, 16, 10, 255}, Color{10, 22, 14, 255}, Color{14, 30, 18, 255},
        Color{4, 10, 6, 255}, Color{8, 18, 12, 255},
        Color{0, 200, 70, 255}, Color{140, 255, 170, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        0, false, false, false, true, false, false
    },
    {   // 5 - outdoor
        "DESERT DUSK", "Open range at sunset with distant mountains",
        Color{104, 62, 48, 255}, Color{84, 48, 44, 255}, Color{58, 26, 60, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{255, 170, 90, 255}, Color{255, 215, 140, 255},
        Color{28, 12, 62, 255}, Color{255, 132, 72, 255},
        1, false, false, false, false, false, false
    },
    {   // 6 - outdoor, bright
        "OPEN FIELD", "Sunny outdoor range with grass and clouds",
        Color{62, 112, 58, 255}, Color{96, 74, 54, 255}, Color{96, 124, 156, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{240, 240, 240, 255}, Color{255, 255, 200, 255},
        Color{64, 124, 214, 255}, Color{196, 228, 252, 255},
        1, false, false, false, false, false, true
    },
    {   // 7 - space
        "COSMOS", "Floating platform in deep space with a ringed planet",
        Color{20, 22, 34, 255}, Color{14, 14, 24, 255}, Color{56, 96, 176, 255},
        Color{0, 0, 0, 255}, Color{0, 0, 0, 255},
        Color{120, 80, 255, 255}, Color{205, 175, 255, 255},
        Color{1, 1, 6, 255}, Color{14, 8, 36, 255},
        2, false, false, false, false, false, false
    }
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

int selectedCrosshair = 1;
int crosshairPage = 0;
int crosshairColorIndex = 0;

float crosshairSize = 1.0f;
float crosshairThickness = 2.0f;
float crosshairGap = 6.0f;

bool fullscreen = false;
int resolutionIndex = 1;

Color crosshairColors[] =
{
    WHITE,
    RED_MAIN,
    GREEN,
    SKYBLUE,
    YELLOW,
    MAGENTA
};

const char* crosshairColorNames[] =
{
    "WHITE", "RED", "GREEN", "CYAN", "YELLOW", "PURPLE"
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

    if (theme.scene == 1)
        DrawNeonScene(width, height, theme);
    else if (theme.scene == 2)
        DrawSunsetScene(width, height, theme);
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
    fprintf(file, "resolutionIndex %d\n", resolutionIndex);
    fprintf(file, "soundEnabled %d\n", soundEnabled ? 1 : 0);
    fprintf(file, "masterVolume %f\n", masterVolume);
    fprintf(file, "selectedCrosshair %d\n", selectedCrosshair);
    fprintf(file, "crosshairColorIndex %d\n", crosshairColorIndex);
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
            resolutionIndex = whole;
        else if (strcmp(key, "soundEnabled") == 0)
            soundEnabled = value > 0.5f;
        else if (strcmp(key, "masterVolume") == 0)
            masterVolume = value;
        else if (strcmp(key, "selectedCrosshair") == 0)
            selectedCrosshair = whole;
        else if (strcmp(key, "crosshairColorIndex") == 0)
            crosshairColorIndex = whole;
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
    resolutionIndex = std::clamp(resolutionIndex, 0, 2);
    selectedCrosshair = std::clamp(selectedCrosshair, 0, CROSSHAIR_COUNT);
    crosshairColorIndex = std::clamp(crosshairColorIndex, 0, 5);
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

static void UnloadPackSounds()
{
    for (int id = 0; id < SND_TOTAL; id++)
    {
        if (sfx[id][0].frameCount == 0)
            continue;

        // Aliases must go before the sound that owns the sample data.
        for (int v = 1; v < VOICES; v++)
            UnloadSoundAlias(sfx[id][v]);

        UnloadSound(sfx[id][0]);

        for (int v = 0; v < VOICES; v++)
            sfx[id][v] = Sound{};
    }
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
    "CIRCLE", "SQUARE", "DIAMOND", "HEXAGON", "ORB"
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

// ---- hit detection ------------------------------------------------------
// Each shape has its own hit area. The result is 0 at the centre and 1 at
// the edge, so the same number drives hits and bullseyes.
static float ShapeMetric(int shape, float dx, float dy, float r)
{
    dx = fabsf(dx);
    dy = fabsf(dy);

    switch (shape)
    {
        case SHAPE_SQUARE:
            return std::max(dx, dy) / (r * 0.886f);

        case SHAPE_DIAMOND:
            return (dx + dy) / (r * 1.25f);

        case SHAPE_HEXAGON:
        {
            float apothem = r * 1.1f * 0.8660254f;

            return std::max(dy, dx * 0.8660254f + dy * 0.5f) / apothem;
        }

        default:
            return sqrtf(dx * dx + dy * dy) / r;
    }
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

static void ShapeGeometry(
    int shape,
    int segments,
    int* sides,
    float* startAngle,
    float* radiusScale
)
{
    switch (shape)
    {
        case SHAPE_SQUARE:
            *sides = 4; *startAngle = PI / 4.0f; *radiusScale = 1.2531f;
            break;

        case SHAPE_DIAMOND:
            *sides = 4; *startAngle = 0.0f; *radiusScale = 1.25f;
            break;

        case SHAPE_HEXAGON:
            *sides = 6; *startAngle = 0.0f; *radiusScale = 1.1f;
            break;

        default:
            *sides = segments; *startAngle = 0.0f; *radiusScale = 1.0f;
            break;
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
    int sides;
    float start;
    float scale;

    ShapeGeometry(shape, segments, &sides, &start, &scale);

    DrawPolygon3D(center, radius * scale, sides, start, color);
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
void DrawTargetShape2D(
    Vector2 c,
    float r,
    int shape,
    const TargetPalette& palette,
    float alpha
)
{
    auto tint = [alpha](Color col) { return alpha >= 0.999f ? col : Fade(col, alpha); };

    int sides = 40;
    float rotation = 0.0f;
    float scale = 1.0f;

    if (shape == SHAPE_SQUARE) { sides = 4; rotation = 45.0f; scale = 1.2531f; }
    else if (shape == SHAPE_DIAMOND) { sides = 4; rotation = 0.0f; scale = 1.25f; }
    else if (shape == SHAPE_HEXAGON) { sides = 6; rotation = 0.0f; scale = 1.1f; }

    if (shape == SHAPE_ORB)
    {
        DrawPoly(c, sides, r + 2.0f, 0.0f, tint(palette.outer));
        DrawPoly(c, sides, r * 0.98f, 0.0f, tint(MixColor(palette.ring, BLACK, 0.45f)));
        DrawPoly({c.x - r * 0.07f, c.y - r * 0.09f}, sides, r * 0.86f, 0.0f, tint(palette.ring));
        DrawPoly({c.x - r * 0.16f, c.y - r * 0.20f}, sides, r * 0.60f, 0.0f, tint(palette.core));
        DrawPoly({c.x - r * 0.27f, c.y - r * 0.30f}, sides, r * 0.32f, 0.0f, tint(MixColor(palette.core, palette.dot, 0.5f)));
        DrawPoly({c.x - r * 0.34f, c.y - r * 0.38f}, 16, r * 0.12f, 0.0f, tint(palette.dot));
        return;
    }

    DrawPoly(c, sides, (r + 2.0f) * scale, rotation, tint(palette.outer));
    DrawPoly(c, sides, r * 0.78f * scale, rotation, tint(palette.ring));
    DrawPoly(c, sides, r * 0.50f * scale, rotation, tint(palette.inner));
    DrawPoly(c, sides, r * 0.23f * scale, rotation, tint(palette.core));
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
// CROSSHAIR SYSTEM
// ============================================================

void DrawCrosshairShape(
    int style,
    float centerX,
    float centerY,
    float scale,
    float thickness,
    float gap,
    Color color
)
{
    if (style == 0)
        return;

    int type = (style - 1) % 12;

    float length = 8.0f * scale;
    float g = gap * scale;
    float t = thickness;

    if (type == 0)
    {
        DrawLineEx({centerX - g - length, centerY},
                   {centerX - g, centerY}, t, color);

        DrawLineEx({centerX + g, centerY},
                   {centerX + g + length, centerY}, t, color);

        DrawLineEx({centerX, centerY - g - length},
                   {centerX, centerY - g}, t, color);

        DrawLineEx({centerX, centerY + g},
                   {centerX, centerY + g + length}, t, color);
    }
    else if (type == 1)
    {
        DrawCircleV({centerX, centerY}, 3.0f * scale, color);
    }
    else if (type == 2)
    {
        DrawCircleLines((int)centerX, (int)centerY, 9.0f * scale, color);
    }
    else if (type == 3)
    {
        DrawLineEx({centerX - length, centerY},
                   {centerX + length, centerY}, t, color);

        DrawLineEx({centerX, centerY - length},
                   {centerX, centerY + length}, t, color);
    }
    else if (type == 4)
    {
        DrawLineEx({centerX - length, centerY - length},
                   {centerX - g, centerY - g}, t, color);

        DrawLineEx({centerX + length, centerY - length},
                   {centerX + g, centerY - g}, t, color);

        DrawLineEx({centerX - length, centerY + length},
                   {centerX - g, centerY + g}, t, color);

        DrawLineEx({centerX + length, centerY + length},
                   {centerX + g, centerY + g}, t, color);
    }
    else if (type == 5)
    {
        DrawLineEx({centerX - length, centerY - g},
                   {centerX + length, centerY - g}, t, color);

        DrawLineEx({centerX, centerY - g},
                   {centerX, centerY + length}, t, color);
    }
    else if (type == 6)
    {
        DrawCircleLines((int)centerX, (int)centerY, 12.0f * scale, color);
        DrawCircleV({centerX, centerY}, 2.0f * scale, color);
    }
    else if (type == 7)
    {
        DrawLineEx({centerX - length, centerY},
                   {centerX - g, centerY}, t, color);

        DrawLineEx({centerX + g, centerY},
                   {centerX + length, centerY}, t, color);

        DrawCircleV({centerX, centerY}, 2.0f * scale, color);
    }
    else if (type == 8)
    {
        DrawLineEx({centerX - length, centerY - length},
                   {centerX - g, centerY - g}, t, color);

        DrawLineEx({centerX + length, centerY - length},
                   {centerX + g, centerY - g}, t, color);

        DrawLineEx({centerX, centerY + g},
                   {centerX, centerY + length}, t, color);
    }
    else if (type == 9)
    {
        DrawRectangle(
            (int)(centerX - 2 * scale),
            (int)(centerY - 2 * scale),
            (int)(4 * scale),
            (int)(4 * scale),
            color
        );
    }
    else if (type == 10)
    {
        DrawLineEx({centerX - length, centerY},
                   {centerX - g, centerY}, t, color);

        DrawLineEx({centerX + g, centerY},
                   {centerX + length, centerY}, t, color);

        DrawLineEx({centerX, centerY - length},
                   {centerX, centerY - g}, t, color);
    }
    else
    {
        DrawCircleLines((int)centerX, (int)centerY, 5.0f * scale, color);

        DrawLineEx({centerX - length, centerY},
                   {centerX - 6 * scale, centerY}, t, color);

        DrawLineEx({centerX + 6 * scale, centerY},
                   {centerX + length, centerY}, t, color);
    }
}

// Designs 1-12 are the base shapes. Designs 13-120 reuse those shapes
// with a variant (centre dot, outline, bigger, smaller, wider gap) so
// every one of the 120 designs actually looks different.
void DrawCrosshairPattern(
    int style,
    float centerX,
    float centerY,
    float scale,
    float thickness,
    float gap,
    Color color
)
{
    if (style == 0)
        return;

    int variant = ((style - 1) / 12) % 10;

    bool dot =
        variant == 1 || variant == 3 || variant == 5 || variant == 9;

    bool outline =
        variant == 2 || variant == 3 || variant == 7;

    if (variant == 4 || variant == 5)
        scale *= 1.35f;
    else if (variant == 6 || variant == 7)
        scale *= 0.7f;

    if (variant == 8 || variant == 9)
        gap += 4.0f;

    if (outline)
    {
        const Color shadow = {0, 0, 0, 200};

        const float offsets[4][2] =
        {
            {-1.0f, 0.0f},
            {1.0f, 0.0f},
            {0.0f, -1.0f},
            {0.0f, 1.0f}
        };

        for (int k = 0; k < 4; k++)
        {
            DrawCrosshairShape(
                style,
                centerX + offsets[k][0],
                centerY + offsets[k][1],
                scale,
                thickness + 1.0f,
                gap,
                shadow
            );
        }
    }

    DrawCrosshairShape(
        style, centerX, centerY, scale, thickness, gap, color
    );

    if (dot)
        DrawCircleV({centerX, centerY}, 1.6f * scale, color);
}

void DrawCrosshair()
{
    float centerX = GetScreenWidth() / 2.0f;
    float centerY = GetScreenHeight() / 2.0f;

    DrawCrosshairPattern(
        selectedCrosshair,
        centerX,
        centerY,
        crosshairSize,
        crosshairThickness,
        crosshairGap,
        crosshairColors[crosshairColorIndex]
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

void DrawCrosshairPreview(
    int style,
    float x,
    float y,
    float scale,
    Color color
)
{
    DrawCrosshairPattern(style, x, y, scale, 2.0f, 5.0f, color);
}


// ============================================================
// CROSSHAIR MENU
// ============================================================

void DrawCrosshairScreen()
{
    DrawBackground();

    DrawTextCustom(
        "CROSSHAIR CUSTOMIZATION",
        45, 35, 32, RED_GLOW
    );

    DrawTextCustom(
        "SELECT YOUR CROSSHAIR",
        45, 82, 16, TEXT_GREY
    );

    int startX = 65;
    int startY = 155;

    for (int i = 0; i < 20; i++)
    {
        int style = crosshairPage * 20 + i;

        if (style >= CROSSHAIR_COUNT)
            break;

        int column = i % 5;
        int row = i / 5;

        float x = startX + column * 155;
        float y = startY + row * 105;

        Rectangle cell = {x, y, 135, 82};

        bool hovered = CheckCollisionPointRec(
            GetMousePosition(),
            cell
        );

        bool selected = selectedCrosshair == style + 1;

        Color border = selected
            ? RED_GLOW
            : Color{65, 65, 65, 255};

        if (hovered)
            border = RED_MAIN;

        DrawRectangle(
            (int)x, (int)y, 135, 82,
            Color{12, 12, 12, 255}
        );

        DrawRectangleLinesEx(
            cell,
            selected ? 2.5f : 1.0f,
            border
        );

        DrawCrosshairPreview(
            style + 1,
            x + 67,
            y + 34,
            0.85f,
            crosshairColors[crosshairColorIndex]
        );

        DrawTextCustom(
            TextFormat("DESIGN %03i", style + 1),
            x + 27, y + 65, 11,
            selected ? RED_GLOW : TEXT_GREY
        );

        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            selectedCrosshair = style + 1;
    }

    if (RedButton("PREVIOUS", {45, 600, 120, 40}))
    {
        crosshairPage--;

        if (crosshairPage < 0)
            crosshairPage = 5;
    }

    if (RedButton("NEXT", {185, 600, 120, 40}))
    {
        crosshairPage++;

        if (crosshairPage > 5)
            crosshairPage = 0;
    }

    DrawTextCustom(
        TextFormat("PAGE %i / 6", crosshairPage + 1),
        335, 610, 17, TEXT_WHITE
    );

    DrawTextCustom(
        TextFormat("SELECTED: %03i", selectedCrosshair),
        500, 610, 17, RED_GLOW
    );

    DrawTextCustom("PREVIEW", 900, 145, 18, TEXT_WHITE);

    DrawRectangle(875, 175, 220, 160, PANEL);
    DrawRectangleLines(875, 175, 220, 160, RED_DARK);

    DrawCrosshairPreview(
        selectedCrosshair,
        985, 255,
        1.5f,
        crosshairColors[crosshairColorIndex]
    );

    if (RedButton(
        TextFormat("COLOR: %s", crosshairColorNames[crosshairColorIndex]),
        {880, 370, 210, 42}
    ))
    {
        crosshairColorIndex++;

        if (crosshairColorIndex > 5)
            crosshairColorIndex = 0;
    }

    DrawSlider(
        "Crosshair size",
        &crosshairSize,
        0.5f, 2.5f,
        {880, 465, 210, 10}
    );

    DrawSlider(
        "Thickness",
        &crosshairThickness,
        1.0f, 6.0f,
        {880, 535, 210, 10}
    );

    DrawSlider(
        "Gap",
        &crosshairGap,
        0.0f, 15.0f,
        {880, 605, 210, 10}
    );

    if (RedButton("TURN OFF", {45, 660, 150, 40}))
        selectedCrosshair = 0;

    if (RedButton("BACK", {215, 660, 150, 40}))
        SetGameScreen(SETTINGS);
}


// ============================================================
// GAME WORLD (shooting ranges)
// ============================================================

static float Hash01(float x)
{
    float s = sinf(x * 12.9898f) * 43758.5453f;
    return s - floorf(s);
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

    // Distant mountains (low-poly cones).
    for (int i = 0; i < 10; i++)
    {
        float h = 16.0f + Hash01(i * 7.1f) * 34.0f;
        float x = -170.0f + i * 38.0f + Hash01(i * 3.3f) * 12.0f;
        float z = -110.0f - Hash01(i * 5.9f) * 20.0f;

        Color m = MixColor(range.panel, range.skyHorizon, 0.18f + 0.25f * Hash01(i * 2.2f));

        DrawCylinderEx({x, -1.0f, z}, {x, -1.0f + h, z}, h * 1.15f, 0.0f, 5, m);
    }

    // The sun: high and bright by day, low and orange at dusk.
    if (range.clouds)
        DrawSphere({50.0f, 75.0f, -140.0f}, 8.0f, range.stripPeak);
    else
        DrawSphere({30.0f, 22.0f, -138.0f}, 12.0f, range.stripPeak);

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

    // Stars scattered all around.
    for (int i = 0; i < 160; i++)
    {
        float theta = Hash01(i * 3.0f + 1.0f) * 2.0f * PI;
        float phi = acosf(1.0f - 2.0f * Hash01(i * 3.0f + 2.0f));
        float size = 0.5f + Hash01(i * 3.0f + 3.0f) * 0.9f;

        float twinkle = 0.55f + 0.45f * sinf(time * (1.0f + Hash01((float)i)) * 2.0f + i);

        DrawCubeV(
            {120.0f * sinf(phi) * cosf(theta),
             2.0f + 120.0f * cosf(phi),
             120.0f * sinf(phi) * sinf(theta)},
            {size, size, size},
            Fade(WHITE, twinkle)
        );
    }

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
            else if (i == 2) SetGameScreen(CUSTOMIZE_SCREEN);
            else if (i == 3) SetGameScreen(SETTINGS);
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

    DrawTextCustom("VERSION 3.2", 24.0f, height - 30.0f, 12, Alpha(TEXT_GREY, 0.7f));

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

void DrawProfile()
{
    DrawBackground();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;

    DrawTextCentered("PROFILE", cx, 22, 36, RED_GLOW);
    DrawTextCentered("YOUR PROGRESS", cx, 65, 15, TEXT_GREY);

    float colWidth = std::min(430.0f, (width - 120.0f) / 2.0f);
    float leftX = cx - colWidth - 30.0f;
    float rightX = cx + 30.0f;

    // ---- left: rank + lifetime stats ----
    int into = 0;
    int needed = 1;
    int level = GetLevelFromXP(totalXP, &into, &needed);

    DrawTextCustom("RANK", leftX, 108, 23, RED_GLOW);
    DrawRectangle((int)leftX, 140, (int)colWidth, 1, RED_DARK);

    DrawTextCustom(TextFormat("LEVEL %i", level), leftX, 152, 44, WHITE);
    DrawTextCustom(GetRankTitle(level), leftX, 204, 20, RED_MAIN);

    float fill = std::clamp((float)into / (float)needed, 0.0f, 1.0f);

    DrawRectangle((int)leftX, 238, (int)colWidth, 12, Color{45, 45, 45, 255});
    DrawRectangle((int)leftX, 238, (int)(colWidth * fill), 12, RED_MAIN);

    DrawTextCustom(
        TextFormat("%i / %i XP  -  %i TOTAL", into, needed, totalXP),
        leftX, 256, 13, TEXT_GREY
    );

    DrawTextCustom("LIFETIME STATS", leftX, 296, 23, RED_GLOW);
    DrawRectangle((int)leftX, 328, (int)colWidth, 1, RED_DARK);

    char buffer[64];
    float y = 342.0f;

    snprintf(buffer, sizeof(buffer), "%d", sessionsPlayed);
    DrawStatRow("SESSIONS PLAYED", buffer, leftX, y, colWidth);
    y += 32.0f;

    snprintf(buffer, sizeof(buffer), "%d", lifetimeHits);
    DrawStatRow("TARGETS HIT", buffer, leftX, y, colWidth);
    y += 32.0f;

    snprintf(
        buffer, sizeof(buffer), "%.1f%%",
        lifetimeShots > 0 ? (float)lifetimeHits / lifetimeShots * 100.0f : 0.0f
    );
    DrawStatRow("LIFETIME ACCURACY", buffer, leftX, y, colWidth);
    y += 32.0f;

    snprintf(buffer, sizeof(buffer), "%d", lifetimeBestStreak);
    DrawStatRow("BEST STREAK", buffer, leftX, y, colWidth);
    y += 32.0f;

    FormatPlayTime(totalPlaySeconds, buffer, sizeof(buffer));
    DrawStatRow("TIME PLAYED", buffer, leftX, y, colWidth);
    y += 32.0f;

    snprintf(buffer, sizeof(buffer), "%d DAYS", dayStreak);
    DrawStatRow("DAY STREAK", buffer, leftX, y, colWidth);

    // ---- right: daily challenges ----
    DrawTextCustom("DAILY CHALLENGES", rightX, 108, 23, RED_GLOW);

    long long untilReset = 86400LL - ((long long)time(nullptr) % 86400LL);

    const char* resetText = TextFormat(
        "RESETS IN %lldh %02lldm",
        untilReset / 3600, (untilReset % 3600) / 60
    );

    DrawTextCustom(
        resetText,
        rightX + colWidth - MeasureCustomText(resetText, 13),
        116, 13, TEXT_GREY
    );

    DrawRectangle((int)rightX, 140, (int)colWidth, 1, RED_DARK);

    for (int i = 0; i < 3; i++)
    {
        float rowY = 152.0f + i * 42.0f;

        DrawRectangle(
            (int)rightX, (int)rowY, (int)colWidth, 36,
            dailyDone[i] ? Color{10, 40, 15, 255} : Color{16, 16, 16, 255}
        );

        char text[80];
        DailyText(i, text, sizeof(text));

        DrawTextCustom(
            dailyDone[i] ? "[X]" : "[ ]",
            rightX + 10, rowY + 9, 15,
            dailyDone[i] ? GREEN : TEXT_GREY
        );

        DrawTextCustom(
            text, rightX + 46, rowY + 10, 13,
            dailyDone[i] ? GREEN : WHITE
        );

        const char* reward = dailyDone[i] ? "DONE" : "+150 XP";

        DrawTextCustom(
            reward,
            rightX + colWidth - MeasureCustomText(reward, 12) - 10,
            rowY + 11, 12,
            dailyDone[i] ? GREEN : GOLD_TARGET
        );
    }

    // ---- right: achievements ----
    int unlocked = 0;

    for (int i = 0; i < ACH_COUNT; i++)
        unlocked += achievements[i] ? 1 : 0;

    DrawTextCustom(
        TextFormat("ACHIEVEMENTS  %i / %i", unlocked, ACH_COUNT),
        rightX, 296, 23, RED_GLOW
    );

    DrawRectangle((int)rightX, 328, (int)colWidth, 1, RED_DARK);

    float cellWidth = (colWidth - 10.0f) / 2.0f;
    int hoveredAchievement = -1;
    Vector2 mouse = GetMousePosition();

    for (int i = 0; i < ACH_COUNT; i++)
    {
        float cellX = rightX + (i % 2) * (cellWidth + 10.0f);
        float cellY = 342.0f + (i / 2) * 32.0f;

        Rectangle cell = {cellX, cellY, cellWidth, 28.0f};

        bool hovered = CheckCollisionPointRec(mouse, cell);

        if (hovered)
            hoveredAchievement = i;

        DrawRectangleRec(cell, achievements[i] ? Color{40, 12, 12, 255} : Color{16, 16, 16, 255});

        DrawRectangleLinesEx(
            cell, 1.0f,
            achievements[i] ? RED_MAIN : Color{40, 40, 40, 255}
        );

        DrawTextCustom(
            achievementNames[i],
            cellX + 10, cellY + 7, 13,
            achievements[i] ? WHITE : Color{100, 100, 100, 255}
        );
    }

    if (hoveredAchievement >= 0)
    {
        DrawTextCentered(
            TextFormat(
                "%s: %s",
                achievementNames[hoveredAchievement],
                achievementDescs[hoveredAchievement]
            ),
            rightX + colWidth / 2.0f, 574, 14, TEXT_GREY
        );
    }
    else
    {
        DrawTextCentered(
            "HOVER AN ACHIEVEMENT TO SEE HOW TO UNLOCK IT",
            rightX + colWidth / 2.0f, 574, 13, Color{90, 90, 90, 255}
        );
    }

    if (RedButton("BACK", {cx - 140.0f, height - 70.0f, 280, 50}))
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
    bool* hoveredOut
)
{
    (void)description;
    (void)nameColor;

    bool hovered = amount > 0.8f && CheckCollisionPointRec(GetMousePosition(), row);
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

void DrawCustomize()
{
    float deltaTime = std::min(GetFrameTime(), 0.05f);
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();

    UpdateSoundPreview(deltaTime);

    // Restart the entrance animation whenever the tab changes.
    if (customizeTab != lastTab || screenTime < 0.03f)
    {
        tabTime = 0.0f;
        lastTab = customizeTab;
    }

    tabTime += deltaTime;

    auto rowIntro = [](int index)
    {
        return EaseOutCubic((tabTime - 0.04f * index) / 0.35f);
    };

    // ---- backdrop: the real 3D range for RANGE/TARGETS, menu theme otherwise ----
    static int hoveredRange = -1;
    static int lastRange = 0;

    if (customizeTab == 0)
    {
        DrawRangePreview(hoveredRange >= 0 ? hoveredRange : currentRange, false);
        lastRange = hoveredRange >= 0 ? hoveredRange : currentRange;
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

    // ---- left panel ----
    float panelX = 24.0f;
    float panelY = 84.0f;
    float panelWidth = std::min(480.0f, width * 0.45f);
    float panelHeight = height - panelY - 24.0f;

    float panelIntro = EaseOutCubic(tabTime / 0.3f);

    DrawRectangle((int)panelX, (int)panelY, (int)panelWidth, (int)panelHeight, Fade(BLACK, 0.74f * panelIntro));
    DrawRectangle((int)panelX, (int)panelY, (int)panelWidth, 2, Alpha(RED_MAIN, panelIntro));

    float contentX = panelX + 16.0f;
    float contentWidth = panelWidth - 32.0f;
    float listTop = panelY + 70.0f;

    if (customizeTab == 0)
    {
        // ================= RANGE =================
        DrawTextCustom("SHOOTING RANGE", contentX, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("HOVER TO PREVIEW IN 3D  -  CLICK TO SELECT", contentX, panelY + 42.0f, 12, TEXT_GREY);

        for (int r = 0; r < RANGE_COUNT; r++)
        {
            const Range& range = ranges[r];
            float a = rowIntro(r);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, listTop + r * 58.0f, contentWidth, 52.0f};
            bool hovered = false;

            bool clicked = DrawOptionRow(
                row, range.name, range.description, WHITE,
                r == currentRange, a, &hovered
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
                currentRange = r;
        }
    }
    else if (customizeTab == 1)
    {
        // ================= TARGETS =================
        DrawTextCustom("TARGET SHAPE", contentX, panelY + 14.0f, 21, RED_GLOW);

        float tileGap = 8.0f;
        float tileSize = (contentWidth - tileGap * (SHAPE_COUNT - 1)) / SHAPE_COUNT;

        for (int s = 0; s < SHAPE_COUNT; s++)
        {
            float a = rowIntro(s);

            Rectangle tile = {contentX + s * (tileSize + tileGap), panelY + 52.0f + (1.0f - a) * 20.0f, tileSize, tileSize + 20.0f};

            bool hovered = a > 0.8f && CheckCollisionPointRec(mouse, tile);
            float hover = HoverAnim(UiKey(shapeNames[s], tile.x, tile.y), hovered);
            bool selected = s == targetShape;

            DrawRectangleRec(tile, Alpha(selected ? Fade(RED_MAIN, 0.22f) : Fade(BLACK, 0.55f), a));

            DrawRectangleLinesEx(
                tile, selected || hovered ? 2.0f : 1.0f,
                Alpha(selected ? RED_MAIN : MixColor(Color{55, 55, 55, 255}, RED_GLOW, hover), a)
            );

            // The icon always uses the shape's own geometry, in your colour.
            int savedShape = targetShape;

            targetShape = s;
            DrawTargetShape2D(
                {tile.x + tile.width * 0.5f, tile.y + tileSize * 0.5f},
                tileSize * (0.26f + hover * 0.03f), s, targetPalettes[TT_NORMAL], a
            );
            targetShape = savedShape;

            DrawTextCentered(shapeNames[s], tile.x + tile.width * 0.5f, tile.y + tileSize - 4.0f, 12, Alpha(selected ? WHITE : TEXT_GREY, a));

            if (hovered && inputLockTimer <= 0.0f && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                targetShape = s;
        }

        float colourTop = panelY + 52.0f + tileSize + 50.0f;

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

        float infoY = bar.y + 108.0f;

        DrawTextCustom("PREVIEW SHOWS NORMAL, GOLD AND DECOY TARGETS.", contentX, infoY, 12, TEXT_GREY);
        DrawTextCustom("GOLD KEEPS ITS LOOK. DECOYS AUTOMATICALLY", contentX, infoY + 20.0f, 12, TEXT_GREY);
        DrawTextCustom("SWITCH TO A CONTRASTING COLOUR.", contentX, infoY + 36.0f, 12, TEXT_GREY);

        DrawTextCustom("EVERY SHAPE HAS ITS OWN ACCURATE HIT AREA,", contentX, infoY + 66.0f, 12, TEXT_GREY);
        DrawTextCustom("SO CORNERS AND EDGES COUNT EXACTLY AS SHOWN.", contentX, infoY + 82.0f, 12, TEXT_GREY);

        if (RedButton("RESET TO DEFAULT", {contentX, infoY + 114.0f, contentWidth, 44.0f}))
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
        DrawTextCustom("RESTYLES THE MENUS AND THE UI COLOUR", contentX, panelY + 42.0f, 12, TEXT_GREY);

        for (int t = 0; t < THEME_COUNT; t++)
        {
            const Theme& theme = themes[t];
            float a = rowIntro(t);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, listTop + t * 58.0f, contentWidth, 52.0f};
            bool hovered = false;

            bool clicked = DrawOptionRow(
                row, theme.name, theme.description, theme.accentGlow,
                t == currentTheme, a, &hovered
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
                ApplyTheme(t);
        }
    }
    else
    {
        // ================= SOUND =================
        DrawTextCustom("SOUND PACK", contentX, panelY + 14.0f, 21, RED_GLOW);
        DrawTextCustom("CLICK A PACK TO HEAR A SHORT PREVIEW", contentX, panelY + 42.0f, 12, TEXT_GREY);

        for (int p = 0; p < SOUND_PACKS; p++)
        {
            float a = rowIntro(p);

            Rectangle row = {contentX - (1.0f - a) * 30.0f, listTop + p * 58.0f, contentWidth, 52.0f};
            bool hovered = false;

            bool clicked = DrawOptionRow(
                row, soundPackNames[p], soundPackDescriptions[p], WHITE,
                p == soundPack, a, &hovered
            );

            DrawTextCustom(soundPackNames[p], row.x + 16.0f, row.y + 7.0f, 19, Alpha(WHITE, a));
            DrawTextCustom(soundPackDescriptions[p], row.x + 16.0f, row.y + 31.0f, 13, Alpha(TEXT_GREY, a));
            DrawRowTag(row, p == soundPack, hovered, a);

            if (clicked && p != soundPack)
            {
                ApplySoundPack(p);
                StartSoundPreview();
            }
        }

        float buttonsY = listTop + SOUND_PACKS * 58.0f + 8.0f;

        if (RedButton(
            TextFormat("SHOT SOUND: %s", shotSoundEnabled ? "ON" : "OFF"),
            {contentX, buttonsY, contentWidth / 2.0f - 5.0f, 44.0f}
        ))
        {
            shotSoundEnabled = !shotSoundEnabled;
            PlaySfx(SND_SHOT);
        }

        if (RedButton(
            "PREVIEW",
            {contentX + contentWidth / 2.0f + 5.0f, buttonsY, contentWidth / 2.0f - 5.0f, 44.0f}
        ))
            StartSoundPreview();

        if (!soundEnabled)
        {
            DrawTextCustom("SOUND IS OFF IN SETTINGS", contentX, buttonsY + 54.0f, 13, GOLD_TARGET);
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

    if (RedButton("BACK", {contentX, height - 24.0f - 52.0f, contentWidth, 46.0f}))
    {
        SaveSettings();
        SetGameScreen(MENU);
    }
}


// ============================================================
// UPDATED SETTINGS MENU
// ============================================================

void DrawSettings()
{
    DrawBackground();

    float screenW = (float)GetScreenWidth();
    float screenH = (float)GetScreenHeight();
    float centerX = screenW / 2.0f;

    // HEADER - TOP CENTRE

    const char* title = "SETTINGS";
    float titleWidth = MeasureCustomText(title, 36);

    DrawTextCustom(
        title,
        centerX - titleWidth / 2,
        22,
        36,
        RED_GLOW
    );

    const char* subtitle = "CUSTOMIZE YOUR AIM TRAINER";
    float subtitleWidth = MeasureCustomText(subtitle, 15);

    DrawTextCustom(
        subtitle,
        centerX - subtitleWidth / 2,
        65,
        15,
        TEXT_GREY
    );

    // TOP TABS

    Rectangle generalTab =
    {
        centerX - 185, 100, 165, 42
    };

    Rectangle crosshairTab =
    {
        centerX + 20, 100, 165, 42
    };

    if (RedButton("GENERAL", generalTab))
    {
        // Already on the general settings page.
    }

    if (RedButton("CROSSHAIR", crosshairTab))
        SetGameScreen(CROSSHAIR);

    // TWO COLUMN LAYOUT

    float columnWidth = std::min(400.0f, (screenW - 100.0f) / 2.0f);

    float leftX = centerX - columnWidth - 35.0f;
    float rightX = centerX + 35.0f;

    // LEFT COLUMN: MOUSE SETTINGS

    DrawTextCustom("MOUSE SETTINGS", leftX, 175, 23, RED_GLOW);

    DrawRectangle(
        (int)leftX, 210, (int)columnWidth, 1,
        Color{65, 65, 65, 255}
    );

    DrawSlider(
        "Horizontal mouse sensitivity",
        &mouseSensitivity,
        0.1f, 3.0f,
        {leftX, 255, columnWidth, 10}
    );

    DrawTextCustom(
        TextFormat("Horizontal: %.2f", mouseSensitivity),
        leftX, 275, 15, TEXT_GREY
    );

    DrawSlider(
        "Vertical mouse sensitivity",
        &verticalSensitivityMultiplier,
        0.1f, 1.5f,
        {leftX, 330, columnWidth, 10}
    );

    DrawTextCustom(
        TextFormat(
            "Vertical: %.0f%%",
            verticalSensitivityMultiplier * 100.0f
        ),
        leftX, 350, 15, TEXT_GREY
    );

    // LEFT COLUMN: TARGET SETTINGS

    DrawTextCustom("TARGET SETTINGS", leftX, 390, 23, RED_GLOW);

    DrawRectangle(
        (int)leftX, 425, (int)columnWidth, 1,
        Color{65, 65, 65, 255}
    );

    if (RedButton(
        targetMovementEnabled
            ? "TARGET MOVEMENT: ON"
            : "TARGET MOVEMENT: OFF",
        {leftX, 440, columnWidth, 45}
    ))
    {
        targetMovementEnabled = !targetMovementEnabled;
    }

    DrawSlider(
        "Target movement speed",
        &targetMovementSpeed,
        0.0f, 10.0f,
        {leftX, 535, columnWidth, 10}
    );

    DrawTextCustom(
        TextFormat("Speed: %.1f / 10", targetMovementSpeed),
        leftX, 555, 15, TEXT_GREY
    );

    DrawSlider(
        "Target size",
        &targetRadius,
        0.3f, 1.2f,
        {leftX, 605, columnWidth, 10}
    );

    DrawTextCustom(
        TextFormat("Radius: %.2f  (applies to new targets)", targetRadius),
        leftX, 625, 15, TEXT_GREY
    );

    // RIGHT COLUMN: GAME SETTINGS

    DrawTextCustom("GAME SETTINGS", rightX, 175, 23, RED_GLOW);

    DrawRectangle(
        (int)rightX, 210, (int)columnWidth, 1,
        Color{65, 65, 65, 255}
    );

    if (RedButton(
        timerEnabled ? "TIMER: ON" : "TIMER: OFF",
        {rightX, 225, columnWidth, 40}
    ))
    {
        timerEnabled = !timerEnabled;
    }

    if (RedButton(
        TextFormat("GAME DURATION: %.0f SECONDS", gameDuration),
        {rightX, 275, columnWidth, 40}
    ))
    {
        gameDuration += 30.0f;

        if (gameDuration > 180.0f)
            gameDuration = 30.0f;
    }

    if (RedButton(
        soundEnabled ? "SOUND: ON" : "SOUND: OFF",
        {rightX, 325, columnWidth, 40}
    ))
    {
        soundEnabled = !soundEnabled;
    }

    if (RedButton(
        benchmarkMode ? "BENCHMARK: ON" : "BENCHMARK: OFF",
        {rightX, 375, columnWidth, 40}
    ))
    {
        benchmarkMode = !benchmarkMode;
    }

    if (RedButton(
        TextFormat("FPS LIMIT: %i", fpsLimit),
        {rightX, 425, columnWidth, 40}
    ))
    {
        if (fpsLimit == 60)
            fpsLimit = 120;
        else if (fpsLimit == 120)
            fpsLimit = 144;
        else if (fpsLimit == 144)
            fpsLimit = 240;
        else
            fpsLimit = 60;
    }

    const char* qualityNames[] =
    {
        "LOW", "MEDIUM", "HIGH", "ULTRA"
    };

    if (RedButton(
        TextFormat("GRAPHICS: %s", qualityNames[graphicsQuality]),
        {rightX, 475, columnWidth, 40}
    ))
    {
        graphicsQuality++;

        if (graphicsQuality > 3)
            graphicsQuality = 0;
    }

    if (RedButton(
        TextFormat(
            "RESOLUTION: %i x %i",
            resolutions[resolutionIndex].width,
            resolutions[resolutionIndex].height
        ),
        {rightX, 525, columnWidth, 40}
    ))
    {
        resolutionIndex++;

        if (resolutionIndex > 2)
            resolutionIndex = 0;

        if (!fullscreen)
        {
            SetWindowSize(
                resolutions[resolutionIndex].width,
                resolutions[resolutionIndex].height
            );
        }
    }

    DrawSlider(
        "Master volume",
        &masterVolume,
        0.0f,
        1.0f,
        {rightX, 618, columnWidth, 10}
    );

    DrawTextCustom(
        TextFormat("%.0f%%", masterVolume * 100.0f),
        rightX + columnWidth + 12.0f, 610, 15, TEXT_GREY
    );

    // BOTTOM CENTRE BUTTONS

    float buttonY = screenH - 65.0f;
    float bottomButtonWidth = 140.0f;
    float bottomGap = 25.0f;

    float totalWidth =
        bottomButtonWidth * 3 + bottomGap * 2;

    float startX = centerX - totalWidth / 2.0f;

    Rectangle backButton =
    {
        startX,
        buttonY,
        bottomButtonWidth,
        42
    };

    Rectangle playButton =
    {
        startX + bottomButtonWidth + bottomGap,
        buttonY,
        bottomButtonWidth,
        42
    };

    Rectangle mainMenuButton =
    {
        startX + (bottomButtonWidth + bottomGap) * 2,
        buttonY,
        bottomButtonWidth,
        42
    };

    if (RedButton("BACK", backButton))
        SetGameScreen(MENU);

    if (RedButton("PLAY", playButton))
        StartGame();

    if (RedButton("MAIN MENU", mainMenuButton))
        SetGameScreen(MENU);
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

    DrawRectangle(
        0, 0,
        GetScreenWidth(),
        GetScreenHeight(),
        Color{0, 0, 0, 220}
    );

    int centerX = GetScreenWidth() / 2;
    int centerY = GetScreenHeight() / 2;

    DrawTextCentered("GAME PAUSED", (float)centerX, (float)(centerY - 210), 38, RED_GLOW);

    DrawTextCentered(
        TextFormat("%s  -  %s", modeNames[currentMode], difficultyNames[difficulty]),
        (float)centerX, (float)(centerY - 160), 16, TEXT_GREY
    );

    DrawTextCentered(
        TextFormat("SCORE: %i", score),
        (float)centerX, (float)(centerY - 125), 20, WHITE
    );

    DrawTextCentered(
        TextFormat(
            currentMode == GM_TRACKING ? "ON TARGET: %.1f%%" : "ACCURACY: %.1f%%",
            GetAccuracy()
        ),
        (float)centerX, (float)(centerY - 90), 18, TEXT_GREY
    );

    if (RedButton(
        "RESUME",
        {(float)(centerX - 160), (float)(centerY - 25), 320, 50}
    ))
        SetGameScreen(GAME);

    if (RedButton(
        "RESTART  (R)",
        {(float)(centerX - 160), (float)(centerY + 45), 320, 50}
    ) || IsKeyPressed(KEY_R))
    {
        StartGame();
        return;
    }

    if (RedButton(
        "END SESSION",
        {(float)(centerX - 160), (float)(centerY + 115), 320, 50}
    ))
    {
        FinishGame();
        return;
    }

    if (RedButton(
        "MAIN MENU",
        {(float)(centerX - 160), (float)(centerY + 185), 320, 50}
    ))
        SetGameScreen(MENU);

    DrawTextCentered(
        "PRESS ESC TO RESUME",
        (float)centerX, (float)(centerY + 255), 14, TEXT_GREY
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
// WINDOW HELPERS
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

static void OpenFullscreenOnMainMonitor()
{
    int monitor = FindPrimaryMonitor();

    if (IsWindowFullscreen())
        ToggleFullscreen();

    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
        ToggleBorderlessWindowed();

    // Park a normal window on the main display FIRST.
    // Fullscreen uses whichever monitor that window is on.
    // Doing it in the same step sends it to the screen under the cursor.
    SetWindowMonitor(monitor);

    ClearWindowState(FLAG_WINDOW_HIDDEN);
    SetWindowFocused();

    BeginDrawing();
    ClearBackground(BACKGROUND);
    EndDrawing();

    SetWindowMonitor(monitor);

    if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
        ToggleBorderlessWindowed();

    if (GetCurrentMonitor() != monitor)
    {
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
            ToggleBorderlessWindowed();

        if (IsWindowFullscreen())
            ToggleFullscreen();

        Vector2 origin = GetMonitorPosition(monitor);

        SetWindowState(FLAG_WINDOW_UNDECORATED);
        SetWindowSize(GetMonitorWidth(monitor), GetMonitorHeight(monitor));
        SetWindowPosition((int)origin.x, (int)origin.y);
    }

    fullscreen = true;
    SetWindowFocused();
}

static void ToggleGameFullscreen()
{
    bool wasPlaying = currentScreen == GAME;

    if (wasPlaying)
        EnableCursor();

    if (!fullscreen)
    {
        int monitor = FindPrimaryMonitor();

        SetWindowMonitor(monitor);

        if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
            ToggleBorderlessWindowed();

        fullscreen = true;
    }
    else
    {
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
            ToggleBorderlessWindowed();

        if (IsWindowFullscreen())
            ToggleFullscreen();

        ClearWindowState(FLAG_WINDOW_UNDECORATED);

        int monitor = FindPrimaryMonitor();
        Vector2 origin = GetMonitorPosition(monitor);
        int monitorWidth = GetMonitorWidth(monitor);
        int monitorHeight = GetMonitorHeight(monitor);

        int width = resolutions[resolutionIndex].width;
        int height = resolutions[resolutionIndex].height;

        if (width > monitorWidth)
            width = monitorWidth;

        if (height > monitorHeight)
            height = monitorHeight;

        SetWindowSize(width, height);
        SetWindowMonitor(monitor);
        SetWindowPosition(
            (int)origin.x + (monitorWidth - width) / 2,
            (int)origin.y + (monitorHeight - height) / 2
        );

        fullscreen = false;
    }

    if (wasPlaying)
    {
        DisableCursor();
        GetMouseDelta();
    }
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

    OpenFullscreenOnMainMonitor();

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

        if (currentScreen == GAME)
        {
            UpdateGame();
        }
        else if (IsKeyPressed(KEY_ESCAPE))
        {
            // ESC works as "back" everywhere.
            if (currentScreen == PAUSED)
                SetGameScreen(GAME);
            else if (currentScreen == SETTINGS ||
                     currentScreen == RESULTS ||
                     currentScreen == MODE_SELECT ||
                     currentScreen == PROFILE_SCREEN ||
                     currentScreen == CUSTOMIZE_SCREEN)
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
