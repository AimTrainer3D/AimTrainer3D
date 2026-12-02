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

struct Theme
{
    const char* name;
    const char* description;
    Color accent, accentGlow, accentDark;   // replaces the red used across the UI
    Color bgTop, bgBottom;                  // menu background gradient
    Color floor, wall, panel, ceiling, back; // 3D arena colours
    Color stripBase, stripPeak;             // arena light strips (brighten with combo)
    Color particle;
    int particleStyle;                      // 0 none, 1 stars, 2 rain, 3 snow
    float particleLimit;                    // fraction of screen height particles may use
    int scene;                              // 0 plain, 1 neon grid + sun, 2 sunset, 3 void
    bool panels, gridFloor, backDisc, columns;
};

const int TARGET_COUNT = 6;
const int THEME_COUNT = 6;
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

const TargetPalette targetPalettes[3] =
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


// Backgrounds. Each one restyles both the menus and the 3D arena. Target
// colours never change, so every theme stays fair to play on.
const Theme themes[THEME_COUNT] =
{
    {   // 0 - the original look
        "CRIMSON", "Classic dark arena with red lights",
        Color{255, 32, 32, 255}, Color{255, 69, 69, 255}, Color{90, 0, 0, 255},
        Color{5, 5, 5, 255}, Color{5, 5, 5, 255},
        Color{20, 20, 20, 255}, Color{25, 25, 25, 255}, Color{34, 34, 34, 255},
        Color{11, 11, 11, 255}, Color{25, 25, 25, 255},
        Color{200, 28, 28, 255}, Color{255, 95, 95, 255},
        Color{255, 255, 255, 255}, 1, 1.0f, 0,
        true, false, false, false
    },
    {   // 1 - synthwave
        "NEON GRID", "Synthwave sunset with a glowing grid floor",
        Color{255, 60, 200, 255}, Color{255, 120, 225, 255}, Color{110, 10, 90, 255},
        Color{12, 0, 34, 255}, Color{48, 4, 72, 255},
        Color{14, 6, 30, 255}, Color{22, 10, 48, 255}, Color{32, 14, 66, 255},
        Color{8, 4, 22, 255}, Color{20, 8, 44, 255},
        Color{0, 200, 255, 255}, Color{130, 240, 255, 255},
        Color{210, 170, 255, 255}, 1, 0.55f, 1,
        true, true, true, false
    },
    {   // 2 - minimal, zero distractions
        "VOID", "Minimal and dark, nothing to distract you",
        Color{90, 150, 255, 255}, Color{140, 185, 255, 255}, Color{20, 40, 90, 255},
        Color{3, 3, 5, 255}, Color{9, 9, 14, 255},
        Color{10, 10, 12, 255}, Color{12, 12, 15, 255}, Color{16, 16, 20, 255},
        Color{6, 6, 8, 255}, Color{10, 10, 13, 255},
        Color{50, 90, 170, 255}, Color{130, 175, 255, 255},
        Color{255, 255, 255, 255}, 0, 1.0f, 3,
        false, false, false, false
    },
    {   // 3 - icy mid-tone arena
        "ARCTIC", "Cool blue arena with drifting snow",
        Color{70, 200, 255, 255}, Color{130, 225, 255, 255}, Color{10, 70, 100, 255},
        Color{8, 22, 40, 255}, Color{24, 62, 96, 255},
        Color{52, 68, 84, 255}, Color{70, 90, 112, 255}, Color{88, 110, 134, 255},
        Color{40, 54, 70, 255}, Color{66, 86, 108, 255},
        Color{150, 225, 255, 255}, Color{235, 250, 255, 255},
        Color{255, 255, 255, 255}, 3, 1.0f, 0,
        true, false, false, false
    },
    {   // 4 - hacker green
        "TOXIC", "Green digital rain and glowing data columns",
        Color{60, 255, 110, 255}, Color{130, 255, 160, 255}, Color{0, 80, 30, 255},
        Color{0, 6, 2, 255}, Color{2, 26, 10, 255},
        Color{8, 16, 10, 255}, Color{10, 22, 14, 255}, Color{14, 30, 18, 255},
        Color{4, 10, 6, 255}, Color{8, 18, 12, 255},
        Color{0, 200, 70, 255}, Color{140, 255, 170, 255},
        Color{80, 255, 130, 255}, 2, 1.0f, 0,
        false, false, false, true
    },
    {   // 5 - warm dusk
        "SUNSET", "Warm purple dusk with a setting sun",
        Color{255, 150, 60, 255}, Color{255, 195, 110, 255}, Color{110, 45, 10, 255},
        Color{16, 6, 40, 255}, Color{40, 12, 54, 255},
        Color{30, 14, 34, 255}, Color{44, 20, 52, 255}, Color{58, 28, 66, 255},
        Color{18, 8, 30, 255}, Color{40, 16, 50, 255},
        Color{255, 120, 60, 255}, Color{255, 205, 130, 255},
        Color{255, 220, 200, 255}, 1, 0.5f, 2,
        true, false, true, false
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
int currentTheme = 0;
float fontScale = 1.0f;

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
// SCREEN MANAGEMENT
// ============================================================

void SetGameScreen(GameScreen newScreen)
{
    bool wasInSettings =
        currentScreen == SETTINGS || currentScreen == CROSSHAIR ||
        currentScreen == CUSTOMIZE_SCREEN;

    bool goingToSettings =
        newScreen == SETTINGS || newScreen == CROSSHAIR;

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
    float closest = 1000000.0f;

    // Pick the nearest target along the ray, not just the first in the list.
    for (int i = 0; i < active; i++)
    {
        RayCollision collision =
            GetRayCollisionSphere(
                ray,
                targets[i].position,
                targets[i].radius * TargetScale(targets[i])
            );

        if (collision.hit && collision.distance < closest)
        {
            closest = collision.distance;
            hitIndex = i;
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

        SpawnHitParticles(position, DECOY_BLUE, 16);
        SpawnWorldPopup(popupPosition, "DECOY -150", DECOY_BLUE, 26.0f);

        ResetTarget(hitIndex);
        return;
    }

    // How close to dead centre was the shot?
    Vector3 toTarget =
    {
        position.x - ray.position.x,
        position.y - ray.position.y,
        position.z - ray.position.z
    };

    float along =
        toTarget.x * ray.direction.x +
        toTarget.y * ray.direction.y +
        toTarget.z * ray.direction.z;

    Vector3 offset =
    {
        toTarget.x - ray.direction.x * along,
        toTarget.y - ray.direction.y * along,
        toTarget.z - ray.direction.z * along
    };

    float offCenter =
        sqrtf(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);

    bool bullseye = offCenter < hitRadius * 0.3f;

    int oldMultiplier = GetScoreMultiplier();

    int basePoints = 100 + (bullseye ? 50 : 0);

    if (type == TT_GOLD)
        basePoints *= 3;

    int points = (int)(
        basePoints * oldMultiplier * difficultyScore[difficulty] + 0.5f
    );

    score += points;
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
        type == TT_GOLD ? GOLD_TARGET : RED_GLOW,
        type == TT_GOLD ? 40 : 22
    );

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

    RayCollision collision =
        GetRayCollisionSphere(ray, targets[0].position, targets[0].radius);

    trackOnNow = firing && collision.hit;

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

    Vector2 mouse = GetMousePosition();
    bool hovered = CheckCollisionPointRec(mouse, bounds);

    float x = bounds.x + (bounds.width - textWidth) * 0.5f;
    float y = bounds.y + (bounds.height - size) * 0.5f;

    // Highlight bar on hover, like a modern game menu.
    if (hovered)
    {
        DrawRectangleRec(bounds, Fade(RED_MAIN, 0.10f));
        DrawRectangle((int)bounds.x, (int)bounds.y, 3, (int)bounds.height, RED_MAIN);
        y -= 1.0f;
    }

    DrawTextCustom(text, x, y, size, hovered ? RED_MAIN : TEXT_WHITE);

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
// GAME WORLD
// ============================================================

void DrawWorld()
{
    const Theme& theme = themes[currentTheme];

    const Color floorColor = theme.floor;
    const Color wallColor = theme.wall;
    const Color panelColor = theme.panel;
    const Color darkMetal = theme.ceiling;

    // The arena lights brighten as your combo grows.
    const Color redGlow = MixColor(
        theme.stripBase,
        theme.stripPeak,
        worldGlow
    );

    BeginMode3D(camera);

    DrawCubeV(
        {0.0f, -1.25f, -16.0f},
        {34.0f, 0.5f, 46.0f},
        floorColor
    );

    DrawCubeV(
        {-17.0f, 5.0f, -16.0f},
        {0.6f, 12.0f, 46.0f},
        wallColor
    );

    DrawCubeV(
        {17.0f, 5.0f, -16.0f},
        {0.6f, 12.0f, 46.0f},
        wallColor
    );

    DrawCubeV(
        {0.0f, 11.2f, -16.0f},
        {34.0f, 0.5f, 46.0f},
        darkMetal
    );

    DrawCubeV(
        {0.0f, 5.0f, -39.0f},
        {34.0f, 12.0f, 0.7f},
        theme.back
    );

    for (int i = 0; theme.panels && i < 6; i++)
    {
        float z = -3.0f - i * 6.0f;

        DrawCubeV(
            {-16.62f, 5.0f, z},
            {0.12f, 9.8f, 4.8f},
            panelColor
        );

        DrawCubeV(
            {16.62f, 5.0f, z},
            {0.12f, 9.8f, 4.8f},
            panelColor
        );
    }

    DrawCubeV(
        {-16.55f, 8.9f, -16.0f},
        {0.08f, 0.07f, 43.0f},
        redGlow
    );

    DrawCubeV(
        {16.55f, 8.9f, -16.0f},
        {0.08f, 0.07f, 43.0f},
        redGlow
    );

    // Extra floor-level strips that only light up on a hot streak.
    if (worldGlow > 0.3f)
    {
        Color low = Fade(redGlow, worldGlow);

        DrawCubeV({-16.55f, -0.7f, -16.0f}, {0.08f, 0.07f, 43.0f}, low);
        DrawCubeV({16.55f, -0.7f, -16.0f}, {0.08f, 0.07f, 43.0f}, low);
    }

    for (int i = 0; i < 5; i++)
    {
        float z = -4.0f - i * 7.0f;

        DrawCubeV(
            {0.0f, 10.8f, z},
            {3.8f, 0.035f, 0.12f},
            redGlow
        );
    }

    // ---- theme extras ----
    if (theme.gridFloor)
    {
        Color grid = Fade(redGlow, 0.85f);

        for (int i = -4; i <= 4; i++)
            DrawCubeV({i * 4.0f, -0.985f, -16.0f}, {0.06f, 0.02f, 46.0f}, grid);

        for (int i = 0; i < 10; i++)
            DrawCubeV({0.0f, -0.985f, -3.0f - i * 4.0f}, {34.0f, 0.02f, 0.06f}, grid);
    }

    if (theme.backDisc)
    {
        // A dim sun on the back wall. Kept dark so it never hides targets.
        Color disc = MixColor(theme.back, theme.accent, 0.45f);

        DrawCylinderEx(
            {0.0f, 6.0f, -38.62f}, {0.0f, 6.0f, -38.58f},
            6.5f, 6.5f, 48, disc
        );

        for (int k = 0; k < 5; k++)
        {
            DrawCubeV(
                {0.0f, 5.0f - k * 0.95f, -38.56f},
                {15.0f, 0.18f + k * 0.08f, 0.04f},
                theme.back
            );
        }
    }

    if (theme.columns)
    {
        // Glowing data columns along both walls.
        for (int side = 0; side < 2; side++)
        {
            for (int i = 0; i < 10; i++)
            {
                float seed = fabsf(sinf(i * 12.9898f + side * 78.233f)) * 43758.5453f;
                float h = 1.5f + (seed - floorf(seed)) * 7.0f;
                float x = side == 0 ? -16.4f : 16.4f;

                DrawCubeV(
                    {x, -1.0f + h * 0.5f, -2.0f - i * 4.0f},
                    {0.12f, h, 0.3f},
                    Fade(redGlow, 0.35f + 0.5f * worldGlow)
                );
            }
        }
    }

    // Graphics quality controls how smooth the targets are.
    const int segmentOptions[] = {16, 24, 36, 48};
    const int segments = segmentOptions[graphicsQuality];

    int active = GetActiveTargetCount();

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

            float r = target.radius * TargetScale(target) *
                (0.25f + 0.75f * eased);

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

            DrawCylinderEx(
                {p.x, p.y, p.z + 0.12f},
                {p.x, p.y, p.z + 0.04f},
                r + 0.08f,
                r + 0.08f,
                segments,
                palette.outer
            );

            DrawCylinderEx(
                {p.x, p.y, p.z + 0.20f},
                {p.x, p.y, p.z + 0.13f},
                r * 0.78f,
                r * 0.78f,
                segments,
                ring
            );

            DrawCylinderEx(
                {p.x, p.y, p.z + 0.28f},
                {p.x, p.y, p.z + 0.21f},
                r * 0.50f,
                r * 0.50f,
                segments,
                palette.inner
            );

            DrawCylinderEx(
                {p.x, p.y, p.z + 0.36f},
                {p.x, p.y, p.z + 0.29f},
                r * 0.23f,
                r * 0.23f,
                segments,
                core
            );

            DrawSphere(
                {p.x, p.y, p.z + 0.39f},
                r * 0.07f,
                palette.dot
            );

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

    DrawParticles();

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

    DrawTextCustom(TextFormat("SCORE  %i", score), 30, 24, 26, WHITE);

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

// Compact level / rank / XP bar used on the menu.
void DrawLevelCard(float x, float y, float width)
{
    int into = 0;
    int needed = 1;
    int level = GetLevelFromXP(totalXP, &into, &needed);

    DrawTextCustom(TextFormat("LEVEL %i", level), x, y, 30, WHITE);

    DrawTextCustom(
        GetRankTitle(level),
        x + MeasureCustomText(TextFormat("LEVEL %i", level), 30) + 14.0f,
        y + 10.0f, 16, RED_GLOW
    );

    float fill = std::clamp((float)into / (float)needed, 0.0f, 1.0f);

    DrawRectangle((int)x, (int)(y + 42), (int)width, 8, Color{45, 45, 45, 255});
    DrawRectangle((int)x, (int)(y + 42), (int)(width * fill), 8, RED_MAIN);

    DrawTextCustom(
        TextFormat("%i / %i XP", into, needed),
        x, y + 58, 13, TEXT_GREY
    );
}

static int DailiesCompleted()
{
    int count = 0;

    for (int i = 0; i < 3; i++)
        count += dailyDone[i] ? 1 : 0;

    return count;
}

void DrawMenu()
{
    DrawBackground();

    int width = GetScreenWidth();
    int height = GetScreenHeight();

    DrawTextCustom("AIM", 75, 140, 96, WHITE);
    DrawTextCustom("TRAINER3D", 75, 240, 58, RED_MAIN);

    DrawTextCustom(
        "A NEW GENERATION OF AIM TRAINING",
        80, 320, 15, RED_GLOW
    );

    DrawRectangle(80, 360, 110, 3, RED_MAIN);

    DrawTextCustom(
        "PRECISION  //  SPEED  //  ACCURACY",
        80, 385, 16, TEXT_GREY
    );

    // Progress card: the thing that makes you want one more run.
    DrawLevelCard(80, 450, 330);

    DrawTextCustom(
        TextFormat("DAILY CHALLENGES: %i / 3", DailiesCompleted()),
        80, 535, 15, DailiesCompleted() == 3 ? GREEN : WHITE
    );

    DrawTextCustom(
        TextFormat("DAY STREAK: %i", dayStreak),
        80, 560, 15, dayStreak > 1 ? GOLD_TARGET : TEXT_GREY
    );

    DrawTextCustom(
        "FIRST PERSON AIM TRAINING",
        80, height - 65.0f, 15, TEXT_GREY
    );

    int menuX = width - 410;

    DrawTextCustom("MAIN MENU", (float)menuX, 120, 32, RED_GLOW);
    DrawTextCustom("SELECT AN OPTION", (float)menuX, 160, 15, TEXT_GREY);

    DrawLine(menuX, 190, menuX + 320, 190, RED_DARK);

    const float buttonHeight = 54.0f;
    const float buttonStep = 62.0f;

    if (RedButton(
        TextFormat("PLAY  -  %s", modeNames[currentMode]),
        {(float)menuX, 215, 330, buttonHeight}
    ) || IsKeyPressed(KEY_ENTER))
        StartGame();

    if (RedButton("GAME MODES", {(float)menuX, 215 + buttonStep, 330, buttonHeight}))
        SetGameScreen(MODE_SELECT);

    if (RedButton("PROFILE", {(float)menuX, 215 + buttonStep * 2, 330, buttonHeight}))
        SetGameScreen(PROFILE_SCREEN);

    if (RedButton("CUSTOMIZE", {(float)menuX, 215 + buttonStep * 3, 330, buttonHeight}))
        SetGameScreen(CUSTOMIZE_SCREEN);

    if (RedButton("SETTINGS", {(float)menuX, 215 + buttonStep * 4, 330, buttonHeight}))
        SetGameScreen(SETTINGS);

    if (RedButton("EXIT GAME", {(float)menuX, 215 + buttonStep * 5, 330, buttonHeight}))
        shouldExit = true;

    if (TimedSession())
    {
        DrawTextCustom(
            currentMode == GM_SURVIVAL
                ? TextFormat("BEST SURVIVAL SCORE: %i", *BestRef())
                : TextFormat("BEST %s (%.0fs): %i",
                             modeNames[currentMode], gameDuration, *BestRef()),
            (float)menuX, 595, 15, TEXT_GREY
        );
    }
    else
    {
        DrawTextCustom(
            "PRACTICE MODE (NO TIMER)",
            (float)menuX, 595, 15, TEXT_GREY
        );
    }

    DrawTextCustom(
        "PRESS ENTER TO PLAY",
        (float)menuX, 620, 13, TEXT_GREY
    );

    DrawTextCustom(
        "VERSION 3.1",
        (float)menuX, height - 55.0f, 13, TEXT_GREY
    );
}

// ============================================================
// MODE SELECT
// ============================================================

void DrawModeSelect()
{
    DrawBackground();

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;

    DrawTextCentered("SELECT MODE", cx, 22, 36, RED_GLOW);
    DrawTextCentered("CHOOSE YOUR CHALLENGE", cx, 65, 15, TEXT_GREY);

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
        float x = gridX + (m % 2) * (cardWidth + gap);
        float y = gridY + (m / 2) * (cardHeight + gap);

        Rectangle card = {x, y, cardWidth, cardHeight};

        bool hovered = CheckCollisionPointRec(mouse, card);

        DrawRectangleRec(card, Fade(BLACK, 0.7f));

        DrawRectangleLinesEx(
            card,
            hovered ? 3.0f : 1.0f,
            hovered ? RED_MAIN : (m == currentMode ? RED_DARK : Color{50, 50, 50, 255})
        );

        DrawTextCustom(modeNames[m], x + 22, y + 18, 30, hovered ? RED_MAIN : WHITE);
        DrawTextCustom(modeTaglines[m], x + 22, y + 56, 13, RED_GLOW);

        DrawTextCustom(modeDescriptions[m][0], x + 22, y + 88, 15, TEXT_GREY);
        DrawTextCustom(modeDescriptions[m][1], x + 22, y + 112, 15, TEXT_GREY);

        if (m == GM_SURVIVAL)
        {
            DrawTextCustom(
                TextFormat("BEST: %i", GetBestFor(m)),
                x + 22, y + cardHeight - 40, 16, WHITE
            );
        }
        else
        {
            DrawTextCustom(
                TextFormat("BEST (%.0fs): %i", gameDuration, GetBestFor(m)),
                x + 22, y + cardHeight - 40, 16, WHITE
            );
        }

        DrawTextCustom(
            hovered ? "CLICK TO PLAY" : (m == currentMode ? "LAST PLAYED" : ""),
            x + cardWidth - 150, y + cardHeight - 38, 13,
            hovered ? RED_MAIN : TEXT_GREY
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

static void DrawStatRow(const char* label, const char* value, float x, float y, float width)
{
    DrawTextCustom(label, x, y, 15, TEXT_GREY);

    float valueWidth = MeasureCustomText(value, 17);
    DrawTextCustom(value, x + width - valueWidth, y - 1, 17, WHITE);

    DrawRectangle((int)x, (int)(y + 24), (int)width, 1, Color{35, 35, 35, 255});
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
// CUSTOMIZE (sound packs and backgrounds)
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

void DrawCustomize()
{
    DrawBackground();

    UpdateSoundPreview(GetFrameTime());

    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    float cx = width / 2.0f;

    DrawTextCentered("CUSTOMIZE", cx, 22, 36, RED_GLOW);
    DrawTextCentered("SOUNDS AND BACKGROUNDS", cx, 65, 15, TEXT_GREY);

    float colWidth = std::min(440.0f, (width - 120.0f) / 2.0f);
    float leftX = cx - colWidth - 30.0f;
    float rightX = cx + 30.0f;

    Vector2 mouse = GetMousePosition();

    // ---- left: sound packs ----
    DrawTextCustom("SOUND PACK", leftX, 108, 23, RED_GLOW);
    DrawRectangle((int)leftX, 140, (int)colWidth, 1, RED_DARK);

    for (int p = 0; p < SOUND_PACKS; p++)
    {
        Rectangle row = {leftX, 152.0f + p * 58.0f, colWidth, 52.0f};

        bool hovered = CheckCollisionPointRec(mouse, row);
        bool selected = p == soundPack;

        DrawRectangleRec(row, selected ? Fade(RED_MAIN, 0.18f) : Fade(BLACK, 0.6f));

        DrawRectangleLinesEx(
            row, selected || hovered ? 2.0f : 1.0f,
            selected ? RED_MAIN : (hovered ? RED_GLOW : Color{50, 50, 50, 255})
        );

        DrawTextCustom(soundPackNames[p], row.x + 16, row.y + 7, 19, selected ? WHITE : TEXT_WHITE);
        DrawTextCustom(soundPackDescriptions[p], row.x + 16, row.y + 31, 13, TEXT_GREY);

        const char* tag = selected ? "ACTIVE" : (hovered ? "CLICK TO USE" : "");

        DrawTextCustom(
            tag,
            row.x + row.width - MeasureCustomText(tag, 13) - 14,
            row.y + 19, 13,
            selected ? RED_GLOW : TEXT_GREY
        );

        if (hovered && !selected &&
            inputLockTimer <= 0.0f &&
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            ApplySoundPack(p);
            StartSoundPreview();
        }
    }

    float buttonsY = 152.0f + SOUND_PACKS * 58.0f + 8.0f;

    if (RedButton(
        TextFormat("SHOT SOUND: %s", shotSoundEnabled ? "ON" : "OFF"),
        {leftX, buttonsY, colWidth / 2.0f - 5.0f, 44.0f}
    ))
    {
        shotSoundEnabled = !shotSoundEnabled;
        PlaySfx(SND_SHOT);
    }

    if (RedButton(
        "PREVIEW",
        {leftX + colWidth / 2.0f + 5.0f, buttonsY, colWidth / 2.0f - 5.0f, 44.0f}
    ))
        StartSoundPreview();

    if (!soundEnabled)
    {
        DrawTextCustom(
            "SOUND IS OFF IN SETTINGS",
            leftX, buttonsY + 54.0f, 13, GOLD_TARGET
        );
    }

    // ---- right: backgrounds ----
    DrawTextCustom("BACKGROUND", rightX, 108, 23, RED_GLOW);
    DrawRectangle((int)rightX, 140, (int)colWidth, 1, RED_DARK);

    for (int t = 0; t < THEME_COUNT; t++)
    {
        const Theme& theme = themes[t];

        Rectangle row = {rightX, 152.0f + t * 58.0f, colWidth, 52.0f};

        bool hovered = CheckCollisionPointRec(mouse, row);
        bool selected = t == currentTheme;

        DrawRectangleRec(row, selected ? Fade(RED_MAIN, 0.18f) : Fade(BLACK, 0.6f));

        DrawRectangleLinesEx(
            row, selected || hovered ? 2.0f : 1.0f,
            selected ? RED_MAIN : (hovered ? RED_GLOW : Color{50, 50, 50, 255})
        );

        // Little preview swatch in the theme's own colours.
        Rectangle swatch = {row.x + 8.0f, row.y + 6.0f, 64.0f, 40.0f};

        DrawRectangleGradientV(
            (int)swatch.x, (int)swatch.y, (int)swatch.width, 28,
            theme.bgTop, MixColor(theme.bgTop, theme.bgBottom, 1.0f)
        );

        DrawRectangle((int)swatch.x, (int)swatch.y + 28, (int)swatch.width, 12,
            MixColor(theme.floor, theme.wall, 0.5f));

        DrawRectangle((int)swatch.x, (int)swatch.y + 27, (int)swatch.width, 2, theme.accent);
        DrawRectangle((int)swatch.x + 4, (int)swatch.y + 33, (int)swatch.width - 8, 2, theme.stripBase);
        DrawRectangleLinesEx(swatch, 1.0f, Color{90, 90, 90, 255});

        DrawTextCustom(theme.name, row.x + 84, row.y + 7, 19, theme.accentGlow);
        DrawTextCustom(theme.description, row.x + 84, row.y + 31, 13, TEXT_GREY);

        const char* tag = selected ? "ACTIVE" : (hovered ? "CLICK TO USE" : "");

        DrawTextCustom(
            tag,
            row.x + row.width - MeasureCustomText(tag, 13) - 14,
            row.y + 19, 13,
            selected ? RED_GLOW : TEXT_GREY
        );

        if (hovered && !selected &&
            inputLockTimer <= 0.0f &&
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            ApplyTheme(t);
    }

    DrawTextCentered(
        "THEMES CHANGE THE MENUS AND THE 3D ARENA. TARGET COLOURS NEVER CHANGE.",
        cx, height - 100.0f, 13, TEXT_GREY
    );

    if (RedButton("BACK", {cx - 140.0f, height - 70.0f, 280, 50}))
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

    DrawTextCentered(TextFormat("%i", score), cx + 40, 98 + oy, 64, WHITE);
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

        DrawStatRow(labels[i], values[i], x, y, colWidth);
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
