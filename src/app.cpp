// =====================================================================================
//  Mini Map Quest: The Isle Edition  (MMQ: The Isle Edition)  -  v1.2 (Tarkov MMQ family look)
//  A free, shareable map companion for The Isle (Evrima).
//  Native Win32 + GDI+, same technology as Mini Map Quest (Tarkov). No injection, no hooks,
//  no memory reads: the only game-related input is text the game itself puts on the clipboard.
// =====================================================================================
#include "core.h"
#include "net.h"
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <memory>

extern "C" int WebPGetInfo(const uint8_t* data, size_t size, int* w, int* h);
extern "C" uint8_t* WebPDecodeBGRA(const uint8_t* data, size_t size, int* w, int* h);
extern "C" void WebPFree(void* p);

int RunCoreTests(const wchar_t* outPath);

using namespace isle;
using namespace Gdiplus;

static const wchar_t* APP_TITLE = L"MMQ: The Isle Edition";
static const wchar_t* APP_VER = L"1.5";

// ---------------------------------------------------------------- utilities
static std::wstring ExeDir() { wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH); std::wstring s = b; size_t p = s.find_last_of(L"\\/"); return s.substr(0, p); }
static bool FileExists(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static std::string ReadFileBytes(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return "";
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz); std::string s; if (sz.QuadPart > 0 && sz.QuadPart < 200 * 1024 * 1024) { s.resize((size_t)sz.QuadPart); DWORD got = 0; ReadFile(h, &s[0], (DWORD)s.size(), &got, nullptr); s.resize(got); }
    CloseHandle(h); return s; }
static bool WriteFileBytes(const std::wstring& p, const void* d, size_t n) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = WriteFile(h, d, (DWORD)n, &w, nullptr) && w == n; CloseHandle(h); return ok; }
static std::wstring Fmt(const wchar_t* f, ...) { wchar_t b[512]; va_list a; va_start(a, f); vswprintf(b, 512, f, a); va_end(a); return b; }
static std::wstring FmtDist(double m) { if (m < 0) return L"-"; if (m >= 1000) return Fmt(L"%.2f km", m / 1000); return Fmt(L"%.0f m", m); }
static std::wstring FmtAge(ULONGLONG ms) { ULONGLONG s = ms / 1000; if (s < 60) return Fmt(L"%llus", s); if (s < 3600) return Fmt(L"%llum%02llus", s / 60, s % 60); return Fmt(L"%lluh", s / 3600); }
static std::wstring FmtEta(double sec) { if (sec < 0) return L"-"; if (sec < 60) return Fmt(L"%.0f s", sec); if (sec < 3600) return Fmt(L"%d:%02d min", (int)(sec / 60), (int)sec % 60); return Fmt(L"%.1f h", sec / 3600); }
static std::wstring Dir() { return ExeDir(); }
static std::wstring DataDir() {
    std::wstring d = ExeDir(); std::wstring probe = d + L"\\.write_test";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return d; }
    wchar_t la[MAX_PATH]; if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, la))) { std::wstring p = std::wstring(la) + L"\\MiniMapQuest_TheIsle"; CreateDirectoryW(p.c_str(), nullptr); return p; }
    return d; }

// ---------------------------------------------------------------- model
enum PinKind { PK_SANCTUARY, PK_MIGRATION, PK_WATER, PK_NEST, PK_FOOD, PK_DANGER, PK_CUSTOM, PK_RALLY, PK_COUNT };
struct PinStyle { const wchar_t* name; const wchar_t* glyph; Color col; };
static PinStyle PIN[PK_COUNT] = {
    {L"Sanctuary", L"S", Color(255, 120, 220, 140)},
    {L"Migration Zone", L"M", Color(255, 190, 140, 255)},
    {L"Water Source", L"W", Color(255, 80, 180, 255)},
    {L"Nest", L"N", Color(255, 255, 210, 90)},
    {L"Corpse / Food", L"F", Color(255, 230, 120, 80)},
    {L"Danger / KOS Pack", L"!", Color(255, 255, 70, 70)},
    {L"Custom", L"*", Color(255, 230, 230, 230)},
    {L"Rally / Ping", L"R", Color(255, 255, 170, 40)},
};
struct Pin { std::wstring id, name, owner; int kind = PK_CUSTOM; double x = 0, y = 0, z = 0; bool shared = false; ULONGLONG created = 0, until = 0;
    int scale = 1; bool fav = false; bool hasCol = false; Color col = Color(255, 230, 230, 230); };   // v1.4: per-pin 1x/2x/3x, favorite star, custom color (missing in old pins_isle.json = defaults)

struct Peer {
    std::wstring id, name, dino, stage; int col = 0; double x = 0, y = 0, z = 0, heading = -1; bool hasPos = false;
    ULONGLONG seen = 0, posSeen = 0; long seq = 0; bool sim = false; std::vector<std::pair<double, double>> trail;
};
static Color PEERCOL[8] = {Color(255, 255, 64, 64), Color(255, 186, 104, 255), Color(255, 0, 229, 255), Color(255, 255, 235, 59), Color(255, 255, 145, 0), Color(255, 118, 255, 3), Color(255, 255, 64, 190), Color(255, 255, 255, 255)};
static const wchar_t* PEERCOLNAME[8] = {L"Red", L"Purple", L"Cyan", L"Yellow", L"Orange", L"Lime", L"Pink", L"White"};

struct TrailPt { double x, y; ULONGLONG t; };

struct Settings {
    int winX = CW_USEDEFAULT, winY = CW_USEDEFAULT, winW = 760, winH = 600;
    int opacity = 100;         // v0.1.4: main window is always fully opaque (no main-map opacity control)
    bool clickThrough = false, topmost = false, trail = true, compass = true, follow = false, roster = true, toolbar = true;
    bool snapZoomGps = true;   // v1.5: a GPS clipboard copy snaps the main map to you and zooms in (never zooms out); panning does not turn this off
    bool showWater = true, showLocations = true, showSanct = true, showMigr = true, showGrid = true, peerTrails = true;
    bool hotkeys = false, demoPeers = true;
    double speed = 5.0;        // assumed travel speed m/s for ETA
    std::wstring name = L"Player", dino = L"", stage = L"Adult", room, mapImage, mapCal, brokerUrl;
    int color = 0;
    bool firstRunDone = false, helpSeen = false;
    // ---- v1.1: MMQ family layout ----
    double fullScale = 0, fullCx = 0.5, fullCy = 0.5;          // full-map view (zoom + centre), saved separately from mini
    bool miniMode = false;                                     // Mini-Map mode on/off
    int miniX = CW_USEDEFAULT, miniY = CW_USEDEFAULT, miniW = 360, miniH = 360;
    int miniOpacity = 90;
    double miniScale = 0, miniCx = 0.5, miniCy = 0.5;
    bool miniControls = true; int miniCtrlScale = 130;         // compact mini controls, 130% like Tarkov MMQ
    bool miniFollow = true;                                    // mini map keeps centred on you
    bool miniTopmost = true, miniClickThrough = false;         // v1.2: floating Mini-Map window own always-on-top / click-through lock
    int sizePlayer = 100, sizePack = 100, sizePoi = 100, sizePin = 100;   // percent
    bool markerTrack = false;                                  // false = Fixed screen size, true = Track zoom
    bool numpad = true;                                        // numpad keys while the overlay has focus
    bool showPins = true, showPack = true;
    bool spawnAnimal = true, spawnPlant = true, spawnMineral = false;
    bool showSpawns = false;
    bool rightStrip = true;
    std::wstring goals;                                        // Quests & Survival Goals checklist "0110..."
    // ---- v0.1.3 ----
    int mapStyle = 0;                                          // 0 = VulnonaMAP Detailed, 1 = IsleMaps Light (clean), 2 = IsleMaps Dark (night)
    int zoneOpacity = 100;                                     // Migration / Sanctuary zone opacity percent (0..200)
    int secondaryRegions = 0;                                  // 0 = Auto (reveal when zoomed in), 1 = On, 2 = Off
    // ---- v0.1.4 ----
    bool showSecondary = true;                                 // Secondary Regions / POIs layer on/off (mode Auto/On/Off still applies)
    bool showRegions = true;                                   // Primary Regions layer on/off
};

static HWND g_hwnd = nullptr;
static Settings g_set;
static std::wstring g_dataDir;
static Calibration g_cal;
static PoiData g_pois;
static Bitmap* g_map = nullptr; static Bitmap* g_water = nullptr; static std::wstring g_mapSource = L"built-in";
static ULONG_PTR g_gdip = 0;

// player
static bool g_hasPos = false; static double g_px = 0, g_py = 0, g_pz = 0; static double g_heading = -1; static ULONGLONG g_posTime = 0;
static std::wstring g_lastClip; static std::wstring g_posSource = L"";
static std::vector<TrailPt> g_trail;
static DWORD g_clipSeq = 0;

// view
static double g_scale = 0.1;     // screen px per map px (map px = normalized * 7800)
static double g_cx = 0.5, g_cy = 0.5;   // view center (normalized)
static bool g_dragging = false; static POINT g_dragStart{}; static double g_dragCx, g_dragCy; static bool g_dragMoved = false;

static std::vector<Pin> g_pins;
static std::map<std::wstring, Peer> g_peers;
static int g_targetType = 0; static std::wstring g_targetId;   // 0 none, 1 pin, 2 peer
static std::wstring g_myId;
static bool g_demo = false; static double g_demoT = 0; static ULONGLONG g_demoLast = 0;
static std::wstring g_status; static ULONGLONG g_statusUntil = 0;
static bool g_showHelp = false;
static std::wstring g_hoverTip; static POINT g_hoverPt{};
static POINT g_cursorPt{}; static bool g_cursorOnMap = false;

// pack
static Room* g_room = nullptr; static NetConn* g_nc = nullptr; static long g_seq = 0; static ULONGLONG g_lastHello = 0, g_lastPosSent = 0; static bool g_posDirty = false;
static std::wstring g_roomPretty;

static const UINT WM_NET_IN = WM_APP + 1, WM_NET_STATE = WM_APP + 2, WM_DL_DONE = WM_APP + 3;
static const int T_TICK = 1, T_CLIP = 2;
enum { HK_CLICK = 1, HK_CENTER = 2, HK_ROSTER = 3, HK_PING = 4, HK_DEMO = 5, HK_ZIN = 6, HK_ZOUT = 7, HK_TRAIL = 8 };

static void Log(const std::wstring& s) {
    std::wstring p = g_dataDir + L"\\MiniMapQuest_TheIsle.log";
    HANDLE h = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st; GetLocalTime(&st); std::string line = ToUtf8(Fmt(L"%04d-%02d-%02d %02d:%02d:%02d  ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond) + s + L"\r\n");
    DWORD w; WriteFile(h, line.data(), (DWORD)line.size(), &w, nullptr); CloseHandle(h); }
static void SetStatus(const std::wstring& s, int ms = 5000) { g_status = s; g_statusUntil = GetTickCount64() + ms; if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE); }

// ---------------------------------------------------------------- v1.1 view modes
static bool g_miniMode = false;
static HWND g_miniHwnd = nullptr; static bool g_miniOpen = false;
static std::vector<Spawn> g_spawns;
static bool g_showQuests = false, g_showLayers = false;
static void StoreCurrentView();
static void SetMiniMode(bool on);
static bool g_fullscreen = false;
static void ApplyMiniOpacity();
static void SaveMiniRect();
static void MiniFollowPlayer();
static void ApplyMiniStyles();
static void HandleCommand(int id);
static double FitScale();

// ---------------------------------------------------------------- settings
static std::wstring IniPath() { return g_dataDir + L"\\MiniMapQuest_TheIsle.ini"; }
static int IniInt(const wchar_t* k, int def) { return GetPrivateProfileIntW(L"isle", k, def, IniPath().c_str()); }
static std::wstring IniStr(const wchar_t* k, const wchar_t* def) { wchar_t b[1024]; GetPrivateProfileStringW(L"isle", k, def, b, 1024, IniPath().c_str()); return b; }
static void IniSet(const wchar_t* k, const std::wstring& v) { WritePrivateProfileStringW(L"isle", k, v.c_str(), IniPath().c_str()); }
static void LoadLayerStyles();
static void SaveLayerStyles();
static void LoadSettings() {
    Settings& s = g_set;
    s.winX = IniInt(L"win_x", CW_USEDEFAULT); s.winY = IniInt(L"win_y", CW_USEDEFAULT); s.winW = IniInt(L"win_w", 760); s.winH = IniInt(L"win_h", 600);
    s.opacity = 100;   // v0.1.4: main map is always fully solid; any saved opacity is ignored
    s.clickThrough = IniInt(L"click_through", 0) != 0; s.topmost = IniInt(L"always_on_top", 0) != 0; s.trail = IniInt(L"trail", 1) != 0;   // main window is not always-on-top by default, so Alt-Tab works
    s.compass = IniInt(L"compass_ring", 1) != 0; s.follow = IniInt(L"follow_player", 0) != 0; s.snapZoomGps = IniInt(L"snap_zoom_gps", 1) != 0; s.roster = IniInt(L"roster", 1) != 0; s.toolbar = IniInt(L"toolbar", 1) != 0;
    s.showWater = IniInt(L"layer_water", 1) != 0; s.showLocations = IniInt(L"layer_locations", 1) != 0; s.showSanct = IniInt(L"layer_sanctuaries", 1) != 0;
    s.showMigr = IniInt(L"layer_migrations", 1) != 0; s.showGrid = IniInt(L"grid", 1) != 0; s.peerTrails = IniInt(L"pack_trails", 1) != 0;
    s.hotkeys = IniInt(L"hotkeys", 0) != 0; s.demoPeers = IniInt(L"demo_packmates", 1) != 0;
    s.speed = _wtof(IniStr(L"travel_speed_mps", L"5.0").c_str()); if (s.speed < 0.2 || s.speed > 40) s.speed = 5.0;
    s.name = IniStr(L"name", L"Player"); s.dino = IniStr(L"dino", L""); s.stage = IniStr(L"growth", L"Adult"); s.room = IniStr(L"last_room", L"");
    s.mapImage = IniStr(L"custom_map_image", L""); s.mapCal = IniStr(L"custom_map_calibration", L""); s.color = IniInt(L"color", 0) % 8;
    s.firstRunDone = IniInt(L"first_run_done", 0) != 0; s.helpSeen = IniInt(L"help_seen", 0) != 0;
    s.fullScale = _wtof(IniStr(L"full_zoom", L"0").c_str()); s.fullCx = _wtof(IniStr(L"full_cx", L"0.5").c_str()); s.fullCy = _wtof(IniStr(L"full_cy", L"0.5").c_str());
    s.miniMode = IniInt(L"mini_mode", 0) != 0;
    s.miniX = IniInt(L"mini_x", CW_USEDEFAULT); s.miniY = IniInt(L"mini_y", CW_USEDEFAULT); s.miniW = IniInt(L"mini_w", 360); s.miniH = IniInt(L"mini_h", 360);
    s.miniOpacity = std::clamp(IniInt(L"mini_opacity", 90), 20, 100);
    s.miniScale = _wtof(IniStr(L"mini_zoom", L"0").c_str()); s.miniCx = _wtof(IniStr(L"mini_cx", L"0.5").c_str()); s.miniCy = _wtof(IniStr(L"mini_cy", L"0.5").c_str());
    s.miniControls = IniInt(L"mini_controls", 1) != 0; s.miniCtrlScale = ClampPct(IniInt(L"mini_ctrl_scale", 130), 50, 250);
    s.miniFollow = IniInt(L"mini_follow", 1) != 0;
    s.miniTopmost = IniInt(L"mini_topmost", 1) != 0; s.miniClickThrough = IniInt(L"mini_click_through", 0) != 0;
    s.sizePlayer = ClampPct(IniInt(L"size_player", 100), 40, 300); s.sizePack = ClampPct(IniInt(L"size_packmates", 100), 40, 300);
    s.sizePoi = ClampPct(IniInt(L"size_poi", 100), 40, 300); s.sizePin = ClampPct(IniInt(L"size_pins", 100), 40, 300);
    s.markerTrack = IniStr(L"marker_scaling", L"fixed") == L"track";
    s.numpad = IniInt(L"numpad", 1) != 0;
    s.showPins = IniInt(L"layer_pins", 1) != 0; s.showPack = IniInt(L"layer_packmates", 1) != 0;
    s.showSpawns = IniInt(L"layer_spawns", 0) != 0;
    s.spawnAnimal = IniInt(L"spawn_animals", 1) != 0; s.spawnPlant = IniInt(L"spawn_plants", 1) != 0; s.spawnMineral = IniInt(L"spawn_minerals", 0) != 0;
    s.rightStrip = false;   // v0.1.4: the right-edge strip duplicated the bottom layer bar; removed
    s.goals = IniStr(L"survival_goals", L"");
    { std::wstring ms = IniStr(L"map_style", L"detailed"); s.mapStyle = (ms == L"light" || ms == L"islemaps_light" || ms == L"simple") ? 1 : (ms == L"dark" || ms == L"islemaps_dark") ? 2 : 0; }
    s.zoneOpacity = std::clamp(IniInt(L"zone_opacity", 100), 0, 200);
    { std::wstring sr = IniStr(L"secondary_regions", L"auto"); s.secondaryRegions = sr == L"on" ? 1 : sr == L"off" ? 2 : 0; }
    s.showSecondary = IniInt(L"layer_secondary", 1) != 0; s.showRegions = IniInt(L"layer_regions", 1) != 0;
    LoadLayerStyles();
}
static void SaveSettings() {
    Settings& s = g_set;
    if (g_hwnd && !IsIconic(g_hwnd) && !g_fullscreen) { RECT r; GetWindowRect(g_hwnd, &r);
        s.winX = r.left; s.winY = r.top; s.winW = r.right - r.left; s.winH = r.bottom - r.top; }
    SaveMiniRect();
    IniSet(L"win_x", std::to_wstring(s.winX)); IniSet(L"win_y", std::to_wstring(s.winY)); IniSet(L"win_w", std::to_wstring(s.winW)); IniSet(L"win_h", std::to_wstring(s.winH));
    IniSet(L"opacity", std::to_wstring(s.opacity)); IniSet(L"click_through", s.clickThrough ? L"1" : L"0"); IniSet(L"always_on_top", s.topmost ? L"1" : L"0");
    IniSet(L"trail", s.trail ? L"1" : L"0"); IniSet(L"compass_ring", s.compass ? L"1" : L"0"); IniSet(L"follow_player", s.follow ? L"1" : L"0"); IniSet(L"snap_zoom_gps", s.snapZoomGps ? L"1" : L"0"); IniSet(L"roster", s.roster ? L"1" : L"0");
    IniSet(L"toolbar", s.toolbar ? L"1" : L"0"); IniSet(L"layer_water", s.showWater ? L"1" : L"0"); IniSet(L"layer_locations", s.showLocations ? L"1" : L"0");
    IniSet(L"layer_sanctuaries", s.showSanct ? L"1" : L"0"); IniSet(L"layer_migrations", s.showMigr ? L"1" : L"0"); IniSet(L"grid", s.showGrid ? L"1" : L"0"); IniSet(L"pack_trails", s.peerTrails ? L"1" : L"0");
    IniSet(L"hotkeys", s.hotkeys ? L"1" : L"0"); IniSet(L"demo_packmates", s.demoPeers ? L"1" : L"0"); IniSet(L"travel_speed_mps", Fmt(L"%.1f", s.speed));
    IniSet(L"name", s.name); IniSet(L"dino", s.dino); IniSet(L"growth", s.stage); IniSet(L"last_room", s.room); IniSet(L"color", std::to_wstring(s.color));
    IniSet(L"custom_map_image", s.mapImage); IniSet(L"custom_map_calibration", s.mapCal);
    IniSet(L"first_run_done", s.firstRunDone ? L"1" : L"0"); IniSet(L"help_seen", s.helpSeen ? L"1" : L"0");
    if (!g_miniMode) { s.fullScale = g_scale; s.fullCx = g_cx; s.fullCy = g_cy; }   // while the floating Mini-Map paints, g_scale holds the mini view
    else { s.miniScale = g_scale; s.miniCx = g_cx; s.miniCy = g_cy; }
    IniSet(L"full_zoom", Fmt(L"%.5f", s.fullScale)); IniSet(L"full_cx", Fmt(L"%.5f", s.fullCx)); IniSet(L"full_cy", Fmt(L"%.5f", s.fullCy));
    IniSet(L"mini_mode", s.miniMode ? L"1" : L"0");
    IniSet(L"mini_x", std::to_wstring(s.miniX)); IniSet(L"mini_y", std::to_wstring(s.miniY)); IniSet(L"mini_w", std::to_wstring(s.miniW)); IniSet(L"mini_h", std::to_wstring(s.miniH));
    IniSet(L"mini_opacity", std::to_wstring(s.miniOpacity)); IniSet(L"mini_zoom", Fmt(L"%.5f", s.miniScale)); IniSet(L"mini_cx", Fmt(L"%.5f", s.miniCx)); IniSet(L"mini_cy", Fmt(L"%.5f", s.miniCy));
    IniSet(L"mini_controls", s.miniControls ? L"1" : L"0"); IniSet(L"mini_ctrl_scale", std::to_wstring(s.miniCtrlScale)); IniSet(L"mini_follow", s.miniFollow ? L"1" : L"0"); IniSet(L"mini_topmost", s.miniTopmost ? L"1" : L"0"); IniSet(L"mini_click_through", s.miniClickThrough ? L"1" : L"0");
    IniSet(L"size_player", std::to_wstring(s.sizePlayer)); IniSet(L"size_packmates", std::to_wstring(s.sizePack)); IniSet(L"size_poi", std::to_wstring(s.sizePoi)); IniSet(L"size_pins", std::to_wstring(s.sizePin));
    IniSet(L"marker_scaling", s.markerTrack ? L"track" : L"fixed"); IniSet(L"numpad", s.numpad ? L"1" : L"0");
    IniSet(L"layer_pins", s.showPins ? L"1" : L"0"); IniSet(L"layer_packmates", s.showPack ? L"1" : L"0"); IniSet(L"layer_spawns", s.showSpawns ? L"1" : L"0");
    IniSet(L"spawn_animals", s.spawnAnimal ? L"1" : L"0"); IniSet(L"spawn_plants", s.spawnPlant ? L"1" : L"0"); IniSet(L"spawn_minerals", s.spawnMineral ? L"1" : L"0");
    IniSet(L"right_layer_strip", s.rightStrip ? L"1" : L"0"); IniSet(L"survival_goals", s.goals);
    IniSet(L"map_style", s.mapStyle == 1 ? L"light" : s.mapStyle == 2 ? L"dark" : L"detailed");
    IniSet(L"zone_opacity", std::to_wstring(s.zoneOpacity));
    IniSet(L"secondary_regions", s.secondaryRegions == 1 ? L"on" : s.secondaryRegions == 2 ? L"off" : L"auto");
    IniSet(L"layer_secondary", s.showSecondary ? L"1" : L"0"); IniSet(L"layer_regions", s.showRegions ? L"1" : L"0");
    SaveLayerStyles();
}


// ================================================================ v0.1.4 per-layer styles (colour / size / opacity), saved in [layer_styles]
enum { LY_SANCT, LY_MIGR, LY_WATER, LY_FOOD, LY_REGION, LY_SECONDARY, LY_POI, LY_PLAYER, LY_PACK, LY_TRAIL, LY_COUNT };
static const wchar_t* LYKEY[LY_COUNT] = {L"sanctuaries", L"migrations", L"water", L"food", L"regions", L"secondary", L"pois", L"player", L"pack", L"trail"};
static const wchar_t* LYNAME[LY_COUNT] = {L"Sanctuaries", L"Migrations", L"Water", L"Food / AI Spawns", L"Primary Regions", L"Secondary Regions", L"POIs / Pins", L"Player Marker", L"Pack", L"Trail"};
static const wchar_t* LYCHIP[LY_COUNT] = {L"Sanctuaries", L"Migrations", L"Water", L"Food", L"Regions", L"POIs", L"Pins", L"Player", L"Pack", L"Trail"};
static const Color LYDEF[LY_COUNT] = {Color(255, 80, 255, 120), Color(255, 215, 120, 255), Color(255, 70, 175, 255), Color(255, 255, 120, 90), Color(255, 255, 250, 235),
    Color(255, 226, 214, 180), Color(255, 255, 214, 48), Color(255, 255, 200, 30), Color(255, 255, 150, 210), Color(255, 80, 210, 190)};
struct LyStyle { bool hasCol = false; Color col; int size = 100; int opacity = 100; };
static LyStyle g_ly[LY_COUNT];
static const int LY_SIZE_MIN = 25, LY_SIZE_MAX = 200, LY_OP_MIN = 15, LY_OP_MAX = 200;
static const Color LYPAL[] = {Color(255,255,70,70), Color(255,255,150,40), Color(255,255,225,50), Color(255,120,230,90), Color(255,60,220,170), Color(255,70,190,255),
    Color(255,90,120,255), Color(255,180,110,255), Color(255,255,110,200), Color(255,245,245,245), Color(255,170,175,185), Color(255,40,44,52)};
static const int LYPAL_N = 12;

static std::wstring LyHex(Color c) { return Fmt(L"#%02X%02X%02X", c.GetR(), c.GetG(), c.GetB()); }
static bool ParseHex(std::wstring s, Color& out) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L'#')) s.erase(s.begin());
    if (s.size() != 6) return false; unsigned v = 0;
    for (wchar_t c : s) { v <<= 4; if (c >= L'0' && c <= L'9') v |= c - L'0'; else if (c >= L'a' && c <= L'f') v |= c - L'a' + 10; else if (c >= L'A' && c <= L'F') v |= c - L'A' + 10; else return false; }
    out = Color(255, (BYTE)(v >> 16), (BYTE)(v >> 8), (BYTE)v); return true;
}
static Color LyColor(int i, Color def) { return g_ly[i].hasCol ? Color(255, g_ly[i].col.GetR(), g_ly[i].col.GetG(), g_ly[i].col.GetB()) : def; }
static Color LySwatch(int i) { return g_ly[i].hasCol ? g_ly[i].col : LYDEF[i]; }
static BYTE LyA(int i, int base) { return (BYTE)std::clamp(base * g_ly[i].opacity / 100.0, 0.0, 255.0); }
static Color LyCA(int i, Color def, int baseAlpha) { Color c = LyColor(i, def); return Color(LyA(i, baseAlpha), c.GetR(), c.GetG(), c.GetB()); }
static float LyK(int i) { return g_ly[i].size / 100.f; }
static Color Lighten(Color c, int amt) { return Color(c.GetA(), (BYTE)std::min(255, c.GetR() + amt), (BYTE)std::min(255, c.GetG() + amt), (BYTE)std::min(255, c.GetB() + amt)); }

static void ResetLayerStyle(int i) { g_ly[i] = LyStyle(); }
static void ResetAllLayerStyles() { for (int i = 0; i < LY_COUNT; i++) ResetLayerStyle(i); }
static void SaveLayerStyles() {
    for (int i = 0; i < LY_COUNT; i++) { std::wstring k = LYKEY[i];
        WritePrivateProfileStringW(L"layer_styles", (k + L"_color").c_str(), (g_ly[i].hasCol ? LyHex(g_ly[i].col) : std::wstring(L"default")).c_str(), IniPath().c_str());
        WritePrivateProfileStringW(L"layer_styles", (k + L"_size").c_str(), std::to_wstring(g_ly[i].size).c_str(), IniPath().c_str());
        WritePrivateProfileStringW(L"layer_styles", (k + L"_opacity").c_str(), std::to_wstring(g_ly[i].opacity).c_str(), IniPath().c_str());
    }
}
static std::wstring LyIni(const std::wstring& k) { wchar_t b[64]; GetPrivateProfileStringW(L"layer_styles", k.c_str(), L"", b, 64, IniPath().c_str()); return b; }
static void LoadLayerStyles() {
    for (int i = 0; i < LY_COUNT; i++) { std::wstring k = LYKEY[i]; LyStyle& L = g_ly[i]; L = LyStyle();
        std::wstring co = LyIni(k + L"_color"), sz = LyIni(k + L"_size"), op = LyIni(k + L"_opacity");
        Color c; if (!co.empty() && co != L"default" && ParseHex(co, c)) { L.hasCol = true; L.col = c; }
        if (!sz.empty()) L.size = std::clamp(_wtoi(sz.c_str()), LY_SIZE_MIN, LY_SIZE_MAX);
        if (!op.empty()) L.opacity = std::clamp(_wtoi(op.c_str()), LY_OP_MIN, LY_OP_MAX);
        // migrate v0.1.3 global sizes / zone opacity when this layer has no v0.1.4 entry yet
        if (sz.empty()) { int old = -1; if (i == LY_PLAYER) old = g_set.sizePlayer; else if (i == LY_PACK) old = g_set.sizePack; else if (i == LY_POI) old = g_set.sizePin; else if (i == LY_REGION || i == LY_SECONDARY) old = g_set.sizePoi;
            if (old > 0) L.size = std::clamp(old, LY_SIZE_MIN, LY_SIZE_MAX); }
        if (op.empty() && (i == LY_SANCT || i == LY_MIGR) && g_set.zoneOpacity != 100) L.opacity = std::clamp(g_set.zoneOpacity, LY_OP_MIN, LY_OP_MAX);
    }
}

// ---------------------------------------------------------------- pins persistence
static std::wstring PinsPath() { return g_dataDir + L"\\pins_isle.json"; }
static void SavePins() {
    JV a = JV::Arr();
    for (auto& p : g_pins) { if (p.kind == PK_RALLY) continue; JV o = JV::Obj(); o.set("id", JV::Str(ToUtf8(p.id))); o.set("name", JV::Str(ToUtf8(p.name))); o.set("owner", JV::Str(ToUtf8(p.owner)));
        o.set("kind", JV::Num(p.kind)); o.set("x", JV::Num(p.x)); o.set("y", JV::Num(p.y)); o.set("z", JV::Num(p.z)); o.set("shared", JV::Bool(p.shared));
        if (p.scale != 1) o.set("scale", JV::Num(p.scale));
        if (p.fav) o.set("fav", JV::Bool(true));
        if (p.hasCol) o.set("color", JV::Str(ToUtf8(LyHex(p.col))));
        a.a.push_back(o); }
    std::string s = JsonDump(a); WriteFileBytes(PinsPath(), s.data(), s.size());
}
static void LoadPins() {
    std::string s = ReadFileBytes(PinsPath()); JV a; if (s.empty() || !JsonParse(s, a) || a.t != JV::ARR) return;
    for (auto& o : a.a) { Pin p; p.id = FromUtf8(JStr(o, "id")); p.name = FromUtf8(JStr(o, "name")); p.owner = FromUtf8(JStr(o, "owner")); p.kind = std::clamp((int)JNum(o, "kind"), 0, PK_COUNT - 1);
        p.x = JNum(o, "x"); p.y = JNum(o, "y"); p.z = JNum(o, "z"); p.shared = JBool(o, "shared");
        p.scale = std::clamp((int)JNum(o, "scale", 1), 1, 3); p.fav = JBool(o, "fav", false);
        std::wstring pc = FromUtf8(JStr(o, "color")); Color cc; if (!pc.empty() && ParseHex(pc, cc)) { p.hasCol = true; p.col = cc; }
        g_pins.push_back(p); }
}
// v1.4: per-icon Highlight / Favorite scale for built-in map icons (POIs, water, sanctuaries, migrations, food / AI spawns)
struct IconFav { std::wstring key; int scale = 1; };
static std::vector<IconFav> g_iconFav;
static std::wstring IconFavPath() { return g_dataDir + L"\\icon_favorites.json"; }
static std::wstring IconKey(const wchar_t* kind, const std::wstring& name, double x, double y) {
    return std::wstring(kind) + L":" + name + L":" + std::to_wstring((long long)llround(x)) + L":" + std::to_wstring((long long)llround(y));
}
static int IconScale(const std::wstring& key) { for (auto& f : g_iconFav) if (f.key == key) return std::clamp(f.scale, 1, 3); return 1; }
static void SaveIconFavs() {
    JV a = JV::Arr();
    for (auto& f : g_iconFav) if (f.scale > 1) { JV o = JV::Obj(); o.set("key", JV::Str(ToUtf8(f.key))); o.set("scale", JV::Num(f.scale)); a.a.push_back(o); }
    std::string s = JsonDump(a); WriteFileBytes(IconFavPath(), s.data(), s.size());
}
static void LoadIconFavs() {
    g_iconFav.clear();
    std::string s = ReadFileBytes(IconFavPath()); JV a; if (s.empty() || !JsonParse(s, a) || a.t != JV::ARR) return;
    for (auto& o : a.a) { IconFav f; f.key = FromUtf8(JStr(o, "key")); f.scale = std::clamp((int)JNum(o, "scale", 1), 1, 3); if (!f.key.empty() && f.scale > 1) g_iconFav.push_back(f); }
}
static void SetIconScale(const std::wstring& key, int scale) {
    scale = std::clamp(scale, 1, 3);
    for (auto it = g_iconFav.begin(); it != g_iconFav.end(); ++it) if (it->key == key) { if (scale <= 1) g_iconFav.erase(it); else it->scale = scale; SaveIconFavs(); return; }
    if (scale > 1) { g_iconFav.push_back({key, scale}); SaveIconFavs(); }
}
static void DrawFavStar(Graphics& g, float x, float y, float size);

static std::wstring NewId() { unsigned char r[6]; RandomBytes(r, 6); return FromUtf8(Hex(r, 6)); }

// ---------------------------------------------------------------- map loading
static Bitmap* BitmapFromMemory(const void* data, size_t n) {
    if (n > 12 && memcmp(data, "RIFF", 4) == 0 && memcmp((const char*)data + 8, "WEBP", 4) == 0) {
        int w = 0, h = 0; uint8_t* px = WebPDecodeBGRA((const uint8_t*)data, n, &w, &h); if (!px) return nullptr;
        Bitmap* b = new Bitmap(w, h, PixelFormat32bppARGB); BitmapData bd;
        Rect lr(0, 0, w, h); if (b->LockBits(&lr, ImageLockModeWrite, PixelFormat32bppARGB, &bd) == Ok) {
            for (int y = 0; y < h; y++) memcpy((BYTE*)bd.Scan0 + (size_t)y * bd.Stride, px + (size_t)y * w * 4, (size_t)w * 4);
            b->UnlockBits(&bd);
        }
        WebPFree(px); return b;
    }
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, n); if (!hg) return nullptr; void* p = GlobalLock(hg); memcpy(p, data, n); GlobalUnlock(hg);
    IStream* st = nullptr; if (CreateStreamOnHGlobal(hg, TRUE, &st) != S_OK) { GlobalFree(hg); return nullptr; }
    Bitmap* tmp = Bitmap::FromStream(st); Bitmap* out = nullptr;
    if (tmp && tmp->GetLastStatus() == Ok) out = tmp->Clone(0, 0, (INT)tmp->GetWidth(), (INT)tmp->GetHeight(), PixelFormat32bppARGB);
    delete tmp; st->Release(); return out;
}
static Bitmap* LoadBitmapFile(const std::wstring& p) { std::string s = ReadFileBytes(p); if (s.empty()) return nullptr; return BitmapFromMemory(s.data(), s.size()); }
static std::string LoadResourceBytes(int id) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); if (!r) return ""; HGLOBAL g = LoadResource(nullptr, r); if (!g) return "";
    return std::string((const char*)LockResource(g), SizeofResource(nullptr, r)); }

static std::wstring DownloadedMapPath() { return g_dataDir + L"\\maps\\gateway_basemap.webp"; }
static std::wstring DownloadedWaterPath() { return g_dataDir + L"\\maps\\gateway_water.webp"; }
static std::wstring IsleLightPath() { return g_dataDir + L"\\maps\\islemaps_light.png"; }
static std::wstring IsleDarkPath() { return g_dataDir + L"\\maps\\islemaps_dark.png"; }
static std::wstring IsleWaterPath() { return g_dataDir + L"\\maps\\islemaps_water.png"; }

// v0.1.3 map styles. IsleMaps images are 2500x2500 and cover a slightly larger frame than VulnonaMAP.
// IsleMaps (leaflet imageOverlay bounds [[-616,-560],[618,674]], game latitude = -leaflet lat):
//   world X -618,000 (top) .. 616,000 (bottom), world Y -560,000 (left) .. 674,000 (right).
static Bitmap* g_isleLight = nullptr; static Bitmap* g_isleDark = nullptr; static Bitmap* g_isleWater = nullptr;
static const wchar_t* STYLE_NAME[3] = {L"Detailed", L"Light", L"Dark"};
static const wchar_t* STYLE_LONG[3] = {L"VulnonaMAP (Detailed)", L"IsleMaps Light (Clean)", L"IsleMaps Dark (Night)"};
static const double ISLE_MIN_X = -618000.0, ISLE_MAX_X = 616000.0, ISLE_MIN_Y = -560000.0, ISLE_MAX_Y = 674000.0;
static Bitmap* LoadBitmapIfExists(const std::wstring& p) { if (!FileExists(p)) return nullptr; Bitmap* b = LoadBitmapFile(p); if (b && (b->GetWidth() < 100 || b->GetLastStatus() != Ok)) { delete b; return nullptr; } return b; }
static bool g_customActive = false;

static void LoadMapImage() {
    delete g_map; g_map = nullptr; delete g_water; g_water = nullptr;
    delete g_isleLight; g_isleLight = nullptr; delete g_isleDark; g_isleDark = nullptr; delete g_isleWater; g_isleWater = nullptr;
    g_customActive = false;
    if (!g_set.mapImage.empty() && FileExists(g_set.mapImage)) { g_map = LoadBitmapFile(g_set.mapImage); if (g_map) { g_mapSource = L"custom map"; g_customActive = true; return; } }
    for (const wchar_t* n : {L"\\maps\\gateway_basemap.webp", L"\\maps\\gateway_basemap.png", L"\\maps\\gateway_basemap.jpg", L"\\maps\\gateway.png"}) {
        std::wstring p = g_dataDir + n; if (FileExists(p)) { g_map = LoadBitmapFile(p); if (g_map) { g_mapSource = L"Gateway (downloaded)"; break; } }
    }
    for (const wchar_t* n : {L"\\maps\\gateway_water.webp", L"\\maps\\gateway_water.png"}) { std::wstring p = g_dataDir + n; if (FileExists(p)) { g_water = LoadBitmapFile(p); if (g_water) break; } }
    g_isleLight = LoadBitmapIfExists(IsleLightPath());
    g_isleDark = LoadBitmapIfExists(IsleDarkPath());
    g_isleWater = LoadBitmapIfExists(IsleWaterPath());
    if (!g_map) g_mapSource = L"built-in stylized map";
}
// Which style is actually drawn (falls back to another downloaded style, then the built-in map, if the chosen one is not cached yet)
static int EffectiveStyle() {
    if (g_customActive) return -1;
    int st = std::clamp(g_set.mapStyle, 0, 2);
    auto have = [&](int k) { return k == 0 ? g_map != nullptr : k == 1 ? g_isleLight != nullptr : g_isleDark != nullptr; };
    if (have(st)) return st;
    for (int k = 0; k < 3; k++) if (have(k)) return k;
    return -2;   // nothing downloaded: built-in stylized map
}
static bool StyleCached(int k) { return k == 0 ? (g_map != nullptr && !g_customActive) : k == 1 ? g_isleLight != nullptr : g_isleDark != nullptr; }
static void LoadMapData() {
    std::string cal = ReadFileBytes(g_dataDir + L"\\maps\\gateway_calibration.json");
    if (!g_set.mapCal.empty() && FileExists(g_set.mapCal)) cal = ReadFileBytes(g_set.mapCal);
    if (cal.empty()) cal = LoadResourceBytes(101);
    std::string err; if (!ParseCalibration(cal, g_cal, &err)) Log(L"calibration load failed: " + FromUtf8(err));
    std::string pois = ReadFileBytes(g_dataDir + L"\\maps\\gateway_pois.json"); if (pois.empty()) pois = LoadResourceBytes(102);
    ParsePois(pois, g_pois);
    std::string sp = ReadFileBytes(g_dataDir + L"\\maps\\gateway_spawns.json"); if (sp.empty()) sp = LoadResourceBytes(103);
    ParseSpawns(sp, g_spawns);
    LoadMapImage();
}

static void StartStyleDownload(int style);
static bool g_downloading;
// ---------------------------------------------------------------- v0.1.3 map style switching
static void SetMapStyle(int style) {
    style = std::clamp(style, 0, 2);
    bool wasCustom = !g_set.mapImage.empty();
    g_set.mapStyle = style;
    if (wasCustom) {   // a custom map image would otherwise hide every style switch
        g_set.mapImage.clear(); g_set.mapCal.clear(); LoadMapData();
    }
    SaveSettings();
    if (StyleCached(style)) {
        SetStatus(Fmt(L"Map style: %ls", STYLE_LONG[style]), 4000);
        if (style > 0 && !g_isleWater && !g_downloading) StartStyleDownload(style);   // fetch the matching IsleMaps water layer once
    } else {
        StartStyleDownload(style);
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
    if (g_miniHwnd && IsWindowVisible(g_miniHwnd)) InvalidateRect(g_miniHwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------- download thread
struct DlResult { bool ok = false; std::wstring msg; int style = 0; };
static bool FetchImageTo(const std::wstring& url, const std::wstring& path, size_t minBytes, std::wstring& err, int& st, int* w = nullptr, int* h = nullptr) {
    Bytes img; st = HttpsGet(url, img, err);
    if (st != 200 || img.size() < minBytes) { if (st == 200) err = L"unexpected file size"; return false; }
    Bitmap* b = BitmapFromMemory(img.data(), img.size());
    bool ok = b && b->GetWidth() > 100;
    if (ok) { if (w) *w = (int)b->GetWidth(); if (h) *h = (int)b->GetHeight(); WriteFileBytes(path, img.data(), img.size()); }
    else err = L"downloaded file could not be decoded as an image";
    delete b; return ok;
}
static DWORD WINAPI DownloadThread(LPVOID param) {
    DlResult* r = new DlResult(); r->style = (int)(INT_PTR)param;
    CreateDirectoryW((g_dataDir + L"\\maps").c_str(), nullptr);
    std::wstring err; int st = 0;
    if (r->style == 0) {
        int w = 0, h = 0;
        if (g_cal.basemapUrl.empty()) r->msg = L"No basemap URL in the calibration file.";
        else if (FetchImageTo(g_cal.basemapUrl, DownloadedMapPath(), 50000, err, st, &w, &h)) {
            r->ok = true; r->msg = Fmt(L"VulnonaMAP Detailed basemap downloaded (%dx%d).", w, h);
            if (!g_cal.waterUrl.empty()) { std::wstring e2; int s2 = 0; FetchImageTo(g_cal.waterUrl, DownloadedWaterPath(), 1000, e2, s2); }
        } else r->msg = st ? Fmt(L"Download failed (HTTP %d). ", st) + err : L"Download failed: " + (err.empty() ? L"no connection" : err);
    } else {
        const wchar_t* url = r->style == 1 ? L"https://www.islemaps.com/map/map-light.png" : L"https://www.islemaps.com/map/map-dark.png";
        int w = 0, h = 0;
        if (FetchImageTo(url, r->style == 1 ? IsleLightPath() : IsleDarkPath(), 50000, err, st, &w, &h)) {
            r->ok = true; r->msg = Fmt(L"%ls basemap downloaded from IsleMaps (%dx%d).", STYLE_LONG[r->style], w, h);
            if (!FileExists(IsleWaterPath())) { std::wstring e2; int s2 = 0; FetchImageTo(L"https://www.islemaps.com/layers/water.png", IsleWaterPath(), 1000, e2, s2); }
        } else r->msg = st ? Fmt(L"IsleMaps download failed (HTTP %d). ", st) + err : L"IsleMaps download failed: " + (err.empty() ? L"no connection" : err);
    }
    PostMessageW(g_hwnd, WM_DL_DONE, 0, (LPARAM)r);
    return 0; }
static int g_dlQueued = -1;     // style requested while another download was running
static void StartStyleDownload(int style) {
    if (g_downloading) { g_dlQueued = style; return; }
    g_downloading = true;
    SetStatus(style == 0 ? L"Downloading the Gateway map from VulnonaMAP..." : Fmt(L"Downloading %ls from IsleMaps (islemaps.com)...", STYLE_LONG[style]), 60000);
    CloseHandle(CreateThread(nullptr, 0, DownloadThread, (LPVOID)(INT_PTR)style, 0, nullptr));
}
static void StartDownload() { StartStyleDownload(0); }

// ---------------------------------------------------------------- coordinates -> screen
static float g_dpiEarly = 1.0f;
static int TopBarH() { return (int)lround((g_miniMode ? 22 : 32) * g_dpiEarly); }
static int StatusH() { return g_miniMode ? 0 : (int)lround(22 * g_dpiEarly); }
static int BottomBarH() { return (g_miniMode || !g_set.toolbar) ? 0 : (int)lround(34 * g_dpiEarly); }
static HWND g_drawHwnd = nullptr;   // window currently being drawn / hit-tested (main or floating mini)
static RECT MapRect() { RECT r; GetClientRect(g_drawHwnd ? g_drawHwnd : g_hwnd, &r); r.top += TopBarH(); r.bottom -= StatusH() + BottomBarH(); if (r.bottom < r.top + 10) r.bottom = r.top + 10; return r; }
static double FitScale() { RECT m = MapRect(); double sw = (m.right - m.left) / 7800.0, sh = (m.bottom - m.top) / 7817.0; return std::max(0.005, std::min(sw, sh)); }
static void StoreCurrentView() {
    if (g_miniMode) { g_set.miniScale = g_scale; g_set.miniCx = g_cx; g_set.miniCy = g_cy; }
    else { g_set.fullScale = g_scale; g_set.fullCx = g_cx; g_set.fullCy = g_cy; }
}
static void NormToScreen(double nx, double ny, double& sx, double& sy) { RECT m = MapRect(); double W = 7800.0, H = 7817.0;
    sx = (m.left + m.right) / 2.0 + (nx - g_cx) * W * g_scale; sy = (m.top + m.bottom) / 2.0 + (ny - g_cy) * H * g_scale; }
static void WorldToScreen(double wx, double wy, double& sx, double& sy) { double nx, ny; g_cal.WorldToNorm(wx, wy, nx, ny); NormToScreen(nx, ny, sx, sy); }
static void ScreenToWorld(double sx, double sy, double& wx, double& wy) { RECT m = MapRect(); double nx = g_cx + (sx - (m.left + m.right) / 2.0) / (7800.0 * g_scale); double ny = g_cy + (sy - (m.top + m.bottom) / 2.0) / (7817.0 * g_scale); g_cal.NormToWorld(nx, ny, wx, wy); }
static void FitMap() { g_scale = FitScale(); g_cx = 0.5; g_cy = 0.5; }
static void CenterOnPlayer() { if (!g_hasPos) { SetStatus(L"No position yet - copy Asset Location in game, or start Demo Mode."); return; } g_cal.WorldToNorm(g_px, g_py, g_cx, g_cy); }
static void ZoomAt(double factor, int sx, int sy) {
    double wx, wy; ScreenToWorld(sx, sy, wx, wy);
    g_scale = std::clamp(g_scale * factor, 0.01, 12.0);
    double ax, ay; WorldToScreen(wx, wy, ax, ay);
    RECT m = MapRect(); g_cx += (ax - sx) / (7800.0 * g_scale); g_cy += (ay - sy) / (7817.0 * g_scale);
}

// ---------------------------------------------------------------- position updates
static void SendPos();
static void UpdatePosition(double x, double y, double z, const wchar_t* source) {
    ULONGLONG now = GetTickCount64();
    if (g_hasPos) {
        double d = DistanceM(g_px, g_py, x, y);
        if (d >= 3.0) {   // heading from movement between consecutive fixes (ignore tiny jitter)
            g_heading = BearingDeg(g_px, g_py, x, y);
        }
    }
    bool moved = !g_hasPos || DistanceM(g_px, g_py, x, y) > 0.5;
    g_px = x; g_py = y; g_pz = z; g_hasPos = true; g_posTime = now; g_posSource = source;
    if (moved) { g_trail.push_back({x, y, now}); if (g_trail.size() > 3000) g_trail.erase(g_trail.begin(), g_trail.begin() + 500); }
    if (g_set.follow) CenterOnPlayer();
    MiniFollowPlayer();
    g_posDirty = true;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static std::wstring ClipboardText() {
    std::wstring s;
    if (!OpenClipboard(g_hwnd)) return s;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) { const wchar_t* p = (const wchar_t*)GlobalLock(h); if (p) { size_t n = 0; while (n < 700 && p[n]) n++; s.assign(p, n); GlobalUnlock(h); } }
    CloseClipboard(); return s;
}
// v1.5: snap the MAIN map to the player pin and zoom in to GPS_SNAP_ZOOM x Fit (only zoom in, never out).
static const double GPS_SNAP_ZOOM = 3.35;
static void SnapZoomOnGpsCopy() {
    if (!g_set.snapZoomGps || !g_hasPos) return;
    g_cal.WorldToNorm(g_px, g_py, g_cx, g_cy);
    double target = FitScale() * GPS_SNAP_ZOOM;
    if (g_scale < target) g_scale = std::min(target, 12.0);
    StoreCurrentView();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void CheckClipboard(bool force) {
    DWORD seq = GetClipboardSequenceNumber();
    if (!force && seq == g_clipSeq) return;
    g_clipSeq = seq;
    std::wstring t = ClipboardText();
    if (t.empty()) return;
    Coord c; bool isPos = ParseCoords(t, c);
    // v1.5: clicking GPS again while standing still copies the same text; that is still a new GPS copy, so it snaps again.
    if (t == g_lastClip && !(isPos && g_set.snapZoomGps)) return;
    g_lastClip = t;
    if (isPos) {
        if (g_demo) { g_demo = false; SetStatus(L"Demo Mode stopped - using real clipboard positions."); }
        UpdatePosition(c.x, c.y, c.z, c.legacy ? L"clipboard (Legacy)" : L"clipboard");
        SnapZoomOnGpsCopy();   // real clipboard GPS copies only; Demo Mode never comes through here
    }
}

// ---------------------------------------------------------------- demo / simulator
struct SimMate { const wchar_t* name; const wchar_t* dino; const wchar_t* stage; double ox, oy, phase, radius; int col; };
static SimMate SIMS[3] = {{L"Rexy", L"Carno", L"Adult", 0, 0, 0.0, 18000, 1}, {L"Spike", L"Stego", L"Sub", 0, 0, 2.1, 30000, 2}, {L"Sky", L"Ptera", L"Juvie", 0, 0, 4.2, 42000, 3}};
static void DemoStep() {
    ULONGLONG now = GetTickCount64();
    double dt = g_demoLast ? (now - g_demoLast) / 1000.0 : 0; g_demoLast = now; if (dt > 2) dt = 2;
    g_demoT += dt;
    // a loop around the middle of Gateway: start near the Delta, swing west through Highland, north to the jungle
    double a = g_demoT * 0.035;
    double x = -60000 + 150000 * sin(a) + 30000 * sin(a * 2.7);
    double y = 120000 + 190000 * cos(a * 0.8) * 0.9 + 20000 * cos(a * 3.1);
    double z = 22000 + 3000 * sin(a * 1.3);
    static double lastSend = 0;
    if (g_demoT - lastSend >= 2.0 || !g_hasPos) { lastSend = g_demoT; UpdatePosition(x, y, z, L"demo"); }
    if (g_set.demoPeers) {
        for (int i = 0; i < 3; i++) {
            SimMate& s = SIMS[i]; std::wstring id = Fmt(L"sim%d", i); Peer& p = g_peers[id];
            double b = a * (1.0 + 0.15 * i) + s.phase;
            double nx = x + s.radius * cos(b) + 8000 * sin(b * 3), ny = y + s.radius * sin(b) + 8000 * cos(b * 2);
            if (p.hasPos && DistanceM(p.x, p.y, nx, ny) > 3) p.heading = BearingDeg(p.x, p.y, nx, ny);
            if (!p.hasPos || DistanceM(p.x, p.y, nx, ny) > 5) { p.trail.emplace_back(nx, ny); if (p.trail.size() > 400) p.trail.erase(p.trail.begin()); }
            p.id = id; p.name = s.name; p.dino = s.dino; p.stage = s.stage; p.col = s.col; p.sim = true; p.x = nx; p.y = ny; p.z = z; p.hasPos = true; p.seen = now; p.posSeen = now;
        }
    }
}
static void SetDemo(bool on) {
    g_demo = on; g_demoLast = 0;
    if (!on) { for (auto it = g_peers.begin(); it != g_peers.end();) { if (it->second.sim) it = g_peers.erase(it); else ++it; } SetStatus(L"Demo Mode off."); }
    else { g_demoT = 0; DemoStep(); if (g_hasPos) { CenterOnPlayer(); g_scale = std::max(g_scale, 0.25); } SetStatus(L"Demo Mode on: simulated walk + 3 simulated packmates. Nothing is sent anywhere unless you join a pack room.", 8000); }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------- pack sync
static void SendMsg(JV o, const char* chan, bool low) {
    if (!g_nc || !g_room) return;
    o.set("v", JV::Num(1)); o.set("from", JV::Str(ToUtf8(g_myId))); o.set("name", JV::Str(ToUtf8(g_set.name.substr(0, 24)))); o.set("col", JV::Num(g_set.color));
    o.set("dino", JV::Str(ToUtf8(g_set.dino.substr(0, 16)))); o.set("stage", JV::Str(ToUtf8(g_set.stage.substr(0, 12)))); o.set("seq", JV::Num(++g_seq));
    Bytes sealed = g_room->key.Seal(JsonDump(o), chan); if (sealed.empty()) return;
    g_nc->Publish(g_room->topic + "/" + chan, sealed, low);
}
static void SendHello(bool reply) { JV o = JV::Obj(); o.set("type", JV::Str("hello")); o.set("re", JV::Bool(reply)); o.set("ver", JV::Str(ToUtf8(APP_VER))); SendMsg(o, "p", false);
    if (g_hasPos) g_posDirty = true;
    // share our shared pins with the pack
    for (auto& p : g_pins) if (p.shared && p.owner.empty()) { JV q = JV::Obj(); q.set("type", JV::Str("pin")); q.set("op", JV::Str("add")); q.set("id", JV::Str(ToUtf8(p.id))); q.set("kind", JV::Num(p.kind));
        q.set("name", JV::Str(ToUtf8(p.name))); q.set("x", JV::Num(p.x)); q.set("y", JV::Num(p.y)); SendMsg(q, "t", false); }
}
static void SendPos() {
    if (!g_nc || !g_hasPos) return; g_posDirty = false; g_lastPosSent = GetTickCount64();
    JV o = JV::Obj(); o.set("type", JV::Str("pos")); o.set("x", JV::Num(round(g_px))); o.set("y", JV::Num(round(g_py))); o.set("z", JV::Num(round(g_pz))); o.set("hd", JV::Num(g_heading)); SendMsg(o, "p", true);
}
static void LeavePack(bool sendBye) {
    if (g_nc) { if (sendBye && g_nc->state == 2) { JV o = JV::Obj(); o.set("type", JV::Str("bye")); SendMsg(o, "p", false); Sleep(250); } g_nc->Stop(); delete g_nc; g_nc = nullptr; }
    if (g_room) { delete g_room; g_room = nullptr; }
    for (auto it = g_peers.begin(); it != g_peers.end();) { if (!it->second.sim) it = g_peers.erase(it); else ++it; }
    g_roomPretty.clear();
}
static bool JoinPack(const std::wstring& code) {
    std::wstring err; Room* r = new Room();
    if (!RoomOpen(code, *r, err)) { delete r; SetStatus(L"Could not join: " + err, 8000); return false; }
    LeavePack(true);
    g_room = r; g_nc = new NetConn(); BrokerFor(r->broker, g_nc->host, g_nc->port, g_nc->path);
    unsigned char rnd[6]; RandomBytes(rnd, 6); g_nc->clientId = "isle-" + Hex(rnd, 6); g_nc->sub = r->topic + "/#"; g_nc->notify = g_hwnd; g_nc->msgIn = WM_NET_IN; g_nc->msgState = WM_NET_STATE;
    g_nc->Start(); g_roomPretty = r->pretty; g_set.room = r->pretty; g_seq = 0;
    Log(L"joining pack room id " + r->roomId + L" on " + g_nc->host);
    SendHello(false); g_lastHello = GetTickCount64();
    SetStatus(L"Joining pack room " + r->pretty + L" (end-to-end encrypted)...", 6000);
    return true;
}
static void HandleNet() {
    if (!g_nc || !g_room) return; std::vector<std::pair<std::string, Bytes>> v; if (!g_nc->Take(v)) return;
    ULONGLONG now = GetTickCount64();
    for (auto& m : v) {
        if (m.first.compare(0, g_room->topic.size() + 1, g_room->topic + "/") != 0) continue;
        std::string chan = m.first.substr(g_room->topic.size() + 1), pt;
        if (!g_room->key.Open(m.second, chan, pt)) continue;
        JV o; if (!JsonParse(pt, o) || o.t != JV::OBJ || (int)JNum(o, "v") != 1) continue;
        std::wstring from = FromUtf8(JStr(o, "from")); if (from.empty() || from == g_myId) continue;
        std::wstring type = FromUtf8(JStr(o, "type"));
        if (type == L"bye") { g_peers.erase(from); continue; }
        if (type == L"pin") {
            std::wstring id = FromUtf8(JStr(o, "id")); std::wstring op = FromUtf8(JStr(o, "op"));
            auto it = std::find_if(g_pins.begin(), g_pins.end(), [&](Pin& p) { return p.id == id; });
            if (op == L"del") { if (it != g_pins.end()) g_pins.erase(it); }
            else if (it == g_pins.end()) { Pin p; p.id = id; p.kind = std::clamp((int)JNum(o, "kind"), 0, PK_COUNT - 1); p.name = FromUtf8(JStr(o, "name")); p.x = JNum(o, "x"); p.y = JNum(o, "y"); p.shared = true; p.owner = FromUtf8(JStr(o, "name")); g_pins.push_back(p); SetStatus(p.owner + L" shared a pin: " + p.name); }
            SavePins(); continue;
        }
        if (type == L"ping") {
            Pin p; p.id = NewId(); p.kind = PK_RALLY; p.owner = FromUtf8(JStr(o, "name")); p.name = FromUtf8(JStr(o, "label", "Rally")); p.x = JNum(o, "x"); p.y = JNum(o, "y"); p.created = now; p.until = now + 120000; p.shared = true;
            g_pins.push_back(p); SetStatus(L"Ping from " + p.owner + L": " + p.name + (g_hasPos ? L" - " + FmtDist(DistanceM(g_px, g_py, p.x, p.y)) + L" " + CompassPoint(BearingDeg(g_px, g_py, p.x, p.y)) : L""), 8000);
            MessageBeep(MB_OK); continue;
        }
        Peer& p = g_peers[from]; bool isNew = p.id.empty(); p.id = from; p.name = FromUtf8(JStr(o, "name")).substr(0, 24); p.col = ((int)JNum(o, "col") % 8 + 8) % 8;
        p.dino = FromUtf8(JStr(o, "dino")); p.stage = FromUtf8(JStr(o, "stage")); p.seen = now;
        if (type == L"hello") { bool reply = JBool(o, "re"); if (isNew) Log(L"packmate joined: " + p.name); if (!reply || isNew) SendHello(true); }
        else if (type == L"pos") {
            long sq = (long)JNum(o, "seq"); if (sq <= p.seq && !isNew) continue; p.seq = sq;
            double nx = JNum(o, "x"), ny = JNum(o, "y");
            if (p.hasPos && DistanceM(p.x, p.y, nx, ny) > 3) p.heading = BearingDeg(p.x, p.y, nx, ny);
            if (!p.hasPos || DistanceM(p.x, p.y, nx, ny) > 1) { p.trail.emplace_back(nx, ny); if (p.trail.size() > 600) p.trail.erase(p.trail.begin()); }
            p.x = nx; p.y = ny; p.z = JNum(o, "z"); p.hasPos = true; p.posSeen = now;
            if (isNew) SendHello(true);
        }
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------- simple modal dialogs (built at runtime, no .rc dialogs)
struct DlgField { const wchar_t* label; std::wstring* value; const wchar_t* hint; };
struct DlgSpec { const wchar_t* title; const wchar_t* intro; std::vector<DlgField> fields; const wchar_t* okText; std::vector<std::pair<const wchar_t*, std::wstring*>> checks; const wchar_t* extraBtn; int result = 0; };
static DlgSpec* g_dlg = nullptr;
static LRESULT CALLBACK DlgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    DlgSpec* d = (DlgSpec*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_CREATE: { d = (DlgSpec*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
        HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        int y = 12;
        if (d->intro) { HWND s = CreateWindowW(L"STATIC", d->intro, WS_CHILD | WS_VISIBLE, 14, y, 440, 64, h, nullptr, nullptr, nullptr); SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE); y += 68; }
        int id = 100;
        for (auto& fl : d->fields) {
            HWND s = CreateWindowW(L"STATIC", fl.label, WS_CHILD | WS_VISIBLE, 14, y + 4, 130, 20, h, nullptr, nullptr, nullptr); SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
            HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", fl.value->c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 150, y, 300, 24, h, (HMENU)(INT_PTR)id, nullptr, nullptr); SendMessageW(e, WM_SETFONT, (WPARAM)f, TRUE);
            y += 28;
            if (fl.hint) { HWND t = CreateWindowW(L"STATIC", fl.hint, WS_CHILD | WS_VISIBLE, 150, y, 300, 32, h, nullptr, nullptr, nullptr); SendMessageW(t, WM_SETFONT, (WPARAM)f, TRUE); y += 34; }
            id++;
        }
        id = 200;
        for (auto& c : d->checks) { HWND b = CreateWindowW(L"BUTTON", c.first, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 150, y, 300, 22, h, (HMENU)(INT_PTR)id, nullptr, nullptr); SendMessageW(b, WM_SETFONT, (WPARAM)f, TRUE);
            SendMessageW(b, BM_SETCHECK, *c.second == L"1" ? BST_CHECKED : BST_UNCHECKED, 0); y += 26; id++; }
        y += 8;
        int bx = 150;
        if (d->extraBtn) { HWND b = CreateWindowW(L"BUTTON", d->extraBtn, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 14, y, 130, 28, h, (HMENU)3, nullptr, nullptr); SendMessageW(b, WM_SETFONT, (WPARAM)f, TRUE); }
        HWND ok = CreateWindowW(L"BUTTON", d->okText, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 270, y, 85, 28, h, (HMENU)IDOK, nullptr, nullptr); SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE);
        HWND ca = CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 365, y, 85, 28, h, (HMENU)IDCANCEL, nullptr, nullptr); SendMessageW(ca, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowPos(h, nullptr, 0, 0, 480, y + 28 + 50, SWP_NOMOVE | SWP_NOZORDER);
        SetFocus(GetDlgItem(h, 100));
        return 0; }
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id == IDOK || id == 3) {
            int i = 100; for (auto& fl : d->fields) { wchar_t b[512]; GetDlgItemTextW(h, i++, b, 512); *fl.value = b; }
            i = 200; for (auto& c : d->checks) *c.second = SendDlgItemMessageW(h, i++, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0";
            d->result = id == IDOK ? 1 : 3; DestroyWindow(h); return 0; }
        if (id == IDCANCEL) { d->result = 0; DestroyWindow(h); return 0; }
        break; }
    case WM_CLOSE: d->result = 0; DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static int RunDialog(DlgSpec& d) {
    static bool reg = false; if (!reg) { WNDCLASSW wc{}; wc.lpfnWndProc = DlgProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"MMQIsleDlg"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    RECT pr; GetWindowRect(g_hwnd, &pr);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"MMQIsleDlg", d.title, WS_POPUP | WS_CAPTION | WS_SYSMENU, pr.left + 40, pr.top + 60, 480, 300, g_hwnd, nullptr, GetModuleHandleW(nullptr), &d);
    EnableWindow(g_hwnd, FALSE); ShowWindow(h, SW_SHOW);
    MSG msg;
    while (IsWindow(h) && GetMessageW(&msg, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    EnableWindow(g_hwnd, TRUE); SetForegroundWindow(g_hwnd);
    return d.result;
}

// ---------------------------------------------------------------- actions
static void ApplyClickThrough() {
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    if (g_set.clickThrough) ex |= WS_EX_TRANSPARENT; else ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
    SetStatus(g_set.clickThrough ? (g_set.hotkeys ? L"Click-through ON: mouse goes to the game. Press Ctrl+Alt+C to unlock." : L"Click-through ON: mouse goes to the game. Turn on hotkeys (menu) or use the tray icon to unlock.") : L"Click-through OFF: you can move, zoom and click the map.", 7000);
}
static void ApplyOpacity() { g_set.opacity = 100; SetLayeredWindowAttributes(g_hwnd, 0, 255, LWA_ALPHA); }
static void ApplyMiniOpacity();
static void SaveMiniRect();
static void MiniFollowPlayer();
static void ApplyMiniStyles();
static void ApplyTopmost() { SetWindowPos(g_hwnd, g_set.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
static void RegisterHotkeys(bool on) {
    for (int i = HK_CLICK; i <= HK_TRAIL; i++) UnregisterHotKey(g_hwnd, i);
    if (!on) return;
    UINT m = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
    RegisterHotKey(g_hwnd, HK_CLICK, m, 'C'); RegisterHotKey(g_hwnd, HK_CENTER, m, 'F'); RegisterHotKey(g_hwnd, HK_ROSTER, m, 'R');
    RegisterHotKey(g_hwnd, HK_PING, m, 'P'); RegisterHotKey(g_hwnd, HK_DEMO, m, 'D'); RegisterHotKey(g_hwnd, HK_ZIN, m, VK_OEM_PLUS); RegisterHotKey(g_hwnd, HK_ZOUT, m, VK_OEM_MINUS); RegisterHotKey(g_hwnd, HK_TRAIL, m, 'T');
}
static void SendPing(double x, double y, const std::wstring& label) {
    Pin p; p.id = NewId(); p.kind = PK_RALLY; p.name = label; p.owner = g_set.name; p.x = x; p.y = y; p.created = GetTickCount64(); p.until = p.created + 120000; g_pins.push_back(p);
    if (g_nc) { JV o = JV::Obj(); o.set("type", JV::Str("ping")); o.set("x", JV::Num(round(x))); o.set("y", JV::Num(round(y))); o.set("label", JV::Str(ToUtf8(label))); SendMsg(o, "p", false); SetStatus(L"Ping sent to your pack."); }
    else SetStatus(L"Ping placed (join a pack room to share pings).");
}
static void AddPin(int kind, double x, double y, const std::wstring& name, bool share) {
    Pin p; p.id = NewId(); p.kind = kind; p.name = name.empty() ? PIN[kind].name : name; p.x = x; p.y = y; p.shared = share && g_nc; g_pins.push_back(p);
    if (p.shared) { JV o = JV::Obj(); o.set("type", JV::Str("pin")); o.set("op", JV::Str("add")); o.set("id", JV::Str(ToUtf8(p.id))); o.set("kind", JV::Num(kind)); o.set("name", JV::Str(ToUtf8(p.name))); o.set("x", JV::Num(round(x))); o.set("y", JV::Num(round(y))); SendMsg(o, "t", false); }
    SavePins(); SetStatus(L"Pin added: " + p.name + (p.shared ? L" (shared with pack)" : L""));
}
static void DeletePin(const std::wstring& id) {
    auto it = std::find_if(g_pins.begin(), g_pins.end(), [&](Pin& p) { return p.id == id; }); if (it == g_pins.end()) return;
    if (it->shared && g_nc) { JV o = JV::Obj(); o.set("type", JV::Str("pin")); o.set("op", JV::Str("del")); o.set("id", JV::Str(ToUtf8(id))); SendMsg(o, "t", false); }
    g_pins.erase(it); if (g_targetType == 1 && g_targetId == id) g_targetType = 0; SavePins();
}
static Pin* FindPin(const std::wstring& id) { for (auto& p : g_pins) if (p.id == id) return &p; return nullptr; }

static void DialogPack() {
    std::wstring code = g_room ? g_roomPretty : (g_set.room.empty() ? RoomPretty(RoomNewCode('E')) : g_set.room);
    std::wstring name = g_set.name, dino = g_set.dino, stage = g_set.stage;
    DlgSpec d; d.title = L"Pack / Herd - encrypted sync";
    d.intro = L"Everyone who types the same Pack Room Code sees each other live. Positions are AES-256 encrypted; the free public relay only sees scrambled bytes. No accounts.\r\nShare the code with your pack (Discord, voice). Leave empty + Join = leave the room.";
    d.fields = {{L"Pack Room Code", &code, L"Generated code (E-... or H-...) or a shared phrase of 6+ characters."}, {L"Display Name", &name, nullptr}, {L"Dino species", &dino, L"Optional tag shown to packmates, e.g. Carno, Stego, Ptera"}, {L"Growth stage", &stage, L"e.g. Hatchling, Juvie, Sub, Adult"}};
    d.okText = g_room ? L"Apply" : L"Join"; d.extraBtn = L"New code";
    int r = RunDialog(d);
    if (r == 3) { code = RoomPretty(RoomNewCode(rand() % 2 ? 'E' : 'H')); DlgSpec d2 = d; d2.extraBtn = nullptr; r = RunDialog(d2); }
    if (!r) return;
    g_set.name = name.empty() ? L"Player" : name.substr(0, 24); g_set.dino = dino; g_set.stage = stage;
    std::wstring t = code; while (!t.empty() && iswspace(t.back())) t.pop_back();
    if (t.empty()) { LeavePack(true); SetStatus(L"Left the pack room."); }
    else if (!g_room || t != g_roomPretty) JoinPack(t);
    else { SendHello(false); g_posDirty = true; }
    SaveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void DialogIdentity() { DialogPack(); }

static bool PickFile(const wchar_t* filter, std::wstring& out) {
    wchar_t buf[MAX_PATH] = L""; OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = g_hwnd; o.lpstrFilter = filter; o.lpstrFile = buf; o.nMaxFile = MAX_PATH; o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&o)) return false; out = buf; return true; }
static void LoadCustomMap() {
    std::wstring img; if (!PickFile(L"Map images (*.png;*.jpg;*.webp;*.bmp)\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All files\0*.*\0", img)) return;
    std::wstring cal;
    MessageBoxW(g_hwnd, L"Next, pick the calibration JSON for this map (world bounds, swap_axes...). Cancel to keep the current Gateway calibration.", L"Custom map calibration", MB_OK | MB_ICONINFORMATION);
    PickFile(L"Calibration JSON (*.json)\0*.json\0", cal);
    g_set.mapImage = img; if (!cal.empty()) g_set.mapCal = cal;
    LoadMapData(); FitMap(); SaveSettings(); SetStatus(L"Custom map loaded: " + img, 6000);
}
static void ResetGatewayMap() { g_set.mapImage.clear(); g_set.mapCal.clear(); LoadMapData(); FitMap(); SaveSettings(); SetStatus(L"Back to the Gateway map."); }

enum {
    IDM_LP_POI = 700, IDM_LP_WATER, IDM_LP_SANCT, IDM_LP_MIGR, IDM_LP_SPAWN, IDM_LP_SP_ANIMAL, IDM_LP_SP_PLANT, IDM_LP_SP_MINERAL, IDM_LP_PINS, IDM_LP_PACK, IDM_LP_GRID, IDM_LP_PTRAILS,
    IDM_LP_POIBIG, IDM_LP_POISMALL, IDM_LP_STRIP,
    IDM_MK_FIXED = 740, IDM_MK_TRACK, IDM_MK_P_UP, IDM_MK_P_DN, IDM_MK_M_UP, IDM_MK_M_DN, IDM_MK_I_UP, IDM_MK_I_DN, IDM_MK_N_UP, IDM_MK_N_DN, IDM_MK_RESET,
    IDM_MK_P0 = 760, IDM_MK_M0 = 770, IDM_MK_I0 = 780, IDM_MK_N0 = 790,
    IDM_MINI = 810, IDM_QUESTS, IDM_NUMPAD, IDM_MINICTRL, IDM_MINIFOLLOW, IDM_MINICTRL_SIZE, IDM_MINI_OP0 = 830, IDM_FULLSCREEN, IDM_RESETPOS, IDM_MINI_TOPMOST, IDM_MINI_LOCK,
    IDM_STYLE_0 = 860, IDM_STYLE_1, IDM_STYLE_2, IDM_STYLE_CYCLE, IDM_SEC_AUTO, IDM_SEC_ON, IDM_SEC_OFF, IDM_SEC_CYCLE, IDM_ZONE_OP0 = 880, IDM_LP_PANEL, IDM_LYRESETALL, IDM_LYEDIT0 = 920
};

// ---------------------------------------------------------------- menus
enum {
    IDM_HELP = 100, IDM_DEMO, IDM_DEMO_PEERS, IDM_PACK, IDM_LEAVE, IDM_COPYCODE, IDM_DOWNLOAD, IDM_CUSTOM, IDM_RESETMAP, IDM_CLICK, IDM_TOPMOST, IDM_FOLLOW, IDM_TRAIL, IDM_COMPASS, IDM_ROSTER,
    IDM_TOOLBAR, IDM_HOTKEYS, IDM_GRID, IDM_L_WATER, IDM_L_LOC, IDM_L_SANCT, IDM_L_MIGR, IDM_PEERTRAILS, IDM_FIT, IDM_CENTER, IDM_CLEARTRAIL, IDM_OPENFOLDER, IDM_README, IDM_EXIT, IDM_PASTE,
    IDM_OPACITY_BASE = 200, IDM_SPEED_BASE = 220, IDM_PIN_BASE = 300, IDM_CTX_TARGET = 400, IDM_CTX_PING, IDM_CTX_DELETE, IDM_CTX_COPY, IDM_CTX_PIN_HERE, IDM_CTX_EDITPIN = 410, IDM_ICON_1X = 411, IDM_ICON_2X, IDM_ICON_3X, IDM_SNAPZOOM = 414
};
static void ShowMainMenu(int x, int y) {
    HMENU m = CreatePopupMenu();
    // ---- Map & Style
    HMENU ms = CreatePopupMenu();
    {
        int eff = EffectiveStyle();
        for (int k = 0; k < 3; k++) {
            std::wstring lab = k == 0 ? L"VulnonaMAP (Detailed)" : k == 1 ? L"IsleMaps Light (Clean, simplified terrain)" : L"IsleMaps Dark (Night)";
            if (!StyleCached(k)) lab += L"  - download on first use";
            else if (eff != k && g_set.mapStyle == k) lab += L"  (not cached)";
            AppendMenuW(ms, MF_STRING | (g_set.mapStyle == k && g_set.mapImage.empty() ? MF_CHECKED : 0), IDM_STYLE_0 + k, lab.c_str());
        }
        AppendMenuW(ms, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(ms, MF_STRING, IDM_DOWNLOAD, L"Download Gateway map (VulnonaMAP)...");
        AppendMenuW(ms, MF_STRING, IDM_CUSTOM, L"Load custom map image + calibration...");
        AppendMenuW(ms, MF_STRING, IDM_RESETMAP, L"Back to Gateway map");
    }
    int cur = std::clamp(g_set.mapStyle, 0, 2);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ms, (std::wstring(L"Map && Style:  ") + (g_set.mapImage.empty() ? STYLE_LONG[cur] : L"Custom map")).c_str());
    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_CENTER, L"Center on me\tNum5");
    AppendMenuW(view, MF_STRING | (g_set.snapZoomGps ? MF_CHECKED : 0), IDM_SNAPZOOM, L"Snap & zoom on GPS copy");
    AppendMenuW(view, MF_STRING | (g_set.follow ? MF_CHECKED : 0), IDM_FOLLOW, L"Follow me (keep centered)");
    AppendMenuW(view, MF_STRING, IDM_FIT, L"Show whole map");
    AppendMenuW(view, MF_STRING | (g_set.compass ? MF_CHECKED : 0), IDM_COMPASS, L"Compass ring around me");
    AppendMenuW(view, MF_STRING, IDM_CLEARTRAIL, L"Clear my trail");
    AppendMenuW(view, MF_STRING, IDM_PASTE, L"Read position from clipboard now");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)view, L"View");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    // ---- Layers & Customization
    HMENU lay = CreatePopupMenu();
    AppendMenuW(lay, MF_STRING | (g_showLayers ? MF_CHECKED : 0), IDM_LP_PANEL, L"Open Layers panel\t(bottom bar: Layers)");
    AppendMenuW(lay, MF_SEPARATOR, 0, nullptr);
    for (int i = 0; i < LY_COUNT; i++) AppendMenuW(lay, MF_STRING, IDM_LYEDIT0 + i, (std::wstring(L"Customize ") + LYNAME[i] + L"...").c_str());
    AppendMenuW(lay, MF_SEPARATOR, 0, nullptr);
    HMENU sr = CreatePopupMenu();
    AppendMenuW(sr, MF_STRING | (g_set.secondaryRegions == 0 ? MF_CHECKED : 0), IDM_SEC_AUTO, L"Auto (show when zoomed in)");
    AppendMenuW(sr, MF_STRING | (g_set.secondaryRegions == 1 ? MF_CHECKED : 0), IDM_SEC_ON, L"On (always show)");
    AppendMenuW(sr, MF_STRING | (g_set.secondaryRegions == 2 ? MF_CHECKED : 0), IDM_SEC_OFF, L"Off (primary regions only)");
    AppendMenuW(lay, MF_POPUP, (UINT_PTR)sr, (std::wstring(L"Secondary Regions mode: ") + (g_set.secondaryRegions == 1 ? L"On" : g_set.secondaryRegions == 2 ? L"Off" : L"Auto")).c_str());
    AppendMenuW(lay, MF_STRING | (!g_set.markerTrack ? MF_CHECKED : 0), IDM_MK_FIXED, L"Marker scaling: Fixed (same screen size at any zoom)");
    AppendMenuW(lay, MF_STRING | (g_set.markerTrack ? MF_CHECKED : 0), IDM_MK_TRACK, L"Marker scaling: Track (grow / shrink with zoom)");
    AppendMenuW(lay, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(lay, MF_STRING, IDM_LYRESETALL, L"Reset all layer colors, sizes and opacity");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)lay, L"Layers && Customization");
    // ---- Pack / Sync
    HMENU pk = CreatePopupMenu();
    AppendMenuW(pk, MF_STRING, IDM_PACK, g_room ? (L"Pack room: " + g_roomPretty + L"  (change...)").c_str() : L"Join / create Multiplayer Room (Pack)...");
    if (g_room) { AppendMenuW(pk, MF_STRING, IDM_COPYCODE, L"Copy pack room code"); AppendMenuW(pk, MF_STRING, IDM_LEAVE, L"Leave pack room"); }
    AppendMenuW(pk, MF_STRING | (g_set.roster ? MF_CHECKED : 0), IDM_ROSTER, L"Pack roster panel\tCtrl+Alt+R");
    AppendMenuW(pk, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(pk, MF_STRING | (g_demo ? MF_CHECKED : 0), IDM_DEMO, L"Demo Mode (simulate walk)\tCtrl+Alt+D");
    AppendMenuW(pk, MF_STRING | (g_set.demoPeers ? MF_CHECKED : 0), IDM_DEMO_PEERS, L"Demo includes simulated packmates");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)pk, g_room ? (L"Pack / Multiplayer Room:  " + g_roomPretty).c_str() : L"Pack / Multiplayer Room");
    // ---- Overlay & Hotkeys
    HMENU ov = CreatePopupMenu();
    AppendMenuW(ov, MF_STRING | (g_miniOpen ? MF_CHECKED : 0), IDM_MINI, L"Floating Mini-Map window\tNum0");
    HMENU mop = CreatePopupMenu();
    for (int v : {100, 90, 80, 70, 60, 45, 30}) AppendMenuW(mop, MF_STRING | (g_set.miniOpacity == v ? MF_CHECKED : 0), IDM_MINI_OP0 + v, Fmt(L"%d%%", v).c_str());
    AppendMenuW(ov, MF_POPUP, (UINT_PTR)mop, L"Mini-Map opacity");
    AppendMenuW(ov, MF_STRING | (g_set.miniControls ? MF_CHECKED : 0), IDM_MINICTRL, L"Mini-Map compact controls");
    AppendMenuW(ov, MF_STRING | (g_set.miniFollow ? MF_CHECKED : 0), IDM_MINIFOLLOW, L"Mini-Map follows me");
    AppendMenuW(ov, MF_STRING | (g_set.miniTopmost ? MF_CHECKED : 0), IDM_MINI_TOPMOST, L"Mini-Map always on top");
    AppendMenuW(ov, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(ov, MF_STRING | (g_set.toolbar ? MF_CHECKED : 0), IDM_TOOLBAR, L"Show bottom layer bar");
    AppendMenuW(ov, MF_STRING | (g_set.clickThrough ? MF_CHECKED : 0), IDM_CLICK, L"Click-through lock\tCtrl+Alt+C");
    AppendMenuW(ov, MF_STRING | (g_set.topmost ? MF_CHECKED : 0), IDM_TOPMOST, L"Always on top");
    AppendMenuW(ov, MF_STRING | (g_fullscreen ? MF_CHECKED : 0), IDM_FULLSCREEN, L"Full screen");
    AppendMenuW(ov, MF_STRING, IDM_RESETPOS, L"Reset window position");
    AppendMenuW(ov, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(ov, MF_STRING | (g_set.numpad ? MF_CHECKED : 0), IDM_NUMPAD, L"Numpad controls (Num+ / Num- zoom, Num5 center, Num0 Mini)");
    AppendMenuW(ov, MF_STRING | (g_set.hotkeys ? MF_CHECKED : 0), IDM_HOTKEYS, L"Global hotkeys (Ctrl+Alt+...)");
    HMENU sp = CreatePopupMenu();
    const double speeds[5] = {2.5, 4.0, 5.0, 7.0, 10.0}; const wchar_t* sn[5] = {L"2.5 m/s (slow walk)", L"4 m/s (walk)", L"5 m/s (trot, default)", L"7 m/s (fast)", L"10 m/s (sprint)"};
    for (int i = 0; i < 5; i++) AppendMenuW(sp, MF_STRING | (fabs(g_set.speed - speeds[i]) < 0.01 ? MF_CHECKED : 0), IDM_SPEED_BASE + i, sn[i]);
    AppendMenuW(ov, MF_POPUP, (UINT_PTR)sp, L"ETA travel speed");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ov, L"Overlay && Hotkeys");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    // ---- Help & Credits
    HMENU hc = CreatePopupMenu();
    AppendMenuW(hc, MF_STRING, IDM_HELP, L"Quick Start / Help\tF1");
    AppendMenuW(hc, MF_STRING | (g_showQuests ? MF_CHECKED : 0), IDM_QUESTS, L"Quests & Survival Goals (coming soon)");
    AppendMenuW(hc, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hc, MF_STRING, IDM_README, L"Open README");
    AppendMenuW(hc, MF_STRING, IDM_OPENFOLDER, L"Open app folder");
    AppendMenuW(hc, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hc, MF_STRING | MF_GRAYED, 0, L"Map data: VulnonaMAP by Coco.N");
    AppendMenuW(hc, MF_STRING | MF_GRAYED, 0, L"Light / Dark maps: IsleMaps by Pont & Emeara");
    AppendMenuW(hc, MF_STRING | MF_GRAYED, 0, L"Discord: discord.gg/W92PBZqf2f");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)hc, L"Help && Credits");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
    TrackPopupMenu(m, TPM_RIGHTBUTTON, x, y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
}
static POINT g_ctxWorldPt{}; static std::wstring g_ctxPin, g_ctxPeer, g_ctxIcon;
static bool PointInZone(const Zone& z, double wx, double wy) {
    bool in = false; size_t n = z.pts.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        double xi = z.pts[i].first, yi = z.pts[i].second, xj = z.pts[j].first, yj = z.pts[j].second;
        if (((yi > wy) != (yj > wy)) && (wx < (xj - xi) * (wy - yi) / ((yj - yi) == 0 ? 1e-9 : (yj - yi)) + xi)) in = !in;
    }
    return in;
}
static bool IsSecondaryRegion(const std::wstring& n);
static std::wstring HitBuiltInIcon(int sx, int sy) {
    double best = 16.0; std::wstring key;
    auto consider = [&](double x, double y, const std::wstring& k) {
        double d = hypot(x - sx, y - sy);
        if (d < best) { best = d; key = k; }
    };
    for (auto& p : g_pois.points) {
        bool water = p.kind == "water";
        bool secondary = !water && IsSecondaryRegion(p.name);
        if (water && !g_set.showWater) continue;
        if (!water && !secondary && !g_set.showLocations) continue;
        if (secondary && !g_set.showSecondary) continue;
        if (secondary && g_set.secondaryRegions == 2) continue;
        if (secondary && g_set.secondaryRegions == 0 && g_scale < FitScale() * 2.2) continue;
        double x, y; WorldToScreen(p.x, p.y, x, y);
        consider(x, y, IconKey(water ? L"water" : L"poi", p.name, p.x, p.y));
    }
    if (g_set.showSpawns) for (auto& sp : g_spawns) {
        bool an = sp.kind == "animal", mi = sp.kind == "mineral";
        if (an && !g_set.spawnAnimal) continue; if (mi && !g_set.spawnMineral) continue; if (!an && !mi && !g_set.spawnPlant) continue;
        double x, y; WorldToScreen(sp.x, sp.y, x, y);
        consider(x, y, IconKey(L"food", sp.name, sp.x, sp.y));
    }
    if (!key.empty()) return key;
    double wx, wy; ScreenToWorld(sx, sy, wx, wy);
    for (auto& z : g_pois.zones) {
        bool sanct = z.kind == "sanctuary";
        if (sanct && !g_set.showSanct) continue; if (!sanct && !g_set.showMigr) continue;
        if (z.pts.size() < 3) continue;
        double cx, cy; WorldToScreen(z.cx, z.cy, cx, cy);
        if (hypot(cx - sx, cy - sy) < 22 || PointInZone(z, wx, wy))
            return IconKey(sanct ? L"sanct" : L"migr", z.name, z.cx, z.cy);
    }
    return L"";
}
static void ShowContext(int sx, int sy) {
    double wx, wy; ScreenToWorld(sx, sy, wx, wy); g_ctxWorldPt = {(LONG)wx, (LONG)wy};
    // hit pin / peer?
    g_ctxPin.clear(); g_ctxPeer.clear(); g_ctxIcon.clear();
    for (auto& p : g_pins) { double x, y; WorldToScreen(p.x, p.y, x, y); if (hypot(x - sx, y - sy) < 12) g_ctxPin = p.id; }
    for (auto& kv : g_peers) { if (!kv.second.hasPos) continue; double x, y; WorldToScreen(kv.second.x, kv.second.y, x, y); if (hypot(x - sx, y - sy) < 12) g_ctxPeer = kv.first; }
    HMENU m = CreatePopupMenu();
    if (!g_ctxPin.empty()) {
        Pin* p = FindPin(g_ctxPin);
        AppendMenuW(m, MF_STRING, IDM_CTX_TARGET, (L"Navigate to pin: " + p->name).c_str());
        AppendMenuW(m, MF_STRING, IDM_CTX_EDITPIN, L"Edit Pin...");
        AppendMenuW(m, MF_STRING, IDM_CTX_DELETE, L"Delete Pin");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    } else {
        g_ctxIcon = HitBuiltInIcon(sx, sy);
        if (!g_ctxIcon.empty()) {
            int cur = IconScale(g_ctxIcon);
            AppendMenuW(m, MF_STRING | (cur == 1 ? MF_CHECKED : 0), IDM_ICON_1X, L"Highlight / Favorite: 1x (Normal)");
            AppendMenuW(m, MF_STRING | (cur == 2 ? MF_CHECKED : 0), IDM_ICON_2X, L"Highlight / Favorite: 2x (Double)");
            AppendMenuW(m, MF_STRING | (cur == 3 ? MF_CHECKED : 0), IDM_ICON_3X, L"Highlight / Favorite: 3x (Triple ★)");
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        }
    }
    if (!g_ctxPeer.empty()) { AppendMenuW(m, MF_STRING, IDM_CTX_TARGET, (L"Navigate to packmate: " + g_peers[g_ctxPeer].name).c_str()); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); }
    HMENU add = CreatePopupMenu();
    for (int k = 0; k < PK_RALLY; k++) AppendMenuW(add, MF_STRING, IDM_PIN_BASE + k, PIN[k].name);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)add, L"Add pin here");
    AppendMenuW(m, MF_STRING, IDM_CTX_PING, g_nc ? L"Ping / rally here (sent to pack)" : L"Ping / rally here");
    if (g_hasPos) AppendMenuW(m, MF_STRING, IDM_CTX_PIN_HERE, L"Drop pin at my position...");
    AppendMenuW(m, MF_STRING, IDM_CTX_COPY, L"Copy these coordinates");
    if (g_targetType) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, IDM_CTX_TARGET + 50, L"Clear navigation target"); }
    POINT p{sx, sy}; ClientToScreen(g_hwnd, &p);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
}
static void PinDialogAt(int kind, double x, double y) {
    std::wstring name = PIN[kind].name, share = g_nc ? L"1" : L"0";
    DlgSpec d; d.title = L"Add pin"; d.fields = {{L"Pin name", &name, nullptr}}; d.checks = {{L"Share with my pack", &share}}; d.okText = L"Add";
    if (RunDialog(d) == 1) AddPin(kind, x, y, name, share == L"1");
}

static void EditPinDialog() {
    Pin* p = FindPin(g_ctxPin); if (!p) return;
    std::wstring name = p->name;
    std::wstring color = p->hasCol ? LyHex(p->col) : L"";
    std::wstring scale = std::to_wstring(std::clamp(p->scale, 1, 3));
    std::wstring fav = p->fav ? L"1" : L"0";
    DlgSpec d; d.title = L"Edit Pin";
    d.fields = {
        {L"Label", &name, nullptr},
        {L"Color", &color, L"Hex color, e.g. #FFD700. Leave blank for the default color."},
        {L"Size", &scale, L"1 = normal, 2 = double, 3 = triple"}
    };
    d.checks = {{L"Favorite (star highlight)", &fav}};
    d.okText = L"Save";
    if (RunDialog(d) != 1) return;
    p = FindPin(g_ctxPin); if (!p) return;
    if (!name.empty()) p->name = name;
    int sc = _wtoi(scale.c_str()); p->scale = std::clamp(sc <= 0 ? 1 : sc, 1, 3);
    p->fav = fav == L"1";
    while (!color.empty() && iswspace(color.front())) color.erase(color.begin());
    while (!color.empty() && iswspace(color.back())) color.pop_back();
    if (color.empty()) p->hasCol = false;
    else { Color c; if (ParseHex(color, c)) { p->hasCol = true; p->col = c; } }
    SavePins();
    SetStatus(L"Pin updated: " + p->name);
}
static void CopyText(const std::wstring& s) {
    if (!OpenClipboard(g_hwnd)) return; EmptyClipboard(); HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2); if (h) { memcpy(GlobalLock(h), s.c_str(), (s.size() + 1) * 2); GlobalUnlock(h); SetClipboardData(CF_UNICODETEXT, h); }
    CloseClipboard(); g_clipSeq = GetClipboardSequenceNumber(); }

// ---------------------------------------------------------------- drawing
static float g_dpi = 1.0f;  // (mirrored to g_dpiEarly)
static int S(int v) { return (int)lround(v * g_dpi); }
struct Btn { RECT r; int id; std::wstring label, tip; bool on; };
static std::vector<Btn> g_btns;

static void AddRoundRect(GraphicsPath& p, float x, float y, float w, float h, float r) {
    p.AddArc(x, y, r * 2, r * 2, 180, 90); p.AddArc(x + w - r * 2, y, r * 2, r * 2, 270, 90); p.AddArc(x + w - r * 2, y + h - r * 2, r * 2, r * 2, 0, 90); p.AddArc(x, y + h - r * 2, r * 2, r * 2, 90, 90); p.CloseFigure(); }
static void FillRound(Graphics& g, const RectF& r, float rad, Color fill, Color border) {
    GraphicsPath p; AddRoundRect(p, r.X, r.Y, r.Width, r.Height, rad); SolidBrush b(fill); g.FillPath(&b, &p); if (border.GetAlpha()) { Pen pen(border, 1.0f); g.DrawPath(&pen, &p); } }
static bool FontOk(const wchar_t* n) { FontFamily ff(n); return ff.GetLastStatus() == Ok && ff.IsAvailable(); }
static const wchar_t* UiFont() { static const wchar_t* name = nullptr; if (!name) { name = FontOk(L"Segoe UI") ? L"Segoe UI" : FontOk(L"Tahoma") ? L"Tahoma" : FontOk(L"Arial") ? L"Arial" : L"Liberation Sans"; } return name; }
static Font* MkFont(float px, bool bold = false) { return new Font(UiFont(), px * g_dpi, bold ? FontStyleBold : FontStyleRegular, UnitPixel); }
static RectF Measure(Graphics& g, const std::wstring& s, Font* f) { RectF b; g.MeasureString(s.c_str(), -1, f, PointF(0, 0), &b); return b; }
static void Text(Graphics& g, const std::wstring& s, float x, float y, float px, Color c, bool bold = false, bool shadow = true) {
    Font* f = MkFont(px, bold); if (shadow) { SolidBrush sb(Color(200, 0, 0, 0)); g.DrawString(s.c_str(), -1, f, PointF(x + 1, y + 1), &sb); }
    SolidBrush b(c); g.DrawString(s.c_str(), -1, f, PointF(x, y), &b); delete f; }
static void TextC(Graphics& g, const std::wstring& s, RectF r, float px, Color c, bool bold = false) {
    Font* f = MkFont(px, bold); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter); SolidBrush b(c); g.DrawString(s.c_str(), -1, f, r, &sf, &b); delete f; }

static const Color C_BAR(240, 14, 16, 18), C_BTN(255, 36, 38, 42), C_BTNLINE(255, 80, 82, 88), C_BTNTEXT(255, 170, 170, 170), C_GOLD(255, 255, 214, 48);
// element scale factors (percent setting x optional Track-zoom scaling)
static double RefScale() { return 0.10; }
static float FK(int pct) { return (float)MarkerFactor(pct, g_set.markerTrack, g_scale, RefScale()) * g_dpi; }
static float FP() { return FK(g_set.sizePlayer); }
static float FM() { return FK(g_set.sizePack); }
static float FI() { return FK(g_set.sizePoi); }
static float FN() { return FK(g_set.sizePin); }
static void TextShadow(Graphics& g, const std::wstring& t, float x, float y, float px, Color c, bool bold = true) {
    Font* f = MkFont(px, bold); SolidBrush sb(Color(235, 0, 0, 0));
    for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) g.DrawString(t.c_str(), -1, f, PointF(x + dx * g_dpi, y + dy * g_dpi), &sb);
    SolidBrush b(c); g.DrawString(t.c_str(), -1, f, PointF(x, y), &b); delete f; }
static const Color C_BG(255, 13, 14, 17), C_PANEL(240, 16, 18, 22), C_ACCENT(255, 232, 168, 64), C_TEAL(255, 80, 210, 190), C_TEXT(255, 230, 234, 240), C_DIM(255, 150, 160, 172);

static void DrawFallbackMap(Graphics& g, RECT m) {
    // stylized ocean + coordinate grid; zones and place names are drawn on top by the layer code
    double x0, y0, x1, y1; NormToScreen(0, 0, x0, y0); NormToScreen(1, 1, x1, y1);
    SolidBrush ocean(Color(255, 16, 38, 58)); g.FillRectangle(&ocean, RectF((REAL)x0, (REAL)y0, (REAL)(x1 - x0), (REAL)(y1 - y0)));
    // stylized "land" hint: convex-ish blob is NOT drawn (we don't invent geography); zones give the shape context
    Pen border(Color(255, 70, 110, 140), 1.5f); g.DrawRectangle(&border, RectF((REAL)x0, (REAL)y0, (REAL)(x1 - x0), (REAL)(y1 - y0)));
}

static void DrawFavStar(Graphics& g, float x, float y, float size) {
    TextC(g, L"\u2605", RectF(x - size, y - size, size * 2, size * 2), size * 1.15f, Color(255, 255, 214, 48), true);
}
static void DrawGrid(Graphics& g, RECT m) {
    // grid every 100,000 cm (= 1 km) in world space, labeled in Vulnona-style thousands
    int gs = EffectiveStyle();
    Pen gp(gs == 1 ? Color(120, 20, 24, 20) : gs >= 0 || g_map ? Color(gs == 2 ? 80 : 70, 255, 255, 255) : Color(90, 120, 170, 200), 1.0f);
    for (double wx = -600000; wx <= 500000; wx += 100000) {
        double ax, ay, bx, by; WorldToScreen(wx, -505000, ax, ay); WorldToScreen(wx, 607000, bx, by);
        g.DrawLine(&gp, (REAL)ax, (REAL)ay, (REAL)bx, (REAL)by);
        double lx, ly; WorldToScreen(wx, 0, lx, ly); (void)lx; (void)ly;
    }
    for (double wy = -500000; wy <= 600000; wy += 100000) {
        double ax, ay, bx, by; WorldToScreen(-607000, wy, ax, ay); WorldToScreen(509000, wy, bx, by);
        g.DrawLine(&gp, (REAL)ax, (REAL)ay, (REAL)bx, (REAL)by);
    }
    if (g_scale * 7800 > 380) {
        for (double wx = -600000; wx <= 500000; wx += 100000) { double sx, sy; WorldToScreen(wx, -505000, sx, sy); if (sx > m.left && sx < m.right) Text(g, Fmt(L"%.0f", wx / 1000), (float)sx + 2, (float)m.top + 2, 9, C_DIM); }
        for (double wy = -500000; wy <= 600000; wy += 100000) { double sx, sy; WorldToScreen(-607000, wy, sx, sy); if (sy > m.top && sy < m.bottom) Text(g, Fmt(L"%.0f", wy / 1000), (float)m.left + 3, (float)sy + 1, 9, C_DIM); }
    }
}
static void DrawZones(Graphics& g) {
    for (auto& z : g_pois.zones) {
        bool sanct = z.kind == "sanctuary";
        if (sanct && !g_set.showSanct) continue; if (!sanct && !g_set.showMigr) continue;
        if (z.pts.size() < 3) continue;
        std::vector<PointF> pts; for (auto& p : z.pts) { double sx, sy; WorldToScreen(p.first, p.second, sx, sy); pts.push_back(PointF((REAL)sx, (REAL)sy)); }
        int ly = sanct ? LY_SANCT : LY_MIGR;
        Color c = LyColor(ly, sanct ? Color(255, 80, 255, 120) : Color(255, 215, 120, 255));
        double zo = std::clamp(g_ly[ly].opacity, 0, 200) / 100.0;
        int isc = IconScale(IconKey(sanct ? L"sanct" : L"migr", z.name, z.cx, z.cy));
        float zk = LyK(ly) * (float)isc;
        auto A = [&](double a) { return (BYTE)std::clamp(a * zo, 0.0, 255.0); };
        SolidBrush fill(Color(A(sanct ? 80 : 72), c.GetR(), c.GetG(), c.GetB()));
        Pen halo(Color(A(150), 0, 0, 0), 4.2f * g_dpi * zk); Pen pen(Color(A(245), c.GetR(), c.GetG(), c.GetB()), 2.4f * g_dpi * zk);
        halo.SetLineJoin(LineJoinRound); pen.SetLineJoin(LineJoinRound);
        if (zo > 0) {
            g.FillPolygon(&fill, pts.data(), (INT)pts.size());
            g.DrawPolygon(&halo, pts.data(), (INT)pts.size()); g.DrawPolygon(&pen, pts.data(), (INT)pts.size());
            if (g_scale > 0.11 || isc > 1) { double sx, sy; WorldToScreen(z.cx, z.cy, sx, sy); TextShadow(g, (sanct ? L"Sanctuary: " : L"Migration: ") + z.name, (float)sx - 30, (float)sy - 7, 10.5f * zk, Color(A(255), c.GetR(), c.GetG(), c.GetB()), true);
                if (isc >= 3) DrawFavStar(g, (float)sx - 38, (float)sy - 2, 7.f * g_dpi); }
        }
    }
}
// dark rounded pill behind a label: readable on any basemap
static void DrawPillLabel(Graphics& g, const std::wstring& t, float x, float y, float px, Color text, Color border, bool bold = true) {
    Font* f = MkFont(px, bold); RectF m = Measure(g, t, f); delete f;
    float padx = 4 * g_dpi, pady = 1.0f * g_dpi;
    RectF r(x, y, m.Width + padx * 2, px * g_dpi * 1.45f + pady * 2);
    FillRound(g, r, 4 * g_dpi, Color(205, 8, 10, 14), border);
    TextC(g, t, r, px, text, bold);
}
static float PillWidth(Graphics& g, const std::wstring& t, float px) { Font* f = MkFont(px, true); RectF m = Measure(g, t, f); delete f; return m.Width + 8 * g_dpi; }

static void DrawSpawns(Graphics& g) {
    if (!g_set.showSpawns) return;
    float sizeK = LyK(LY_FOOD);
    float k = FI() * sizeK;
    // v1.4: compact markers that can shrink with the layer Size (down to 25%), and zoom-aware labels.
    // Zoomed out, Food is small dots / triangles only, so the map is not flooded with red pills.
    // Full pills come back as you zoom in, when the Food size is raised, or for the spawn under the cursor.
    double zr = g_scale / std::max(1e-6, FitScale());
    // Keep pills off through typical "zoomed out" views (including the demo's ~247% start).
    bool showPills = zr >= 4.2;
    if (g_ly[LY_FOOD].size >= 140) showPills = zr >= 3.2;   // larger custom Food size reveals labels a bit sooner
    if (g_ly[LY_FOOD].size >= 175) showPills = zr >= 2.6;
    RECT mr = MapRect();
    struct Mark { float sx, sy, r; std::wstring name; Color c; int isc = 1; };
    std::vector<Mark> marks;
    for (auto& sp : g_spawns) {
        bool an = sp.kind == "animal", mi = sp.kind == "mineral";
        if (an && !g_set.spawnAnimal) continue; if (mi && !g_set.spawnMineral) continue; if (!an && !mi && !g_set.spawnPlant) continue;
        double sx, sy; WorldToScreen(sp.x, sp.y, sx, sy);
        Color c = LyColor(LY_FOOD, an ? Color(255, 255, 120, 90) : mi ? Color(255, 225, 225, 235) : Color(255, 150, 235, 90));
        c = Color(LyA(LY_FOOD, 255), c.GetR(), c.GetG(), c.GetB());
        int isc = IconScale(IconKey(L"food", sp.name, sp.x, sp.y));
        float base = an ? 3.2f : 2.6f;
        float r = base * std::clamp(k, 0.28f * g_dpi, 2.4f * g_dpi) * (float)isc;
        if (!showPills) r *= 0.85f;
        SolidBrush b(c); Pen o(Color(220, 0, 0, 0), std::max(0.8f, 1.1f * std::min(sizeK, 1.4f)));
        if (an) { PointF t[3] = {PointF((REAL)sx, (REAL)sy - r), PointF((REAL)sx + r, (REAL)sy + r * 0.8f), PointF((REAL)sx - r, (REAL)sy + r * 0.8f)}; g.FillPolygon(&b, t, 3); g.DrawPolygon(&o, t, 3); }
        else if (mi) { g.FillRectangle(&b, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); g.DrawRectangle(&o, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); }
        else { g.FillEllipse(&b, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); g.DrawEllipse(&o, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); }
        if (sx < mr.left - 40 || sx > mr.right + 40 || sy < mr.top - 40 || sy > mr.bottom + 40) continue;
        marks.push_back({(float)sx, (float)sy, r, sp.name, c, isc});
    }
    int hover = -1;
    if (g_cursorOnMap) {
        float best = 14.f * g_dpi;
        for (int i = 0; i < (int)marks.size(); i++) {
            float d = (float)hypot(marks[i].sx - g_cursorPt.x, marks[i].sy - g_cursorPt.y);
            if (d < best) { best = d; hover = i; }
        }
    }
    auto pill = [&](const Mark& m, float fs) {
        Font* f = MkFont(fs, true); RectF tm = Measure(g, m.name, f); delete f;
        float padx = 2.4f * g_dpi, pady = 0.6f * g_dpi;
        float w = tm.Width + padx * 2, h = fs * g_dpi * 1.28f + pady * 2;
        return RectF(m.sx + m.r + 2.f * g_dpi, m.sy - h * 0.55f, w, h);
    };
    auto drawPill = [&](const Mark& m, float fs) {
        RectF rc = pill(m, fs);
        FillRound(g, rc, 3 * g_dpi, Color(200, 8, 10, 14), Color((BYTE)(m.c.GetA() * 200 / 255), m.c.GetR(), m.c.GetG(), m.c.GetB()));
        TextC(g, m.name, rc, fs, Color(m.c.GetA(), std::min(255, m.c.GetR() + 30), std::min(255, m.c.GetG() + 30), std::min(255, m.c.GetB() + 30)), true);
        return rc;
    };
    float fs = std::clamp(9.0f * sizeK, 6.5f, 13.5f);
    std::vector<RectF> placed;
    if (showPills) {
        for (int i = 0; i < (int)marks.size(); i++) {
            if (i == hover) continue;
            RectF rc = pill(marks[i], fs);
            bool hit = false;
            for (auto& q : placed) if (rc.X < q.X + q.Width + 2 && rc.X + rc.Width + 2 > q.X && rc.Y < q.Y + q.Height + 1 && rc.Y + rc.Height + 1 > q.Y) { hit = true; break; }
            if (hit) continue;
            placed.push_back(rc);
            drawPill(marks[i], fs);
            if (marks[i].isc >= 3) DrawFavStar(g, marks[i].sx, marks[i].sy - marks[i].r - 6 * g_dpi, 5.5f * g_dpi);
        }
    } else {
        for (auto& m : marks) if (m.isc >= 3) DrawFavStar(g, m.sx, m.sy - m.r - 5 * g_dpi, 5.f * g_dpi);
        // favorites at 2x are already larger markers; 3x also gets a star even when labels are hidden
    }
    if (hover >= 0) drawPill(marks[hover], std::max(fs, 9.5f));
}
// v0.1.3: secondary = sub-regions / man-made landmarks (sites, gates, tunnels, bridges, collapsed points...). Everything else is a primary region.
static bool IsSecondaryRegion(const std::wstring& n) {
    auto starts = [&](const wchar_t* p) { return n.rfind(p, 0) == 0; };
    if (starts(L"Site ") || starts(L"Gate ") || starts(L"TN.") || starts(L"Collapsed") || starts(L"Storage")) return true;
    static const wchar_t* lm[] = {L"Dam", L"Estuary Weir", L"Highland Bridge", L"Log Bridge", L"Mad Grotto", L"Pipes", L"Pit's Antenna", L"Radio Tower"};
    for (auto* l : lm) if (n == l) return true;
    return false;
}
static void DrawPois(Graphics& g) {
    float k = FI();
    for (auto& p : g_pois.points) {
        bool water = p.kind == "water"; if (water && !g_set.showWater) continue;
        bool secondary = !water && IsSecondaryRegion(p.name);
        if (!water && !secondary && !g_set.showLocations) continue;
        if (secondary && !g_set.showSecondary) continue;
        double sx, sy; WorldToScreen(p.x, p.y, sx, sy);
        int isc = IconScale(IconKey(water ? L"water" : L"poi", p.name, p.x, p.y));
        if (water) {
            float wk = k * LyK(LY_WATER) * (float)isc; float r = 4.2f * wk;
            Color wc = LyColor(LY_WATER, Color(255, 70, 175, 255));
            SolidBrush halo(LyCA(LY_WATER, wc, 90)); g.FillEllipse(&halo, (REAL)sx - r - 2.5f * wk, (REAL)sy - r - 2.5f * wk, 2 * r + 5 * wk, 2 * r + 5 * wk);
            SolidBrush b(LyCA(LY_WATER, wc, 255)); Pen o(Color(LyA(LY_WATER, 255), 5, 15, 30), 1.4f); Pen w(Color(LyA(LY_WATER, 255), 220, 245, 255), 1.0f);
            g.FillEllipse(&b, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); g.DrawEllipse(&o, (REAL)sx - r - 1, (REAL)sy - r - 1, 2 * r + 2, 2 * r + 2);
            g.DrawEllipse(&w, (REAL)sx - r + 1.2f * k, (REAL)sy - r + 1.2f * k, 2 * r - 2.4f * k, 2 * r - 2.4f * k);
            if (g_scale > 0.08 || isc > 1) { Color wt = LyColor(LY_WATER, Color(255, 150, 215, 255)); TextShadow(g, p.name, (float)sx + r + 4, (float)sy - 8 * std::min(wk, 1.5f), 10.f * std::clamp(wk, 0.7f, 1.8f), Color(LyA(LY_WATER, 255), wt.GetR(), wt.GetG(), wt.GetB())); }
            if (isc >= 3) DrawFavStar(g, (float)sx, (float)sy - r - 7 * g_dpi, 6.f * g_dpi);
        } else {
            if (IsSecondaryRegion(p.name)) {
                if (g_set.secondaryRegions == 2) continue;
                if (g_set.secondaryRegions == 0 && g_scale < FitScale() * 2.2) continue;   // Auto: reveal secondary regions / landmarks when zoomed in
            }
            // primary regions stay visible at every zoom level (v0.1.3)
            int ly = secondary ? LY_SECONDARY : LY_REGION;
            float rk = k * LyK(ly) * (float)isc;
            float r = (secondary ? 2.2f : 2.6f) * rk;
            Color rc = LyColor(ly, secondary ? Color(255, 226, 214, 180) : Color(255, 255, 250, 235));
            SolidBrush b(Color(LyA(ly, 255), rc.GetR(), rc.GetG(), rc.GetB())); Pen o(Color(LyA(ly, 240), 0, 0, 0), 1.2f);
            g.FillEllipse(&b, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); g.DrawEllipse(&o, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r);
            TextShadow(g, p.name, (float)sx + r + 3, (float)sy - 8 * std::min(rk, 1.5f), (secondary ? 10.f : 11.f) * std::clamp(rk, 0.7f, 1.8f), Color(LyA(ly, 255), rc.GetR(), rc.GetG(), rc.GetB()));
            if (isc >= 3) DrawFavStar(g, (float)sx, (float)sy - r - 7 * g_dpi, 6.f * g_dpi);
        }
    }
}
static void DrawArrow(Graphics& g, double sx, double sy, double screenAngleRad, float len, Color c) {
    // arrow pointing along screenAngle (0 = right, clockwise positive in screen coords)
    float a = (float)screenAngleRad;
    PointF p[3] = {PointF((REAL)(sx + cos(a) * len), (REAL)(sy + sin(a) * len)), PointF((REAL)(sx + cos(a + 2.5f) * len * 0.7f), (REAL)(sy + sin(a + 2.5f) * len * 0.7f)), PointF((REAL)(sx + cos(a - 2.5f) * len * 0.7f), (REAL)(sy + sin(a - 2.5f) * len * 0.7f))};
    SolidBrush b(c); Pen o(Color(220, 0, 0, 0), 1.5f); g.FillPolygon(&b, p, 3); g.DrawPolygon(&o, p, 3);
}
static double BearingToScreenAngle(double bearing) {
    // convert compass bearing to screen direction using calibration
    double north = -cos(bearing * 3.14159265 / 180), east = sin(bearing * 3.14159265 / 180);   // world dx = -north, dy = east
    double sx, sy; g_cal.WorldDirToScreen(north, east, sx, sy); return atan2(sy, sx);
}
static void DrawCompassRing(Graphics& g, double sx, double sy) {
    float R = 34 * FP();
    Pen ring(Color(150, 232, 168, 64), 1.2f); g.DrawEllipse(&ring, (REAL)sx - R, (REAL)sy - R, 2 * R, 2 * R);
    const wchar_t* L[4] = {L"N", L"E", L"S", L"W"};
    for (int i = 0; i < 4; i++) { double a = BearingToScreenAngle(i * 90); float tx = (float)(sx + cos(a) * (R + 9 * g_dpi)), ty = (float)(sy + sin(a) * (R + 9 * g_dpi));
        TextC(g, L[i], RectF(tx - 10, ty - 9, 20, 18), i == 0 ? 12.f : 10.f, i == 0 ? Color(255, 255, 90, 90) : C_ACCENT, true); }
    for (int i = 0; i < 8; i++) { double a = BearingToScreenAngle(i * 45); Pen t(Color(170, 232, 168, 64), 1.0f); g.DrawLine(&t, (REAL)(sx + cos(a) * (R - 4)), (REAL)(sy + sin(a) * (R - 4)), (REAL)(sx + cos(a) * R), (REAL)(sy + sin(a) * R)); }
}
// v0.1.3: bold high-contrast chevron for the local player (gold fill, thick dark outline, light halo)
static void DrawPlayerChevron(Graphics& g, double sx, double sy, double ang, float r, bool stale) {
    float a = (float)ang;
    auto P = [&](float fx, float fy, float k) { float x = fx * r * k, y = fy * r * k; return PointF((REAL)(sx + x * cos(a) - y * sin(a)), (REAL)(sy + x * sin(a) + y * cos(a))); };
    auto shape = [&](float k) { return std::vector<PointF>{P(1.25f, 0, k), P(-0.85f, 0.95f, k), P(-0.35f, 0, k), P(-0.85f, -0.95f, k)}; };
    auto h = shape(1.45f);
    auto o = shape(1.0f);
    Color pc = stale ? Color(255, 190, 190, 190) : LyColor(LY_PLAYER, Color(255, 255, 200, 30));
    SolidBrush haloP(Color(LyA(LY_PLAYER, 120), 255, 255, 255)); g.FillPolygon(&haloP, h.data(), 4);
    SolidBrush b(Color(LyA(LY_PLAYER, 255), pc.GetR(), pc.GetG(), pc.GetB())); g.FillPolygon(&b, o.data(), 4);
    Pen outline(Color(LyA(LY_PLAYER, 255), 10, 10, 10), 2.6f * g_dpi); outline.SetLineJoin(LineJoinRound); g.DrawPolygon(&outline, o.data(), 4);
    Pen inner(Color(230, 255, 70, 50), 1.2f * g_dpi); inner.SetLineJoin(LineJoinRound); auto i2 = shape(0.62f); g.DrawPolygon(&inner, i2.data(), 4);
}
static void DrawPinShape(Graphics& g, const Pin& p, double sx, double sy, bool target) {
    const PinStyle& st = PIN[p.kind];
    Color baseC = p.hasCol ? p.col : st.col;
    Color pinC = p.hasCol ? Color(LyA(LY_POI, 255), baseC.GetR(), baseC.GetG(), baseC.GetB()) : LyColor(LY_POI, st.col);
    if (!p.hasCol) pinC = Color(LyA(LY_POI, 255), pinC.GetR(), pinC.GetG(), pinC.GetB());
    float k = FN() * LyK(LY_POI) * (float)std::clamp(p.scale, 1, 3);
    float r = 8 * k;
    if (p.kind == PK_RALLY) {   // pulsing rally marker
        double ph = (GetTickCount64() - p.created) % 1200 / 1200.0; float rr = r + (float)(ph * 16 * k);
        Pen pp(Color((BYTE)(220 * (1 - ph)), st.col.GetR(), st.col.GetG(), st.col.GetB()), 2.5f); g.DrawEllipse(&pp, (REAL)sx - rr, (REAL)sy - rr, 2 * rr, 2 * rr);
    }
    SolidBrush b(pinC); Pen o(Color(LyA(LY_POI, 230), 0, 0, 0), 1.5f);
    PointF d[4] = {PointF((REAL)sx, (REAL)sy - r), PointF((REAL)sx + r, (REAL)sy), PointF((REAL)sx, (REAL)sy + r), PointF((REAL)sx - r, (REAL)sy)};
    g.FillPolygon(&b, d, 4); g.DrawPolygon(&o, d, 4);
    TextC(g, st.glyph, RectF((REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r), 8.5f * std::clamp(k / g_dpi, 0.6f, 2.2f), Color(255, 10, 10, 10), true);
    if (target) { Pen tp(Color(255, 255, 255, 255), 2.0f); tp.SetDashStyle(DashStyleDash); g.DrawEllipse(&tp, (REAL)sx - r - 5, (REAL)sy - r - 5, 2 * r + 10, 2 * r + 10); }
    if (p.fav || p.scale >= 3) DrawFavStar(g, (float)sx + r * 0.85f, (float)sy - r * 0.95f, 6.f * g_dpi * std::max(1.f, (float)p.scale * 0.7f));
    std::wstring lab = p.name; if (p.kind == PK_RALLY && !p.owner.empty()) lab = p.owner + L": " + p.name;
    else if (!p.owner.empty() && p.owner != g_set.name) lab += L" (" + p.owner + L")";
    TextShadow(g, lab, (float)sx + r + 3, (float)sy - 8 * std::min(k / g_dpi, 1.6f), 10.f * std::clamp(k / g_dpi, 0.75f, 1.8f), pinC);
}
static bool TargetPos(double& x, double& y, std::wstring& name) {
    if (g_targetType == 1) { Pin* p = FindPin(g_targetId); if (p) { x = p->x; y = p->y; name = p->name; return true; } }
    if (g_targetType == 2) { auto it = g_peers.find(g_targetId); if (it != g_peers.end() && it->second.hasPos) { x = it->second.x; y = it->second.y; name = it->second.name; return true; } }
    g_targetType = 0; return false;
}

enum { B_MENU = 1, B_DEMO, B_PACK, B_CENTER, B_FOLLOW, B_TRAIL, B_ROSTER, B_LOCK, B_HELP, B_MIN, B_CLOSE, B_FIT, B_DL,
       B_MINI, B_QUESTS, B_LAYERS, B_MARKERS, B_ZOOM, B_MAPCTL, B_PINS, B_FULL,
       B_RS_POI, B_RS_WATER, B_RS_SANCT, B_RS_MIGR, B_RS_SPAWN, B_RS_PINS, B_RS_PACK,
       B_MC_ZIN, B_MC_ZOUT, B_MC_CENTER, B_MC_FULL, B_STYLE, B_FOOD, B_STYLE_DET, B_STYLE_LIGHT, B_STYLE_DARK, B_CHIP0 };

struct UiBtn { int id; std::wstring label, tip; Color col; bool lit; int kind; };   // kind: 0 normal, 1 mini gold, 2 close, 3 checkbox
static std::vector<RECT> g_stripRects;


static void DrawMmqButton(Graphics& g, const RECT& rr, const UiBtn& b, float fontPx) {
    RectF r((REAL)rr.left, (REAL)rr.top, (REAL)(rr.right - rr.left), (REAL)(rr.bottom - rr.top));
    POINT cur; GetCursorPos(&cur); ScreenToClient(g_drawHwnd ? g_drawHwnd : g_hwnd, &cur); bool hov = PtInRect(&rr, cur) && !g_set.clickThrough;
    Color bg = b.lit ? Color(255, (BYTE)(b.col.GetR() * 0.30), (BYTE)(b.col.GetG() * 0.30), (BYTE)(b.col.GetB() * 0.30)) : C_BTN;
    Color line = b.lit ? b.col : C_BTNLINE; Color txt = b.lit ? b.col : C_BTNTEXT;
    if (b.kind == 1) { bg = b.lit ? Color(255, 92, 72, 8) : Color(255, 46, 38, 10); if (hov) bg = Color(255, 120, 96, 16); line = C_GOLD; txt = Color(255, 255, 220, 70); }
    if (b.kind == 2) { bg = Color(255, 48, 30, 30); }
    if (hov && b.kind != 1) bg = Color(255, std::min(255, bg.GetR() + 30), std::min(255, bg.GetG() + 30), std::min(255, bg.GetB() + 30));
    SolidBrush br(bg); g.FillRectangle(&br, r);
    Pen bp(line, (b.lit || b.kind == 1) ? 1.6f : 1.f); g.DrawRectangle(&bp, r.X + 0.5f, r.Y + 0.5f, r.Width - 1, r.Height - 1);
    if (b.kind == 3) {
        float bs = 11 * g_dpi, bx = r.X + 5 * g_dpi, by = r.Y + (r.Height - bs) / 2; Pen cp(Color(255, 190, 190, 196), 1.2f); g.DrawRectangle(&cp, bx, by, bs, bs);
        if (b.lit) { Pen ck(Color(255, 120, 230, 120), 2.f); g.DrawLine(&ck, bx + 2.f, by + bs * 0.5f, bx + bs * 0.42f, by + bs - 2.5f); g.DrawLine(&ck, bx + bs * 0.42f, by + bs - 2.5f, bx + bs - 1.5f, by + 2.f); }
        Font* f = MkFont(fontPx, true); SolidBrush ct(b.lit ? Color(255, 200, 230, 170) : Color(255, 190, 190, 196)); g.DrawString(b.label.c_str(), -1, f, PointF(bx + bs + 4 * g_dpi, r.Y + (r.Height - fontPx * g_dpi * 1.4f) / 2), &ct); delete f;
        return;
    }
    if (b.id == B_FULL) { Pen ip(Color(255, 225, 225, 225), 1.4f); float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
        if (!g_fullscreen) g.DrawRectangle(&ip, cx - 5.5f, cy - 5.f, 11.f, 10.f);
        else { g.DrawRectangle(&ip, cx - 5.5f, cy - 2.5f, 8.f, 7.5f); g.DrawLine(&ip, cx - 3.f, cy - 5.f, cx + 5.5f, cy - 5.f); g.DrawLine(&ip, cx + 5.5f, cy - 5.f, cx + 5.5f, cy + 2.5f); }
        return; }
    TextC(g, b.label, r, fontPx, txt, true);
}
static int BtnWidth(Graphics& g, const UiBtn& b, int h, float fontPx) {
    Font* f = MkFont(fontPx, true); RectF m = Measure(g, b.label, f); delete f;
    int w = (int)ceil(m.Width) + S(16);
    if (b.id == B_FULL || b.label.size() <= 1) w = std::max(w, h + S(6));
    return w;
}
static void PlaceRow(Graphics& g, std::vector<UiBtn>& bs, int& x, int y, int h, int dir, float fontPx, int gap) {
    for (auto& b : bs) {
        int w = BtnWidth(g, b, h, fontPx);
        RECT r; if (dir < 0) { x -= w; r = {x, y, x + w, y + h}; x -= gap; } else { r = {x, y, x + w, y + h}; x += w + gap; }
        DrawMmqButton(g, r, b, fontPx);
        g_btns.push_back({r, b.id, b.label, b.tip, b.lit});
    }
}

// v0.1.4 bottom quick-layer chips: left-click toggles, right-click customizes
static const int CHIP_LAYERS[8] = {LY_SANCT, LY_MIGR, LY_WATER, LY_FOOD, LY_REGION, LY_SECONDARY, LY_PACK, LY_TRAIL};
static bool LayerOn(int ly) {
    switch (ly) {
    case LY_SANCT: return g_set.showSanct; case LY_MIGR: return g_set.showMigr; case LY_WATER: return g_set.showWater; case LY_FOOD: return g_set.showSpawns;
    case LY_REGION: return g_set.showLocations; case LY_SECONDARY: return g_set.showSecondary; case LY_POI: return g_set.showPins; case LY_PACK: return g_set.showPack;
    case LY_TRAIL: return g_set.trail; }
    return true;
}
static void SetLayerOn(int ly, bool on) {
    switch (ly) {
    case LY_SANCT: g_set.showSanct = on; break; case LY_MIGR: g_set.showMigr = on; break; case LY_WATER: g_set.showWater = on; break; case LY_FOOD: g_set.showSpawns = on; break;
    case LY_REGION: g_set.showLocations = on; break; case LY_SECONDARY: g_set.showSecondary = on; break; case LY_POI: g_set.showPins = on; break; case LY_PACK: g_set.showPack = on; break;
    case LY_TRAIL: g_set.trail = on; break; }
}
static const wchar_t* LAYER_HINT = L"Left-click: toggle  \u2022  Right-click: color, size & opacity";

static void DrawTopBar(Graphics& g, RECT cr) {
    int th = TopBarH();
    SolidBrush bar(C_BAR); g.FillRectangle(&bar, 0, 0, cr.right, th);
    Pen line(Color(255, 40, 42, 48), 1.f); g.DrawLine(&line, 0, th - 1, cr.right, th - 1);
    // right side: window controls, Help, Mini, Menu, Map Style pill
    int x = cr.right - S(6), h = th - S(10), y = S(5);
    std::vector<UiBtn> bs;
    bs.push_back({B_CLOSE, L"\u2715", g_miniMode ? L"Close the floating Mini-Map (the main map stays open)" : L"Close MMQ: The Isle Edition", C_BTNTEXT, false, 2});
    if (!g_miniMode) {
        bs.push_back({B_MIN, L"\u2014", L"Minimize", C_BTNTEXT, false, 0});
        bs.push_back({B_FULL, L"", g_fullscreen ? L"Leave full screen" : L"Full screen on this monitor", C_BTNTEXT, g_fullscreen, 0});
        bs.push_back({B_HELP, L"?", L"Quick Start / Help (F1)", C_BTNTEXT, g_showHelp, 0});
    }
    bs.push_back({B_MINI, L"Mini", g_miniMode ? L"Close the floating Mini-Map (Num0). The main map stays open." : (g_miniOpen ? L"Close the floating Mini-Map window (Num0)." : L"Open a separate floating Mini-Map window (Num0)."), C_GOLD, g_miniMode || g_miniOpen, 1});
    if (!g_miniMode) bs.push_back({B_MENU, L"Menu", L"Map & Style, Layers & Customization, Pack / Multiplayer Room, Overlay & Hotkeys, Help & Credits", Color(255, 200, 204, 212), false, 0});
    PlaceRow(g, bs, x, y, h, -1, g_miniMode ? 9.f : 10.f, S(4));
    int rightLimit = x - S(6);
    if (!g_miniMode) {
        // segmented Map Style pill: Detailed | Light | Dark
        int cur = std::clamp(g_set.mapStyle, 0, 2);
        int ids[3] = {B_STYLE_DET, B_STYLE_LIGHT, B_STYLE_DARK};
        const wchar_t* tips[3] = {L"Map style: VulnonaMAP Detailed", L"Map style: IsleMaps Light (clean, simplified terrain)", L"Map style: IsleMaps Dark (night)"};
        Font* f = MkFont(9.5f, true);
        int segW[3]; int total = S(4);
        for (int k = 0; k < 3; k++) { segW[k] = (int)ceil(Measure(g, STYLE_NAME[k], f).Width) + S(16); total += segW[k]; }
        delete f;
        int px = rightLimit - total - S(6);
        if (px > S(230)) {   // keep the style pill whenever it fits after the title
            RectF pill((REAL)px, (REAL)y, (REAL)total, (REAL)h);
            SolidBrush pb(Color(255, 24, 26, 30)); g.FillRectangle(&pb, pill); Pen pp(C_BTNLINE, 1.f); g.DrawRectangle(&pp, pill.X + 0.5f, pill.Y + 0.5f, pill.Width - 1, pill.Height - 1);
            int sx = px + S(2);
            for (int k = 0; k < 3; k++) {
                RECT r{sx, y + S(2), sx + segW[k], y + h - S(2)};
                bool on = cur == k && g_set.mapImage.empty();
                POINT c; GetCursorPos(&c); ScreenToClient(g_hwnd, &c); bool hov = PtInRect(&r, c);
                RectF seg((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
                if (on) { SolidBrush sb(Color(255, (BYTE)(140 * 0.30), (BYTE)(220 * 0.30), (BYTE)(255 * 0.30))); g.FillRectangle(&sb, seg); Pen sp(Color(255, 140, 220, 255), 1.6f); g.DrawRectangle(&sp, seg.X + 0.5f, seg.Y + 0.5f, seg.Width - 1, seg.Height - 1); }
                else if (hov) { SolidBrush sb(Color(255, 66, 68, 72)); g.FillRectangle(&sb, seg); }
                TextC(g, STYLE_NAME[k], seg, 9.5f, on ? Color(255, 140, 220, 255) : C_BTNTEXT, true);
                g_btns.push_back({r, ids[k], STYLE_NAME[k], tips[k], on});
                sx += segW[k];
            }
            rightLimit = px - S(8);
        }
    }
    // left: title + compact live status / coords pill
    std::wstring title = g_miniMode ? Fmt(L"MMQ Isle %ls", APP_VER) : Fmt(L"MMQ: The Isle Edition %ls", APP_VER);
    Font* tf = MkFont(g_miniMode ? 9.5f : 11.5f, true); float tw = Measure(g, title, tf).Width; delete tf;
    Text(g, title, (float)S(10), (float)(th - S(18)) / 2.f, g_miniMode ? 9.5f : 11.5f, Color(255, 226, 228, 232), true, false);
    if (!g_miniMode) {
        std::wstring st;
        if (g_hasPos) st = Fmt(L"X %.0f   Y %.0f   Z %.0f", g_px, g_py, g_pz) + (g_heading >= 0 ? Fmt(L"   %ls %.0f\u00B0", CompassPoint(g_heading), g_heading) : L"");
        else st = L"No position yet";
        if (g_demo) st += L"   \u2022  DEMO";
        int pins = 0; for (auto& p : g_pins) if (p.kind != PK_RALLY) pins++;
        if (pins) st += Fmt(L"   \u2022  %d pin%ls", pins, pins == 1 ? L"" : L"s");
        Font* sf = MkFont(9.5f); float sw = Measure(g, st, sf).Width; delete sf;
        float px = S(10) + tw + S(14), pw = sw + S(18), ph = (REAL)(th - S(12));
        if (px + pw < rightLimit) {
            SolidBrush sb(Color(255, 24, 26, 30)); g.FillRectangle(&sb, px, (REAL)S(6), pw, ph); Pen sp(Color(255, 60, 62, 70), 1.f); g.DrawRectangle(&sp, px + 0.5f, (REAL)S(6) + 0.5f, pw - 1, ph - 1);
            TextC(g, st, RectF(px, (REAL)S(6), pw, ph), 9.5f, g_hasPos ? Color(255, 150, 222, 210) : C_DIM, false);
        }
    }
}

static void DrawBottomBar(Graphics& g, RECT cr) {
    if (BottomBarH() == 0) return;
    int bh = BottomBarH(), top = cr.bottom - bh;
    SolidBrush bar(C_BAR); g.FillRectangle(&bar, 0, top, cr.right, bh);
    Pen line(Color(255, 40, 42, 48), 1.f); g.DrawLine(&line, 0, top, cr.right, top);
    int h = bh - S(10), y = top + S(5), gap = S(5);
    // right cluster: zoom out, zoom %, zoom in, Center, Fit
    double fit = FitScale(); int zpct = (int)lround(g_scale / fit * 100);
    std::vector<UiBtn> right;
    if (cr.right >= S(420)) right.push_back({B_CENTER, L"Center", L"Center the map on your position (Num5)", Color(255, 200, 200, 210), false, 0});
    right.push_back({B_MC_ZIN, L"+", L"Zoom in (Num+)", Color(255, 120, 190, 255), false, 0});
    if (cr.right >= S(500)) right.push_back({B_ZOOM, Fmt(L"%d%%", zpct), L"Zoom level. Click to zoom in, right-click to zoom out.", Color(255, 120, 190, 255), false, 0});
    right.push_back({B_MC_ZOUT, L"\u2212", L"Zoom out (Num-)", Color(255, 120, 190, 255), false, 0});
    if (cr.right >= S(640)) right.insert(right.begin(), {B_FIT, L"Fit", L"Show the whole map (also Menu > View)", Color(255, 200, 200, 210), false, 0});
    int rx = cr.right - S(6);
    PlaceRow(g, right, rx, y, h, -1, 10.f, S(4));
    int limit = rx - S(8);
    // left: Layers panel button + one chip per core layer
    int x = S(6);
    std::vector<UiBtn> lb; lb.push_back({B_LAYERS, L"Layers", L"Layers panel: every layer with its color, size and opacity", C_GOLD, g_showLayers, 1});
    PlaceRow(g, lb, x, y, h, +1, 10.f, gap);
    bool compact = false;
    {
        Font* f = MkFont(10.f, true); int need = 0;
        for (int i = 0; i < 8; i++) need += (int)ceil(Measure(g, LYCHIP[CHIP_LAYERS[i]], f).Width) + S(16) + S(14) + gap;
        delete f;
        compact = x + need > limit;
    }
    for (int i = 0; i < 8; i++) {
        int ly = CHIP_LAYERS[i]; bool on = LayerOn(ly); Color c = LySwatch(ly);
        std::wstring label = compact ? L"" : LYCHIP[ly];
        Font* f = MkFont(10.f, true); int w = compact ? S(22) : (int)ceil(Measure(g, label, f).Width) + S(16) + S(14); delete f;
        if (x + w > limit) break;
        RECT r{x, y, x + w, y + h};
        POINT cur; GetCursorPos(&cur); ScreenToClient(g_hwnd, &cur); bool hov = PtInRect(&r, cur) && !g_set.clickThrough;
        Color bg = on ? Color(255, (BYTE)(c.GetR() * 0.30), (BYTE)(c.GetG() * 0.30), (BYTE)(c.GetB() * 0.30)) : C_BTN;
        if (hov) bg = Color(255, std::min(255, bg.GetR() + 30), std::min(255, bg.GetG() + 30), std::min(255, bg.GetB() + 30));
        SolidBrush bb(bg); g.FillRectangle(&bb, (REAL)r.left, (REAL)r.top, (REAL)w, (REAL)h);
        Pen border(on ? c : C_BTNLINE, on ? 1.6f : 1.f); g.DrawRectangle(&border, (REAL)r.left + 0.5f, (REAL)r.top + 0.5f, (REAL)w - 1, (REAL)h - 1);
        float ds = 9 * g_dpi, dx = (float)r.left + S(8), dy = (float)r.top + (h - ds) / 2.f;
        if (compact) dx = (float)r.left + (w - ds) / 2.f;
        if (on) { SolidBrush d(c); g.FillEllipse(&d, dx, dy, ds, ds); Pen o(Color(255, 0, 0, 0), 1.f); g.DrawEllipse(&o, dx, dy, ds, ds); }
        else { Pen d(Color(255, 110, 110, 110), 1.3f); g.DrawEllipse(&d, dx, dy, ds, ds); }
        if (!compact) {
            RectF tr(dx + ds + S(5), (REAL)r.top, (REAL)(r.right - (dx + ds + S(5))), (REAL)h);
            Font* ff = MkFont(10.f, true); StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentCenter);
            SolidBrush tb(on ? c : Color(255, 150, 150, 150)); g.DrawString(label.c_str(), -1, ff, tr, &sf, &tb); delete ff;
        }
        std::wstring tip = std::wstring(LYNAME[ly]) + (on ? L" (shown)" : L" (hidden)") + L"\n" + LAYER_HINT;
        if (ly == LY_SECONDARY) tip += std::wstring(L"\nMode: ") + (g_set.secondaryRegions == 1 ? L"On" : g_set.secondaryRegions == 2 ? L"Off" : L"Auto");
        g_btns.push_back({r, B_CHIP0 + i, LYCHIP[ly], tip, on});
        x += w + gap;
    }
    if (!g_map) { std::vector<UiBtn> dl; dl.push_back({B_DL, L"Get map", L"Download the Gateway basemap from VulnonaMAP", C_GOLD, false, 0}); if (x + S(80) < limit) PlaceRow(g, dl, x, y, h, +1, 10.f, gap); }
}

static void DrawRightStrip(Graphics& g, RECT m) { (void)g; (void)m; g_stripRects.clear(); }   // v0.1.4: removed, the bottom bar is the one home for layer toggles
static void DrawMiniControls(Graphics& g, RECT m) {
    if (!g_miniMode || !g_set.miniControls) return;
    float k = g_set.miniCtrlScale / 100.f;
    int h = (int)(S(18) * k), w = (int)(S(22) * k), gap = S(2);
    int x = m.left + S(6), y = m.top + S(6);
    struct E { int id; const wchar_t* label; const wchar_t* tip; };
    E es[] = {{B_MC_ZOUT, L"\u2212", L"Zoom out (Num-)"}, {B_MC_ZIN, L"+", L"Zoom in (Num+)"}, {B_MC_CENTER, L"\u25CE", L"Center on me (Num5)"}, {B_MC_FULL, L"\u2715", L"Close the floating Mini-Map (Num0)"}};
    for (auto& e : es) {
        int ww = e.id == B_MC_FULL ? (int)(S(34) * k) : w;
        RECT r{x, y, x + ww, y + h};
        UiBtn b{e.id, e.label, e.tip, C_GOLD, false, e.id == B_MC_FULL ? 1 : 0};
        DrawMmqButton(g, r, b, 9.5f * k);
        g_btns.push_back({r, e.id, e.label, e.tip, false});
        x += ww + gap;
    }
}

static void DrawRoster(Graphics& g, RECT m) {
    if (!g_set.roster) return;
    std::vector<Peer*> ps; for (auto& kv : g_peers) ps.push_back(&kv.second);
    std::sort(ps.begin(), ps.end(), [](Peer* a, Peer* b) { if (!g_hasPos || !a->hasPos || !b->hasPos) return a->name < b->name; return DistanceM(g_px, g_py, a->x, a->y) < DistanceM(g_px, g_py, b->x, b->y); });
    int w = S(215), rowh = S(34); int h = S(26) + rowh * std::max<int>(1, (int)ps.size()) + S(6);
    int x = m.right - w - S(8) - ((!g_miniMode && g_set.rightStrip) ? S(92) : 0), y = m.top + S(8);
    FillRound(g, RectF((REAL)x, (REAL)y, (REAL)w, (REAL)h), 6, Color(246, 16, 21, 28), Color(255, 60, 72, 90));
    std::wstring title = g_room ? L"Pack " + g_roomPretty : (g_demo ? L"Pack (demo)" : L"Pack roster");
    Text(g, title, (float)x + S(8), (float)y + S(4), 10.5f, C_ACCENT, true, false);
    ULONGLONG now = GetTickCount64();
    int ry = y + S(24);
    if (ps.empty()) { Text(g, g_room ? L"Waiting for packmates..." : L"No pack yet. Menu > Pack / Multiplayer Room.", (float)x + S(8), (float)ry + S(4), 9.5f, C_DIM, false, false); return; }
    for (auto* p : ps) {
        Color c = PEERCOL[p->col % 8];
        SolidBrush b(c); g.FillEllipse(&b, x + S(8), ry + S(6), S(11), S(11)); Pen rb(Color(255, 0, 0, 0), 1.4f); g.DrawEllipse(&rb, x + S(8), ry + S(6), S(11), S(11));
        std::wstring tag; if (!p->dino.empty() || !p->stage.empty()) tag = p->dino + (p->dino.empty() || p->stage.empty() ? L"" : L" \u00B7 ") + p->stage;
        Text(g, p->name + (p->sim ? L" (sim)" : L""), (float)x + S(24), (float)ry, 10.5f, C_TEXT, true, false);
        { RectF nm = Measure(g, p->name + (p->sim ? L" (sim)" : L""), MkFont(10.5f, true));
          Text(g, std::wstring(PEERCOLNAME[p->col % 8]) + (tag.empty() ? L"" : L"  \u00B7 " + tag), (float)x + S(28) + nm.Width, (float)ry + 1, 9.f, c, true, false); }
        std::wstring line2;
        if (p->hasPos && g_hasPos) { double d = DistanceM(g_px, g_py, p->x, p->y), br = BearingDeg(g_px, g_py, p->x, p->y); line2 = FmtDist(d) + L"  " + CompassPoint(br) + Fmt(L" %.0f\u00B0", br); }
        else line2 = p->hasPos ? L"position known" : L"no position yet";
        ULONGLONG age = now - (p->hasPos ? p->posSeen : p->seen);
        line2 += L"   " + FmtAge(age) + L" ago";
        Text(g, line2, (float)x + S(24), (float)ry + S(15), 9.5f, age > 120000 ? Color(255, 200, 140, 90) : C_TEAL, false, false);
        ry += rowh;
    }
}

static void DrawStatus(Graphics& g, RECT cr) {
    if (StatusH() == 0) return;
    int sh = StatusH(), top = cr.bottom - BottomBarH() - sh;
    SolidBrush bar(Color(240, 14, 16, 18)); g.FillRectangle(&bar, 0, top, cr.right, sh);
    Pen line(Color(255, 40, 42, 48), 1.f); g.DrawLine(&line, 0, top, cr.right, top);
    ULONGLONG now = GetTickCount64();
    std::wstring l1;
    if (g_hasPos) l1 = L"Position updated " + FmtAge(now - g_posTime) + L" ago";
    else l1 = L"No position yet. In game: Tab, click Asset Location.";
    l1 += std::wstring(L"      ") + LAYER_HINT;
    std::wstring l2; bool tgt = false;
    double tx, ty; std::wstring tn;
    if (TargetPos(tx, ty, tn) && g_hasPos) {
        double d = DistanceM(g_px, g_py, tx, ty), br = BearingDeg(g_px, g_py, tx, ty); tgt = true;
        l2 = L"Target " + tn + L": " + FmtDist(d) + Fmt(L"  %ls %.0f\u00B0  ETA ~", CompassPoint(br), br) + FmtEta(EtaSeconds(d, g_set.speed));
    } else if (g_targetType) l2 = L"Target selected - waiting for your position.";
    else l2 = L"Right-click: pins / ping / navigate.  Wheel = zoom, drag = pan.";
    if (!g_status.empty() && now < g_statusUntil) { l2 = g_status; tgt = true; }
    std::wstring rs;
    if (g_nc) { int st = g_nc->state; rs = L"Pack " + g_roomPretty + L" " + (st == 2 ? L"online" : st == 1 ? L"connecting..." : st == 3 ? L"reconnecting..." : L"offline"); }
    else rs = L"Pack: off";
    Font* f = MkFont(9.5f);
    RectF b1 = Measure(g, l1, f), brs = Measure(g, rs, f);
    delete f;
    float ty2 = (float)top + (sh - S(15)) / 2.f;
    Text(g, l1, (float)S(8), ty2, 9.5f, C_TEXT, false, false);
    float rx = cr.right - brs.Width - S(8);
    bool showRight = rx > S(8) + b1.Width + S(200);
    if (showRight) Text(g, rs, rx, ty2, 9.5f, g_nc && g_nc->state == 2 ? C_TEAL : C_DIM, false, false);
    float lx = S(8) + b1.Width + S(18);
    float maxRight = showRight ? rx - S(12) : cr.right - S(8);
    if (maxRight - lx > S(60)) {
        Region old; g.GetClip(&old); g.SetClip(RectF(lx, (REAL)top, maxRight - lx, (REAL)sh), CombineModeIntersect);
        Text(g, l2, lx, ty2, 9.5f, tgt ? C_ACCENT : C_DIM, false, false);
        g.SetClip(&old);
    }
}

static const wchar_t* HELP_TEXT =
L"NEW TO THE ISLE?  The Isle is a dinosaur survival game. You ARE a dinosaur: you hatch small, grow up, hunt or graze,\r\n"
L"drink, and try not to get eaten. The game has NO minimap and NO compass on screen, and other players can be dangerous.\r\n"
L"So players constantly want to know: where am I, where is water, where is my pack, and which way do I walk?\r\n\r\n"
L"HOW PLAYERS USE THIS APP\r\n"
L"  1. Run The Isle in Borderless Windowed mode and keep this window on top (or on a second monitor).\r\n"
L"  2. In game press Tab (Status panel) and click the Asset Location numbers. The game copies X, Y, Z.\r\n"
L"  3. This app sees the copied text on the Windows clipboard and moves your marker. Nothing touches the game.\r\n"
L"  4. Click Pack, share the room code with friends: everyone in the room sees each other live, encrypted.\r\n\r\n"
L"CONTROLS\r\n"
L"  Mouse wheel: zoom     Drag: pan     Right-click: add pins / ping / navigate     Drag title bar: move window\r\n"
L"  Drag edges: resize    Double-click a pin or packmate: navigate to it (distance, bearing, ETA)\r\n"
L"  Optional global hotkeys (Menu): Ctrl+Alt+C click-through, F center, R roster, P ping my spot, D demo, T trail, +/- zoom\r\n\r\n"
L"MINI-MAP AND CONTROLS (Mini Map Quest family look)\r\n"
L"  Mini (top right) or Num0: opens a separate floating Mini-Map window. The main map stays open.\r\n  The Mini-Map can be resized by dragging any edge or corner, zoomed with the wheel and moved by its title bar.\r\n"
L"  Layers (bottom left) or the right-edge buttons: POIs, water, sanctuaries, migration, AI food spawns, pins, packmates.\r\n"
L"  Markers (bottom bar): resize player, packmate, POI and pin markers; Fixed size or Track zoom.\r\n"
L"  Quests (bottom bar): placeholder tab for future Isle objectives, with a simple survival checklist.\r\n"
L"  Numpad (while this window has focus): Num+ / Num- zoom, Num8/2/4/6 pan, Num5 center, Num0 Mini, Num7/Num1 marker size\r\n\r\n"
L"DEMO MODE lets you try everything without owning or launching The Isle.\r\n\r\n"
L"MAP STYLE (bottom bar 'Map: ...' button cycles, or Menu > Map Style)\r\n"
L"  VulnonaMAP Detailed, IsleMaps Light (clean simplified terrain) and IsleMaps Dark (night). Switching keeps zoom, pins and trails.\r\n"
L"  Zone Opacity and Secondary Regions (Auto / On / Off) are in the Menu. Food / AI spawns: bottom bar 'Food' button.\r\n"
L"  Pack colours: Red, Purple, Cyan, Yellow, Orange, Lime, Pink, White - shown on the map and in the roster.\r\n\r\n"
L"CREDITS  Map data and detailed basemap: VulnonaMAP by Coco.N (vulnona.com/game/map).\r\n"
L"  Light and Dark clean Gateway maps: IsleMaps, created by Pont & Emeara (https://www.islemaps.com/).\r\n"
L"  Help and updates: MMQ.live Discord https://discord.gg/W92PBZqf2f\r\n"
L"Click anywhere to close this help.";

static void DrawHelp(Graphics& g, RECT cr) {
    if (!g_showHelp) return;
    SolidBrush dim(Color(170, 0, 0, 0)); g.FillRectangle(&dim, 0, 30, cr.right, cr.bottom - 30);
    float w = std::min<float>((float)cr.right - 30, 720 * g_dpi), h = std::min<float>((float)cr.bottom - 70, 640 * g_dpi);
    float x = (cr.right - w) / 2, y = 40;
    FillRound(g, RectF(x, y, w, h), 8, Color(245, 18, 23, 31), C_ACCENT);
    Text(g, L"Quick Start - MMQ: The Isle Edition", x + 16, y + 10, 14.f, C_ACCENT, true, false);
    Font* f = MkFont(10.5f); SolidBrush b(C_TEXT); g.DrawString(HELP_TEXT, -1, f, RectF(x + 16, y + 40, w - 32, h - 50), nullptr, &b); delete f;
}

// ---- v1.1 panels: Layers (Tarkov MMQ style drop-down) and Quests & Survival Goals placeholder ----

struct PanelRow { RECT r; int id; std::wstring label; int check; Color col; bool header; };   // check: -1 none, 0 off, 1 on
static std::vector<PanelRow> g_panelRows;
static RECT g_layersRect{}, g_questsRect{};

static void PanelBox(Graphics& g, RECT r) {
    SolidBrush bg(Color(248, 22, 24, 28)); g.FillRectangle(&bg, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    Pen p(Color(255, 120, 120, 128), 1.f); g.DrawRectangle(&p, (REAL)r.left + 0.5f, (REAL)r.top + 0.5f, (REAL)(r.right - r.left - 1), (REAL)(r.bottom - r.top - 1));
}
static void DrawCheck(Graphics& g, float x, float y, int on, Color col) {
    float bs = 13 * g_dpi;
    Pen cp(Color(255, 170, 170, 176), 1.2f); g.DrawRectangle(&cp, x, y, bs, bs); (void)col;
    if (on) { Pen ck(Color(255, 130, 240, 140), 2.f); g.DrawLine(&ck, x + 2.5f, y + bs * 0.52f, x + bs * 0.42f, y + bs - 3.f); g.DrawLine(&ck, x + bs * 0.42f, y + bs - 3.f, x + bs - 2.f, y + 2.5f); }
}
static void DrawSwatch(Graphics& g, float x, float y, float w, float h, Color c) {
    FillRound(g, RectF(x, y, w, h), 3 * g_dpi, c, Color(255, 10, 10, 12));
    Pen hi(Color(90, 255, 255, 255), 1.f); g.DrawLine(&hi, x + 2, y + 1.5f, x + w - 2, y + 1.5f);
}
static void DrawGear(Graphics& g, float cx, float cy, float r, Color c) {
    Pen p(c, 1.5f * g_dpi);
    g.DrawEllipse(&p, cx - r * 0.62f, cy - r * 0.62f, r * 1.24f, r * 1.24f);
    for (int i = 0; i < 8; i++) { float a = i * 3.14159265f / 4; g.DrawLine(&p, cx + cos(a) * r * 0.62f, cy + sin(a) * r * 0.62f, cx + cos(a) * r, cy + sin(a) * r); }
    SolidBrush b(c); g.FillEllipse(&b, cx - r * 0.2f, cy - r * 0.2f, r * 0.4f, r * 0.4f);
}

// panel row ids: 1400+ly toggle, 1420+ly customize (swatch / gear), 1440+i extra toggles
enum { PR_TOGGLE = 1400, PR_EDIT = 1420, PR_ANIMAL = 1440, PR_PLANT, PR_MINERAL, PR_GRID, PR_PTRAILS, PR_SECMODE, PR_RESETALL, PR_CLOSE };

static void DrawLayersPanel(Graphics& g, RECT cr) {
    g_panelRows.clear();
    if (!g_showLayers || g_miniMode) return;
    RECT anchor{}; bool found = false;
    for (auto& b : g_btns) if (b.id == B_LAYERS) { anchor = b.r; found = true; }
    int w = S(392), rh = S(26), head = S(34), foot = S(30);
    int rowsN = LY_COUNT + 4;
    int h = head + rh * rowsN + foot;
    int x = found ? anchor.left : S(6);
    int y = (found ? anchor.top : cr.bottom - BottomBarH()) - h - S(4);
    if (x + w > cr.right - S(4)) x = cr.right - S(4) - w; if (x < S(4)) x = S(4);
    int avail = (found ? anchor.top : cr.bottom) - TopBarH() - S(8);
    if (h > avail) { rh = std::max(S(18), (avail - head - foot) / rowsN); h = head + rh * rowsN + foot; y = (found ? anchor.top : cr.bottom - BottomBarH()) - h - S(4); }
    if (y < TopBarH() + S(2)) y = TopBarH() + S(2);
    g_layersRect = {x, y, x + w, y + h};
    PanelBox(g, g_layersRect);
    // header
    Text(g, L"Layers", (float)x + S(12), (float)y + S(8), 12.f, C_GOLD, true, false);
    Text(g, L"on / off    color    size    opacity", (float)x + S(62), (float)y + S(11), 9.f, C_DIM, false, false);
    RECT cb{x + w - S(28), y + S(7), x + w - S(8), y + S(27)};
    UiBtn xb{B_LAYERS, L"\u2715", L"Close Layers", C_BTNTEXT, false, 2}; DrawMmqButton(g, cb, xb, 9.f);
    g_panelRows.push_back({cb, PR_CLOSE, L"", -1, C_BTNTEXT, false});
    Pen sep(Color(255, 44, 48, 56), 1.f); g.DrawLine(&sep, x + S(8), y + head - S(2), x + w - S(8), y + head - S(2));
    int ry = y + head;
    const int order[LY_COUNT] = {LY_SANCT, LY_MIGR, LY_WATER, LY_FOOD, LY_REGION, LY_SECONDARY, LY_POI, LY_PACK, LY_TRAIL, LY_PLAYER};
    auto drawRow = [&](int ly, const std::wstring& name, int indent, bool canToggle) {
        RECT rr{x + S(6), ry, x + w - S(6), ry + rh};
        POINT cur; GetCursorPos(&cur); ScreenToClient(g_hwnd, &cur);
        if (PtInRect(&rr, cur)) { SolidBrush hb(Color(255, 26, 29, 35)); g.FillRectangle(&hb, (REAL)rr.left, (REAL)rr.top, (REAL)(rr.right - rr.left), (REAL)rh); }
        int on = canToggle ? (LayerOn(ly) ? 1 : 0) : -1;
        float cy = (float)ry + rh / 2.f;
        if (canToggle) { DrawCheck(g, (float)rr.left + S(6 + indent), cy - S(13) / 2.f, on, Color(255, 120, 230, 120));
            RECT ck{rr.left, ry, rr.left + S(26 + indent), ry + rh}; g_panelRows.push_back({ck, PR_TOGGLE + ly, name, on, LySwatch(ly), false}); }
        Color sw = LySwatch(ly);
        float sx = (float)rr.left + S(30 + indent), sww = 22 * g_dpi, swh = 14 * g_dpi;
        DrawSwatch(g, sx, cy - swh / 2, sww, swh, sw);
        RECT sr{(LONG)sx - S(3), ry, (LONG)(sx + sww) + S(3), ry + rh}; g_panelRows.push_back({sr, PR_EDIT + ly, name, -1, sw, false});
        std::wstring label = name;
        if (ly == LY_SECONDARY) label += std::wstring(L"   \u00B7  ") + (g_set.secondaryRegions == 1 ? L"On" : g_set.secondaryRegions == 2 ? L"Off" : L"Auto");
        bool customized = g_ly[ly].hasCol || g_ly[ly].size != 100 || g_ly[ly].opacity != 100;
        Text(g, label, sx + sww + S(8), cy - S(8), 10.f, on == 0 ? C_DIM : C_TEXT, false, false);
        std::wstring meta = Fmt(L"%d%%   %d%%", g_ly[ly].size, g_ly[ly].opacity) + (customized ? L"" : L"");
        Font* mf = MkFont(9.f); float mw = Measure(g, meta, mf).Width; delete mf;
        float gx = (float)rr.right - S(22);
        Text(g, meta, gx - S(10) - mw, cy - S(7), 9.f, customized ? C_ACCENT : C_DIM, false, false);
        RECT gr{(LONG)gx - S(6), ry, rr.right, ry + rh};
        bool gh = PtInRect(&gr, cur);
        DrawGear(g, gx + S(4), cy, 6.5f * g_dpi, gh ? C_GOLD : Color(255, 170, 176, 186));
        g_panelRows.push_back({gr, PR_EDIT + ly, name, -1, sw, false});
        // clicking the name also opens customize
        RECT nr{(LONG)(sx + sww) + S(4), ry, (LONG)(gx - S(10) - mw), ry + rh}; g_panelRows.push_back({nr, PR_EDIT + ly, name, -1, sw, false});
        ry += rh;
    };
    for (int k = 0; k < LY_COUNT; k++) {
        int ly = order[k];
        drawRow(ly, LYNAME[ly], 0, ly != LY_PLAYER);
        if (ly == LY_FOOD) {
            struct E { int id; const wchar_t* n; bool on; Color c; } es[] = {{PR_ANIMAL, L"Animals (boar, deer, goat...)", g_set.spawnAnimal, Color(255, 255, 120, 90)}, {PR_PLANT, L"Plants (fruit, mushrooms...)", g_set.spawnPlant, Color(255, 150, 235, 90)}, {PR_MINERAL, L"Minerals (salt rocks)", g_set.spawnMineral, Color(255, 225, 225, 235)}};
            for (auto& e : es) {
                RECT rr{x + S(6), ry, x + w - S(6), ry + rh};
                DrawCheck(g, (float)rr.left + S(24), (float)ry + (rh - S(13)) / 2.f, e.on, Color(255, 120, 230, 120));
                SolidBrush d(e.c); g.FillEllipse(&d, (REAL)rr.left + S(48), (REAL)ry + rh / 2.f - S(4), (REAL)S(8), (REAL)S(8));
                Text(g, e.n, (float)rr.left + S(62), (float)ry + rh / 2.f - S(8), 9.5f, e.on ? C_TEXT : C_DIM, false, false);
                g_panelRows.push_back({rr, e.id, e.n, e.on, e.c, false});
                ry += rh;
            }
        }
    }
    {   // grid + packmate trails
        struct E { int id; const wchar_t* n; bool on; } es[] = {{PR_GRID, L"Coordinate grid", g_set.showGrid}, {PR_PTRAILS, L"Packmate trails", g_set.peerTrails}};
        // these two share the footer area? No: put them as compact row in footer left? Keep simple: they were counted in rowsN (4 = 3 food + 1 combined)
        RECT rr{x + S(6), ry, x + w / 2, ry + rh};
        DrawCheck(g, (float)rr.left + S(6), (float)ry + (rh - S(13)) / 2.f, es[0].on, Color(255, 120, 230, 120));
        Text(g, es[0].n, (float)rr.left + S(26), (float)ry + rh / 2.f - S(8), 9.5f, es[0].on ? C_TEXT : C_DIM, false, false);
        g_panelRows.push_back({rr, PR_GRID, es[0].n, es[0].on, C_TEXT, false});
        RECT r2{x + w / 2, ry, x + w - S(6), ry + rh};
        DrawCheck(g, (float)r2.left + S(6), (float)ry + (rh - S(13)) / 2.f, es[1].on, Color(255, 120, 230, 120));
        Text(g, es[1].n, (float)r2.left + S(26), (float)ry + rh / 2.f - S(8), 9.5f, es[1].on ? C_TEXT : C_DIM, false, false);
        g_panelRows.push_back({r2, PR_PTRAILS, es[1].n, es[1].on, C_TEXT, false});
        ry += rh;
    }
    g.DrawLine(&sep, x + S(8), ry + S(1), x + w - S(8), ry + S(1));
    Text(g, LAYER_HINT, (float)x + S(12), (float)ry + S(8), 9.f, C_DIM, false, false);
    std::wstring ra = L"Reset all";
    Font* rf = MkFont(9.f, true); int rw = (int)Measure(g, ra, rf).Width + S(16); delete rf;
    RECT rb{x + w - rw - S(8), ry + S(5), x + w - S(8), y + h - S(5)};
    UiBtn rbb{0, ra, L"Reset every layer to its default color, size and opacity", C_BTNTEXT, false, 0}; DrawMmqButton(g, rb, rbb, 9.f);
    g_panelRows.push_back({rb, PR_RESETALL, ra, -1, C_TEXT, false});
}

// ---------------------------------------------------------------- v0.1.4 Customize Layer popup
static int g_editLayer = -1; static int g_startEdit = -1; static bool g_dumpLayout = false;
static RECT g_editRect{}; static POINT g_editAnchor{};
struct EdHit { RECT r; int id; };
static std::vector<EdHit> g_edHits;
enum { ED_SWATCH0 = 1, ED_DEFAULT = 40, ED_HEX, ED_SIZE_SL, ED_OP_SL, ED_SIZEP0 = 50, ED_OPP0 = 60, ED_SEC_AUTO = 70, ED_SEC_ON, ED_SEC_OFF, ED_RESET, ED_CLOSE, ED_VISIBLE };
static bool g_hexFocus = false; static std::wstring g_hexBuf;
static int g_edDrag = 0;   // 1 size, 2 opacity
static RECT g_sizeTrack{}, g_opTrack{};

static void OpenLayerEditor(int ly, POINT anchor) { g_editLayer = ly; g_editAnchor = anchor; g_hexFocus = false; g_hexBuf = LyHex(LySwatch(ly)).substr(1); g_showQuests = false; }
static void CloseLayerEditor() { if (g_editLayer >= 0) SaveSettings(); g_editLayer = -1; g_hexFocus = false; g_edDrag = 0; }

static void DrawSlider(Graphics& g, RECT track, int val, int lo, int hi, Color c) {
    float y = (track.top + track.bottom) / 2.f, x0 = (float)track.left, x1 = (float)track.right;
    float t = (float)(val - lo) / (float)(hi - lo); float kx = x0 + (x1 - x0) * t;
    FillRound(g, RectF(x0, y - 2.5f * g_dpi, x1 - x0, 5 * g_dpi), 2.5f * g_dpi, Color(255, 44, 48, 56), Color(0, 0, 0, 0));
    FillRound(g, RectF(x0, y - 2.5f * g_dpi, std::max(1.f, kx - x0), 5 * g_dpi), 2.5f * g_dpi, c, Color(0, 0, 0, 0));
    float kr = 7 * g_dpi;
    SolidBrush kb(Color(255, 236, 238, 242)); g.FillEllipse(&kb, kx - kr, y - kr, 2 * kr, 2 * kr);
    Pen kp(c, 2.f); g.DrawEllipse(&kp, kx - kr, y - kr, 2 * kr, 2 * kr);
}
static void DrawLayerEditor(Graphics& g, RECT cr) {
    g_edHits.clear();
    if (g_editLayer < 0 || g_miniMode) return;
    int ly = g_editLayer;
    int w = S(440), h = S(ly == LY_SECONDARY ? 318 : 286);
    int x = g_editAnchor.x - w / 2, y = g_editAnchor.y - h - S(8);
    if (g_editAnchor.y < cr.bottom / 2) y = g_editAnchor.y + S(8);
    if (x + w > cr.right - S(6)) x = cr.right - S(6) - w; if (x < S(6)) x = S(6);
    if (y < TopBarH() + S(4)) y = TopBarH() + S(4);
    if (y + h > cr.bottom - S(4)) y = cr.bottom - S(4) - h;
    g_editRect = {x, y, x + w, y + h};
    Color accent = LySwatch(ly);
    SolidBrush eb(Color(248, 22, 24, 28)); g.FillRectangle(&eb, (REAL)x, (REAL)y, (REAL)w, (REAL)h);
    Pen ep(Color(255, accent.GetR(), accent.GetG(), accent.GetB()), 1.6f); g.DrawRectangle(&ep, (REAL)x + 0.5f, (REAL)y + 0.5f, (REAL)w - 1, (REAL)h - 1);
    // title
    DrawSwatch(g, (float)x + S(12), (float)y + S(12), 18 * g_dpi, 14 * g_dpi, accent);
    Text(g, std::wstring(L"Customize Layer: ") + LYNAME[ly], (float)x + S(38), (float)y + S(9), 11.5f, C_TEXT, true, false);
    RECT cb{x + w - S(28), y + S(8), x + w - S(8), y + S(28)};
    UiBtn xb{0, L"\u2715", L"Close", C_BTNTEXT, false, 2}; DrawMmqButton(g, cb, xb, 9.f);
    g_edHits.push_back({cb, ED_CLOSE});
    int cy = y + S(38);
    // color
    Text(g, L"Color", (float)x + S(12), (float)cy, 10.f, C_DIM, true, false);
    cy += S(18);
    int sw = S(22), gap = S(5), sx = x + S(12);
    {   // default swatch
        RECT r{sx, cy, sx + S(58), cy + sw};
        UiBtn b{0, L"Default", L"Use the built-in color", accent, !g_ly[ly].hasCol, 0}; DrawMmqButton(g, r, b, 9.f);
        g_edHits.push_back({r, ED_DEFAULT});
        sx += S(58) + gap;
    }
    for (int i = 0; i < LYPAL_N; i++) {
        RECT r{sx, cy, sx + sw, cy + sw};
        bool sel = g_ly[ly].hasCol && g_ly[ly].col.GetR() == LYPAL[i].GetR() && g_ly[ly].col.GetG() == LYPAL[i].GetG() && g_ly[ly].col.GetB() == LYPAL[i].GetB();
        SolidBrush swb(LYPAL[i]); g.FillRectangle(&swb, (REAL)r.left, (REAL)r.top, (REAL)sw, (REAL)sw); Pen swp(sel ? Color(255, 255, 255, 255) : Color(255, 8, 8, 10), sel ? 2.f : 1.f); g.DrawRectangle(&swp, (REAL)r.left + 0.5f, (REAL)r.top + 0.5f, (REAL)sw - 1, (REAL)sw - 1);
        if (sel) { Pen p(Color(255, 255, 255, 255), 2.f); g.DrawRectangle(&p, (REAL)r.left - 1.5f, (REAL)r.top - 1.5f, (REAL)sw + 3, (REAL)sw + 3); }
        g_edHits.push_back({r, ED_SWATCH0 + i});
        sx += sw + gap;
        if (false && sx + sw > x + w - S(10)) { sx = x + S(12); cy += sw + gap; }
    }
    cy += sw + S(8);
    // hex
    Text(g, L"Hex", (float)x + S(12), (float)cy + S(3), 10.f, C_DIM, true, false);
    RECT hx{x + S(44), cy, x + S(130), cy + S(22)};
    FillRound(g, RectF((REAL)hx.left, (REAL)hx.top, (REAL)(hx.right - hx.left), (REAL)(hx.bottom - hx.top)), 4 * g_dpi, Color(255, 10, 11, 14), g_hexFocus ? C_GOLD : Color(255, 70, 74, 84));
    Text(g, L"#" + g_hexBuf + (g_hexFocus ? L"|" : L""), (float)hx.left + S(6), (float)hx.top + S(3), 10.f, C_TEXT, false, false);
    g_edHits.push_back({hx, ED_HEX});
    Text(g, L"Type a hex color, Enter to apply", (float)hx.right + S(8), (float)cy + S(4), 9.f, C_DIM, false, false);
    cy += S(32);
    const int sp[6] = {25, 35, 50, 75, 100, 150};
    auto sliderRow = [&](const wchar_t* name, int val, int lo, int hi, int sliderId, int presetBase, RECT& track, const int* presets, int npre) {
        Text(g, name, (float)x + S(12), (float)cy, 10.f, C_DIM, true, false);
        Text(g, Fmt(L"%d%%", val), (float)x + S(62), (float)cy, 10.f, accent.GetR() + accent.GetG() + accent.GetB() < 200 ? C_TEXT : Lighten(accent, 10), true, false);
        int tx0 = x + S(112), tx1 = x + w - S(14);
        track = {tx0, cy - S(4), tx1, cy + S(18)};
        DrawSlider(g, {tx0, cy, tx1, cy + S(14)}, val, lo, hi, accent);
        g_edHits.push_back({track, sliderId});
        cy += S(22);
        int px = x + S(112);
        for (int i = 0; i < npre; i++) {
            std::wstring lab = Fmt(L"%d%%", presets[i]);
            Font* f = MkFont(9.f, true); int pw = (int)Measure(g, lab, f).Width + S(14); delete f;
            RECT r{px, cy, px + pw, cy + S(18)};
            UiBtn b{0, lab, L"", accent, val == presets[i], 0}; DrawMmqButton(g, r, b, 9.f);
            g_edHits.push_back({r, presetBase + i});
            px += pw + S(5);
        }
        cy += S(26);
    };
    sliderRow(L"Size", g_ly[ly].size, LY_SIZE_MIN, LY_SIZE_MAX, ED_SIZE_SL, ED_SIZEP0, g_sizeTrack, sp, 6);
    static const int opPreset[4] = {15, 50, 100, 200};
    sliderRow(L"Opacity", g_ly[ly].opacity, LY_OP_MIN, LY_OP_MAX, ED_OP_SL, ED_OPP0, g_opTrack, opPreset, 4);
    if (ly == LY_SECONDARY) {
        Text(g, L"Mode", (float)x + S(12), (float)cy + S(2), 10.f, C_DIM, true, false);
        int px = x + S(112);
        const wchar_t* nm[3] = {L"Auto", L"On", L"Off"};
        for (int i = 0; i < 3; i++) {
            Font* f = MkFont(9.f, true); int pw = (int)Measure(g, nm[i], f).Width + S(18); delete f;
            RECT r{px, cy, px + pw, cy + S(20)};
            UiBtn b{0, nm[i], L"Secondary regions: Auto shows them when zoomed in", accent, g_set.secondaryRegions == i, 0}; DrawMmqButton(g, r, b, 9.f);
            g_edHits.push_back({r, ED_SEC_AUTO + i});
            px += pw + S(5);
        }
        cy += S(28);
    }
    // footer
    RECT rb{x + S(12), y + h - S(32), x + S(132), y + h - S(10)};
    UiBtn rbb{0, L"Reset to Default", L"Restore this layer's default color, size and opacity", C_BTNTEXT, false, 0}; DrawMmqButton(g, rb, rbb, 9.5f);
    g_edHits.push_back({rb, ED_RESET});
    Text(g, L"Changes show on the map instantly", (float)x + S(142), (float)y + h - S(28), 9.f, C_DIM, false, false);
}

static void ApplySliderAt(int which, int px) {
    RECT t = which == 1 ? g_sizeTrack : g_opTrack;
    double f = (double)(px - t.left) / std::max(1L, t.right - t.left); f = std::clamp(f, 0.0, 1.0);
    int ly = g_editLayer; if (ly < 0) return;
    if (which == 1) g_ly[ly].size = (int)lround(LY_SIZE_MIN + f * (LY_SIZE_MAX - LY_SIZE_MIN));
    else g_ly[ly].opacity = (int)lround(LY_OP_MIN + f * (LY_OP_MAX - LY_OP_MIN));
}
static bool HandleEditorClick(POINT p) {
    if (g_editLayer < 0) return false;
    int ly = g_editLayer;
    for (auto& e : g_edHits) if (PtInRect(&e.r, p)) {
        int id = e.id;
        if (id >= ED_SWATCH0 && id < ED_SWATCH0 + LYPAL_N) { g_ly[ly].hasCol = true; g_ly[ly].col = LYPAL[id - ED_SWATCH0]; g_hexBuf = LyHex(g_ly[ly].col).substr(1); }
        else if (id == ED_DEFAULT) { g_ly[ly].hasCol = false; g_hexBuf = LyHex(LYDEF[ly]).substr(1); }
        else if (id == ED_HEX) { g_hexFocus = true; }
        else if (id == ED_SIZE_SL) { g_edDrag = 1; ApplySliderAt(1, p.x); }
        else if (id == ED_OP_SL) { g_edDrag = 2; ApplySliderAt(2, p.x); }
        else if (id >= ED_SIZEP0 && id < ED_SIZEP0 + 6) { const int sp[6] = {25, 35, 50, 75, 100, 150}; g_ly[ly].size = sp[id - ED_SIZEP0]; }
        else if (id >= ED_OPP0 && id < ED_OPP0 + 4) { const int sp[4] = {15, 50, 100, 200}; g_ly[ly].opacity = sp[id - ED_OPP0]; }
        else if (id >= ED_SEC_AUTO && id <= ED_SEC_OFF) { g_set.secondaryRegions = id - ED_SEC_AUTO; }
        else if (id == ED_RESET) { ResetLayerStyle(ly); g_hexBuf = LyHex(LYDEF[ly]).substr(1); }
        else if (id == ED_CLOSE) { CloseLayerEditor(); }
        if (id != ED_HEX) g_hexFocus = false;
        SaveSettings();
        return true;
    }
    if (PtInRect(&g_editRect, p)) return true;
    return false;
}
static bool HandlePanelRow(int id) {
    if (id == PR_CLOSE) { g_showLayers = false; return true; }
    if (id >= PR_TOGGLE && id < PR_TOGGLE + LY_COUNT) { int ly = id - PR_TOGGLE; SetLayerOn(ly, !LayerOn(ly)); SaveSettings(); return true; }
    if (id >= PR_EDIT && id < PR_EDIT + LY_COUNT) { int ly = id - PR_EDIT; RECT pr{}; for (auto& r : g_panelRows) if (r.id == id) { pr = r.r; break; } OpenLayerEditor(ly, {(g_layersRect.right + S(6) + S(165)), pr.bottom}); 
        // anchor to the right of the panel if it fits, otherwise above the row
        return true; }
    if (id == PR_ANIMAL) { g_set.spawnAnimal = !g_set.spawnAnimal; SaveSettings(); return true; }
    if (id == PR_PLANT) { g_set.spawnPlant = !g_set.spawnPlant; SaveSettings(); return true; }
    if (id == PR_MINERAL) { g_set.spawnMineral = !g_set.spawnMineral; SaveSettings(); return true; }
    if (id == PR_GRID) { g_set.showGrid = !g_set.showGrid; SaveSettings(); return true; }
    if (id == PR_PTRAILS) { g_set.peerTrails = !g_set.peerTrails; SaveSettings(); return true; }
    if (id == PR_RESETALL) { ResetAllLayerStyles(); SaveSettings(); SetStatus(L"All layer colors, sizes and opacity reset to defaults."); return true; }
    return false;
}

static const wchar_t* GOALS[] = {L"Find drinking water", L"Eat (hunt or forage)", L"Reach a sanctuary (young dinos)", L"Check the migration zone", L"Meet up with my pack", L"Find a safe nesting spot"};
static const int NGOALS = 6;
static void DrawQuestsPanel(Graphics& g, RECT cr) {
    if (!g_showQuests || g_miniMode) return;
    int w = std::min<int>(S(440), cr.right - S(20)), rh = S(24);
    int h = S(150) + rh * NGOALS;
    int x = cr.right - w - S(10), y = TopBarH() + S(8);
    for (auto& b : g_btns) if (b.id == B_QUESTS && b.r.top > cr.bottom / 2) { x = b.r.left; y = b.r.top - h - S(4); }
    if (x + w > cr.right - S(4)) x = cr.right - S(4) - w; if (x < S(4)) x = S(4);
    if (y < TopBarH()) y = TopBarH();
    if (h > cr.bottom - y - BottomBarH() - StatusH() - S(6)) h = cr.bottom - y - BottomBarH() - StatusH() - S(6);
    g_questsRect = {x, y, x + w, y + h};
    PanelBox(g, g_questsRect);
    SolidBrush hb(Color(255, 24, 40, 30)); g.FillRectangle(&hb, (REAL)x + 1, (REAL)y + 1, (REAL)w - 2, (REAL)S(28));
    Text(g, L"Quests & Survival Goals", (float)x + S(10), (float)y + S(6), 12.f, Color(255, 120, 230, 160), true, false);
    RECT cb{x + w - S(26), y + S(5), x + w - S(6), y + S(24)};
    UiBtn xb{B_QUESTS, L"\u2715", L"Close", C_BTNTEXT, false, 2}; DrawMmqButton(g, cb, xb, 9.f);
    g_panelRows.push_back({cb, IDM_QUESTS, L"", -1, C_BTNTEXT, false});
    float ty = (float)y + S(34);
    Text(g, L"Placeholder tab - coming soon", (float)x + S(10), ty, 10.5f, C_ACCENT, true, false); ty += S(18);
    Font* f = MkFont(9.5f); SolidBrush tb(C_DIM);
    g.DrawString(L"Future versions can track Isle objectives here: growth goals, mutations,\r\nand diet (nutrient) goals. For now, use this simple survival checklist.\r\nIt is saved on this PC only and is not shared with your pack.", -1, f, RectF((REAL)x + S(10), ty, (REAL)w - S(20), (REAL)S(60)), nullptr, &tb);
    delete f; ty += S(56);
    for (int i = 0; i < NGOALS; i++) {
        RECT rr{x + S(8), (int)ty, x + w - S(8), (int)ty + rh};
        bool on = i < (int)g_set.goals.size() && g_set.goals[i] == L'1';
        DrawCheck(g, (float)rr.left + S(4), ty + (rh - S(12)) / 2.f, on, Color(255, 120, 230, 120));
        Text(g, GOALS[i], (float)rr.left + S(24), ty + S(3), 10.5f, on ? C_DIM : C_TEXT, false, false);
        if (on) { Font* ff = MkFont(10.5f); RectF m = Measure(g, GOALS[i], ff); delete ff; Pen sp(C_DIM, 1.f); g.DrawLine(&sp, (REAL)rr.left + S(24), ty + rh / 2.f, (REAL)rr.left + S(24) + m.Width - 4, ty + rh / 2.f); }
        g_panelRows.push_back({rr, 900 + i, GOALS[i], on, C_TEXT, false});
        ty += rh;
    }
}

static void Paint(HWND h) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(h, &ps);
    RECT cr; GetClientRect(h, &cr);
    Bitmap back(cr.right, cr.bottom, PixelFormat32bppPARGB); Graphics g(&back);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
    SolidBrush bg(Color(240, 14, 16, 18)); g.FillRectangle(&bg, 0, 0, cr.right, cr.bottom);
    RECT m = MapRect();
    Region oldClip; g.GetClip(&oldClip); g.SetClip(Rect(m.left, m.top, m.right - m.left, m.bottom - m.top));
    ULONGLONG now = GetTickCount64();
    int effStyle = EffectiveStyle();
    auto drawNorm = [&](Bitmap* b, double nx0, double ny0, double nx1, double ny1) {
        double x0, y0, x1, y1; NormToScreen(nx0, ny0, x0, y0); NormToScreen(nx1, ny1, x1, y1);
        g.DrawImage(b, RectF((REAL)x0, (REAL)y0, (REAL)(x1 - x0), (REAL)(y1 - y0)));
    };
    auto drawWater = [&](Bitmap* b, double nx0, double ny0, double nx1, double ny1) {
        double x0, y0, x1, y1; NormToScreen(nx0, ny0, x0, y0); NormToScreen(nx1, ny1, x1, y1);
        float a = std::min(1.0f, g_ly[LY_WATER].opacity / 100.f);
        if (a >= 0.999f && !g_ly[LY_WATER].hasCol) { g.DrawImage(b, RectF((REAL)x0, (REAL)y0, (REAL)(x1 - x0), (REAL)(y1 - y0))); return; }
        ColorMatrix cm{}; cm.m[0][0] = cm.m[1][1] = cm.m[2][2] = 1; cm.m[3][3] = a; cm.m[4][4] = 1;
        if (g_ly[LY_WATER].hasCol) { cm.m[0][0] = g_ly[LY_WATER].col.GetR() / 90.f; cm.m[1][1] = g_ly[LY_WATER].col.GetG() / 175.f; cm.m[2][2] = g_ly[LY_WATER].col.GetB() / 255.f;
            cm.m[0][0] = std::min(cm.m[0][0], 2.2f); cm.m[1][1] = std::min(cm.m[1][1], 2.2f); cm.m[2][2] = std::min(cm.m[2][2], 2.2f); }
        ImageAttributes ia; ia.SetColorMatrix(&cm);
        g.DrawImage(b, RectF((REAL)x0, (REAL)y0, (REAL)(x1 - x0), (REAL)(y1 - y0)), 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
    };
    if (effStyle == -1) drawNorm(g_map, 0, 0, 1, 1);
    else if (effStyle == 0) {
        drawNorm(g_map, 0, 0, 1, 1);
        if (g_water && g_set.showWater) drawWater(g_water, 0, 0, 1, 1);
    } else if (effStyle > 0) {
        // IsleMaps frame -> Vulnona-normalized coordinates (per-style calibration, no drift for markers/pins/POIs)
        double nx0, ny0, nx1, ny1;
        g_cal.WorldToNorm(ISLE_MIN_X, ISLE_MIN_Y, nx0, ny0);
        g_cal.WorldToNorm(ISLE_MAX_X, ISLE_MAX_Y, nx1, ny1);
        drawNorm(effStyle == 1 ? g_isleLight : g_isleDark, nx0, ny0, nx1, ny1);
        if (g_set.showWater) {
            if (g_isleWater) drawWater(g_isleWater, nx0, ny0, nx1, ny1);
            else if (g_water) drawWater(g_water, 0, 0, 1, 1);   // Vulnona water overlay is already in Vulnona-normalized space
        }
    } else DrawFallbackMap(g, m);
    if (g_set.showGrid) DrawGrid(g, m);
    DrawZones(g);
    DrawSpawns(g);
    DrawPois(g);
    // trails
    auto drawTrail = [&](const std::vector<std::pair<double, double>>& pts, Color c, float widthK = 1.0f) { if (pts.size() < 2) return; std::vector<PointF> sp; for (auto& p : pts) { double sx, sy; WorldToScreen(p.first, p.second, sx, sy); sp.push_back(PointF((REAL)sx, (REAL)sy)); } Pen pen(c, 2.0f * g_dpi * widthK); pen.SetLineJoin(LineJoinRound); g.DrawLines(&pen, sp.data(), (INT)sp.size()); };
    if (g_set.trail && g_trail.size() > 1) { std::vector<std::pair<double, double>> t; for (auto& p : g_trail) t.emplace_back(p.x, p.y); { Color tc = LyColor(LY_TRAIL, Color(255, 80, 210, 190)); drawTrail(t, Color(LyA(LY_TRAIL, 220), tc.GetR(), tc.GetG(), tc.GetB()), 2.0f * LyK(LY_TRAIL)); } }
    // packmates
    if (g_set.showPack && g_set.peerTrails) for (auto& kv : g_peers) { Color pc = LyColor(LY_PACK, PEERCOL[kv.second.col % 8]); drawTrail(kv.second.trail, Color(LyA(LY_PACK, 120), pc.GetR(), pc.GetG(), pc.GetB()), LyK(LY_PACK)); }
    for (auto& kv : g_peers) {
        if (!g_set.showPack) break;
        Peer& p = kv.second; if (!p.hasPos) continue;
        double sx, sy; WorldToScreen(p.x, p.y, sx, sy); Color c = LyColor(LY_PACK, PEERCOL[p.col % 8]);
        ULONGLONG age = now - p.posSeen; BYTE alpha = LyA(LY_PACK, age > 300000 ? 70 : age > 120000 ? 140 : 255);
        Color cc(alpha, c.GetR(), c.GetG(), c.GetB());
        float mk = std::max(FM() * LyK(LY_PACK), 0.9f * g_dpi); float r = 8 * mk;
        SolidBrush halo(Color((BYTE)(alpha * 0.55f), 255, 255, 255)); g.FillEllipse(&halo, (REAL)sx - r - 3.5f * g_dpi, (REAL)sy - r - 3.5f * g_dpi, 2 * r + 7 * g_dpi, 2 * r + 7 * g_dpi);
        SolidBrush b(cc); Pen o(Color(alpha, 0, 0, 0), 2.4f * g_dpi); g.FillEllipse(&b, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r); g.DrawEllipse(&o, (REAL)sx - r, (REAL)sy - r, 2 * r, 2 * r);
        if (p.heading >= 0) { double a = BearingToScreenAngle(p.heading); DrawArrow(g, sx + cos(a) * r * 1.2, sy + sin(a) * r * 1.2, a, 9 * mk, cc); }
        bool tgt = g_targetType == 2 && g_targetId == p.id;
        if (tgt) { Pen tp(Color(255, 255, 255, 255), 2.0f); tp.SetDashStyle(DashStyleDash); g.DrawEllipse(&tp, (REAL)sx - r - 5, (REAL)sy - r - 5, 2 * r + 10, 2 * r + 10); }
        std::wstring lab = p.name; std::wstring tag; if (!p.dino.empty() || !p.stage.empty()) tag = p.dino + (p.dino.empty() || p.stage.empty() ? L"" : L" \u00B7 ") + p.stage;
        if (!tag.empty()) lab += L" [" + tag + L"]";
        if (g_hasPos) { double d = DistanceM(g_px, g_py, p.x, p.y), br = BearingDeg(g_px, g_py, p.x, p.y); lab += L"  " + FmtDist(d) + L" " + CompassPoint(br); }
        if (age > 60000) lab += L"  (" + FmtAge(age) + L")";
        { float fs = std::max(11.f, 10.5f * std::clamp(mk / g_dpi, 0.75f, 1.8f)); DrawPillLabel(g, lab, (float)sx + r + 5, (float)sy - fs * g_dpi * 0.8f, fs, Color(alpha, c.GetR(), c.GetG(), c.GetB()), Color((BYTE)(alpha * 0.8f), c.GetR(), c.GetG(), c.GetB())); }
    }
    // pins
    if (g_set.showPins) for (auto& p : g_pins) { double sx, sy; WorldToScreen(p.x, p.y, sx, sy); DrawPinShape(g, p, sx, sy, g_targetType == 1 && g_targetId == p.id); }
    // target line
    double tx, ty; std::wstring tn;
    if (g_hasPos && TargetPos(tx, ty, tn)) { double ax, ay, bx, by; WorldToScreen(g_px, g_py, ax, ay); WorldToScreen(tx, ty, bx, by); Pen lp(Color(220, 255, 200, 90), 2.0f); lp.SetDashStyle(DashStyleDash); g.DrawLine(&lp, (REAL)ax, (REAL)ay, (REAL)bx, (REAL)by); }
    // player
    if (g_hasPos) {
        double sx, sy; WorldToScreen(g_px, g_py, sx, sy);
        if (g_set.compass && !g_miniMode) DrawCompassRing(g, sx, sy);
        ULONGLONG age = now - g_posTime;
        bool stale = age > 180000;
        float pk = std::max(FP() * LyK(LY_PLAYER), 0.9f * g_dpi); float r = 11 * pk;
        double a = BearingToScreenAngle(g_heading >= 0 ? g_heading : 0);
        DrawPlayerChevron(g, sx, sy, a, r, stale);
        std::wstring nm = g_set.name + (g_demo ? L" (demo)" : L"");
        float fs = 11.5f * std::clamp(pk / g_dpi, 0.85f, 1.8f);
        DrawPillLabel(g, nm, (float)sx + r + 5 * g_dpi, (float)sy + r * 0.35f, fs, stale ? Color(255, 210, 210, 210) : Color(255, 255, 236, 120), Color(230, 255, 196, 40));
    }
    // north indicator
    if (!g_miniMode || !g_set.miniControls) { double a = BearingToScreenAngle(0); float cx = (float)m.left + 26 * g_dpi, cy = (float)m.top + 30 * g_dpi; Pen rp(Color(180, 232, 168, 64), 1.2f); g.DrawEllipse(&rp, cx - 16 * g_dpi, cy - 16 * g_dpi, 32 * g_dpi, 32 * g_dpi);
      DrawArrow(g, cx, cy, a, 13 * g_dpi, Color(255, 255, 90, 90)); TextC(g, L"N", RectF(cx + (REAL)cos(a) * 24 * g_dpi - 8, cy + (REAL)sin(a) * 24 * g_dpi - 8, 16, 16), 9.f, Color(255, 255, 120, 120), true); }
    if (!g_map) {
        std::wstring msg = L"Built-in stylized map (works offline). Click \"Get map\" to download the Gateway basemap from VulnonaMAP for personal use.";
        Text(g, msg, (float)m.left + 50 * g_dpi, (float)m.top + 8, 9.5f, C_DIM);
    }
    g.SetClip(&oldClip);
    g_btns.clear();
    if (!g_miniMode && g_set.roster) DrawRoster(g, m);
    DrawRightStrip(g, m);
    DrawMiniControls(g, m);
    DrawTopBar(g, cr);
    DrawStatus(g, cr);
    DrawBottomBar(g, cr);
    if (g_set.clickThrough) { Text(g, L"CLICK-THROUGH", (float)cr.right / 2 - 40, (float)TopBarH() + 4, 9.f, Color(200, 255, 120, 120), true); }
    if (g_demo && !g_miniMode) Text(g, L"DEMO MODE", (float)m.left + 50 * g_dpi, (float)m.bottom - 22 * g_dpi, 11.f, Color(230, 255, 170, 40), true);
    DrawLayersPanel(g, cr);
    DrawLayerEditor(g, cr);
    if (g_dumpLayout && !g_miniMode && h == g_hwnd) {
        FILE* lf = _wfopen((g_dataDir + L"\\layout_dump.txt").c_str(), L"w, ccs=UTF-8");
        if (lf) { fwprintf(lf, L"client %ld %ld top %d bottom %d status %d\n", cr.right, cr.bottom, TopBarH(), BottomBarH(), StatusH());
            for (auto& b : g_btns) fwprintf(lf, L"btn %d %ld %ld %ld %ld %ls\n", b.id, b.r.left, b.r.top, b.r.right, b.r.bottom, b.label.c_str());
            if (g_showLayers) fwprintf(lf, L"panel %ld %ld %ld %ld\n", g_layersRect.left, g_layersRect.top, g_layersRect.right, g_layersRect.bottom);
            if (g_editLayer >= 0) fwprintf(lf, L"editor %ld %ld %ld %ld\n", g_editRect.left, g_editRect.top, g_editRect.right, g_editRect.bottom);
            fclose(lf); }
    }
    DrawQuestsPanel(g, cr);
    DrawHelp(g, cr);
    if (!g_hoverTip.empty()) {
        Font* f = MkFont(9.5f); RectF b = Measure(g, g_hoverTip, f); delete f;
        float x = std::max<float>(2, std::min<float>((float)g_hoverPt.x + 12, cr.right - b.Width - 12)), y = (float)g_hoverPt.y + 18;
        if (y + b.Height + 6 > cr.bottom) y = (float)g_hoverPt.y - b.Height - 8;
        FillRound(g, RectF(x, y, b.Width + 10, b.Height + 4), 4, Color(240, 40, 48, 60), Color(255, 90, 100, 120));
        Text(g, g_hoverTip, x + 5, y + 2, 9.5f, C_TEXT, false, false);
    }
    // border
    Pen bp(Color(255, 70, 82, 100), 1.f); g.DrawRectangle(&bp, 0, 0, cr.right - 1, cr.bottom - 1);
    Graphics gs(hdc); gs.DrawImage(&back, 0, 0);
    EndPaint(h, &ps);
}

// ---------------------------------------------------------------- tray icon (lets you unlock click-through / exit even when locked)
static NOTIFYICONDATAW g_nid{};
static void TrayAdd() { g_nid = {}; g_nid.cbSize = sizeof g_nid; g_nid.hWnd = g_hwnd; g_nid.uID = 1; g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; g_nid.uCallbackMessage = WM_APP + 10;
    g_nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1)); wcscpy(g_nid.szTip, L"MMQ: The Isle Edition"); Shell_NotifyIconW(NIM_ADD, &g_nid); }
static void TrayRemove() { Shell_NotifyIconW(NIM_DELETE, &g_nid); }

static void ToggleClickThrough() { g_set.clickThrough = !g_set.clickThrough; ApplyClickThrough(); SaveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE); }
static void PingMySpot() { if (!g_hasPos) { SetStatus(L"No position yet to ping."); return; } SendPing(g_px, g_py, L"Rally here"); }


// ---------------------------------------------------------------- v1.1 Mini-Map mode, full screen, marker menus
static RECT g_fsPrevRect{}; static bool g_fsPrevMini = false;
static void VirtualDesktop(int& vx, int& vy, int& vw, int& vh) { vx = GetSystemMetrics(SM_XVIRTUALSCREEN); vy = GetSystemMetrics(SM_YVIRTUALSCREEN); vw = GetSystemMetrics(SM_CXVIRTUALSCREEN); vh = GetSystemMetrics(SM_CYVIRTUALSCREEN); }
static void PlaceWindow(const ViewState& v, int minW, int minH) {
    int vx, vy, vw, vh; VirtualDesktop(vx, vy, vw, vh);
    ViewState c = ClampViewRect(v, minW, minH, vx, vy, vw, vh);
    SetWindowPos(g_hwnd, nullptr, c.x, c.y, c.w, c.h, SWP_NOZORDER | SWP_NOACTIVATE);
}
static void SaveWindowRectTo(bool mini) {
    if (!g_hwnd || IsIconic(g_hwnd) || g_fullscreen) return;
    RECT r; GetWindowRect(g_hwnd, &r);
    if (mini) { g_set.miniX = r.left; g_set.miniY = r.top; g_set.miniW = r.right - r.left; g_set.miniH = r.bottom - r.top; }
    else { g_set.winX = r.left; g_set.winY = r.top; g_set.winW = r.right - r.left; g_set.winH = r.bottom - r.top; }
}

// ---------------------------------------------------------------- v1.2 separate floating Mini-Map window (like Tarkov MMQ's mini HUD)
static std::vector<Btn> g_miniBtns;
static std::wstring g_miniHover; static POINT g_miniHoverPt{};
static int g_miniResizeHit = 0; static POINT g_miniResizeStart{}; static RECT g_miniResizeRect{};
static bool g_miniDragging = false, g_miniDragMoved = false; static POINT g_miniDragStart{}; static double g_miniDragCx = 0, g_miniDragCy = 0;

// Temporarily makes the shared view/layout globals describe the floating Mini-Map, then puts the main view back.
struct MiniScope {
    double s, cx, cy; bool mini; HWND draw; std::vector<Btn> btns; std::wstring tip; POINT tp;
    MiniScope() {
        s = g_scale; cx = g_cx; cy = g_cy; mini = g_miniMode; draw = g_drawHwnd; btns = g_btns; tip = g_hoverTip; tp = g_hoverPt;
        g_miniMode = true; g_drawHwnd = g_miniHwnd;
        g_scale = g_set.miniScale; g_cx = g_set.miniCx; g_cy = g_set.miniCy;
        if (g_scale <= 0) { g_scale = FitScale() * 3.0; g_cx = 0.5; g_cy = 0.5; }
        if (g_set.miniFollow && g_hasPos) g_cal.WorldToNorm(g_px, g_py, g_cx, g_cy);
        g_btns = g_miniBtns; g_hoverTip = g_miniHover; g_hoverPt = g_miniHoverPt;
    }
    ~MiniScope() {
        g_set.miniScale = g_scale; g_set.miniCx = g_cx; g_set.miniCy = g_cy;
        g_miniBtns = g_btns; g_miniHover = g_hoverTip; g_miniHoverPt = g_hoverPt;
        g_scale = s; g_cx = cx; g_cy = cy; g_miniMode = mini; g_drawHwnd = draw; g_btns = btns; g_hoverTip = tip; g_hoverPt = tp;
    }
};
static void RedrawMini() { if (g_miniHwnd && IsWindowVisible(g_miniHwnd)) InvalidateRect(g_miniHwnd, nullptr, FALSE); }
static void ApplyMiniOpacity() { if (g_miniHwnd) SetLayeredWindowAttributes(g_miniHwnd, 0, (BYTE)(g_set.miniOpacity * 255 / 100), LWA_ALPHA); }
static void ApplyMiniStyles() {
    if (!g_miniHwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE);
    if (g_set.miniClickThrough) ex |= WS_EX_TRANSPARENT; else ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE, ex);
    SetWindowPos(g_miniHwnd, g_set.miniTopmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    RedrawMini();
}
static void SaveMiniRect() {
    if (!g_miniHwnd || !IsWindowVisible(g_miniHwnd) || IsIconic(g_miniHwnd)) return;
    RECT r; GetWindowRect(g_miniHwnd, &r);
    g_set.miniX = r.left; g_set.miniY = r.top; g_set.miniW = r.right - r.left; g_set.miniH = r.bottom - r.top;
}
static void MiniFollowPlayer() { RedrawMini(); }   // the mini view re-centres on you every time it paints while "follows me" is on

// Keeps the whole Mini-Map on a real monitor, so every edge and corner can be grabbed to resize it.
static ViewState ClampToMonitor(ViewState v, int minW, int minH) {
    RECT rc{v.x, v.y, v.x + v.w, v.y + v.h};
    MONITORINFO mi{sizeof mi}; GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork; int mw = wa.right - wa.left, mh = wa.bottom - wa.top;
    if (v.w < minW) v.w = minW; if (v.h < minH) v.h = minH;
    if (v.w > mw) v.w = mw; if (v.h > mh) v.h = mh;
    if (v.x < wa.left) v.x = wa.left; if (v.y < wa.top) v.y = wa.top;
    if (v.x + v.w > wa.right) v.x = wa.right - v.w; if (v.y + v.h > wa.bottom) v.y = wa.bottom - v.h;
    return v;
}
static LRESULT CALLBACK MiniProc(HWND h, UINT msg, WPARAM w, LPARAM l);
static void ShowMiniMenu(int x, int y);
static bool HandleNumpad(WPARAM key);
static void EnsureMiniWnd() {
    if (g_miniHwnd) return;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{sizeof wc}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = MiniProc; wc.hInstance = hi; wc.lpszClassName = L"MMQIsleMini"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon; RegisterClassExW(&wc);
    g_miniHwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | (g_set.miniTopmost ? WS_EX_TOPMOST : 0), L"MMQIsleMini", L"MMQ: The Isle Edition - Mini-Map", WS_POPUP | WS_CLIPCHILDREN,
        0, 0, g_set.miniW, g_set.miniH, nullptr, nullptr, hi, nullptr);
    ApplyMiniOpacity(); ApplyMiniStyles();
}
static void SetMiniMode(bool on) {
    if (!g_hwnd) return;
    if (on) {
        EnsureMiniWnd();
        ViewState v; v.w = g_set.miniW > 0 ? g_set.miniW : 360; v.h = g_set.miniH > 0 ? g_set.miniH : 360;
        if (g_set.miniX == CW_USEDEFAULT) {
            MONITORINFO mi{sizeof mi}; GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
            v.x = mi.rcWork.right - v.w - S(24); v.y = mi.rcWork.bottom - v.h - S(24);
        } else { v.x = g_set.miniX; v.y = g_set.miniY; }
        v = ClampToMonitor(v, S(200), S(180));
        SetWindowPos(g_miniHwnd, g_set.miniTopmost ? HWND_TOPMOST : HWND_NOTOPMOST, v.x, v.y, v.w, v.h, SWP_NOACTIVATE);
        ShowWindow(g_miniHwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(g_miniHwnd, nullptr, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        g_miniOpen = true; g_set.miniMode = true;
        SetStatus(L"Floating Mini-Map opened. Drag its edges or corners to resize it, the wheel zooms, drag its title bar to move it. Mini or Num0 closes it.", 6000);
    } else {
        if (g_miniHwnd) { SaveMiniRect(); ShowWindow(g_miniHwnd, SW_HIDE); SetWindowPos(g_miniHwnd, nullptr, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
        g_miniOpen = false; g_set.miniMode = false;
    }
    SaveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE); RedrawMini();
}
static void MiniZoomButton(double f) { RECT m = MapRect(); ZoomAt(f, (m.left + m.right) / 2, (m.top + m.bottom) / 2); }

static LRESULT CALLBACK MiniProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_NCHITTEST: {
        if (g_set.miniClickThrough) return HTTRANSPARENT;
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); RECT cr; GetClientRect(h, &cr);
        for (auto& bt : g_miniBtns) if (PtInRect(&bt.r, p)) return HTCLIENT;   // buttons win over the resize border
        int b = std::max(8, S(10)); bool L = p.x < b, R = p.x >= cr.right - b, T = p.y < b, B = p.y >= cr.bottom - b;
        if (T && L) return HTTOPLEFT; if (T && R) return HTTOPRIGHT; if (B && L) return HTBOTTOMLEFT; if (B && R) return HTBOTTOMRIGHT;
        if (L) return HTLEFT; if (R) return HTRIGHT; if (T) return HTTOP; if (B) return HTBOTTOM;
        if (p.y < (int)lround(22 * g_dpiEarly)) { for (auto& bt : g_miniBtns) if (PtInRect(&bt.r, p)) return HTCLIENT; return HTCAPTION; }
        return HTCLIENT; }
    case WM_NCLBUTTONDOWN: {   // edge/corner reported by WM_NCHITTEST: resize by tracking the mouse ourselves
        int hit = (int)w;
        if (hit >= HTLEFT && hit <= HTBOTTOMRIGHT) {
            g_miniResizeHit = hit; GetCursorPos(&g_miniResizeStart); GetWindowRect(h, &g_miniResizeRect); SetCapture(h); SetTimer(h, 77, 30, nullptr);
            return 0; }
        break; }
    case WM_SETCURSOR: {
        LRESULT hit = LOWORD(l);
        LPCWSTR cur = nullptr;
        if (hit == HTLEFT || hit == HTRIGHT) cur = IDC_SIZEWE; else if (hit == HTTOP || hit == HTBOTTOM) cur = IDC_SIZENS;
        else if (hit == HTTOPLEFT || hit == HTBOTTOMRIGHT) cur = IDC_SIZENWSE; else if (hit == HTTOPRIGHT || hit == HTBOTTOMLEFT) cur = IDC_SIZENESW;
        if (cur) { SetCursor(LoadCursorW(nullptr, cur)); return TRUE; }
        break; }
    case WM_GETMINMAXINFO: { MINMAXINFO* mm = (MINMAXINFO*)l; mm->ptMinTrackSize = {S(200), S(180)}; return 0; }
    case WM_SIZING: case WM_SIZE: case WM_MOVE: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_TIMER:
        if (w == 77 && g_miniResizeHit && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            g_miniResizeHit = 0; KillTimer(h, 77); if (GetCapture() == h) ReleaseCapture(); SaveMiniRect(); SaveSettings(); }
        return 0;
    case WM_EXITSIZEMOVE: SaveMiniRect(); SaveSettings(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { MiniScope sc; Paint(h); return 0; }
    case WM_LBUTTONDOWN: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        MiniScope sc;
        for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) {
            switch (bt.id) {
            case B_CLOSE: case B_MINI: case B_MC_FULL: SetMiniMode(false); break;
            case B_MC_ZIN: MiniZoomButton(1.25); break;
            case B_MC_ZOUT: MiniZoomButton(0.8); break;
            case B_MC_CENTER: if (g_hasPos) { g_cal.WorldToNorm(g_px, g_py, g_cx, g_cy); } break;
            }
            RedrawMini(); return 0; }
        RECT m = MapRect(); if (!PtInRect(&m, p)) return 0;
        g_miniDragging = true; g_miniDragMoved = false; g_miniDragStart = p; g_miniDragCx = g_cx; g_miniDragCy = g_cy; SetCapture(h); return 0; }
    case WM_MOUSEMOVE: {
        if (g_miniResizeHit && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            g_miniResizeHit = 0; KillTimer(h, 77); if (GetCapture() == h) ReleaseCapture(); SaveMiniRect(); SaveSettings(); }
        if (g_miniResizeHit) {
            POINT c; GetCursorPos(&c); int dx = c.x - g_miniResizeStart.x, dy = c.y - g_miniResizeStart.y;
            RECT r = g_miniResizeRect; int hit = g_miniResizeHit;
            if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left += dx;
            if (hit == HTRIGHT || hit == HTTOPRIGHT || hit == HTBOTTOMRIGHT) r.right += dx;
            if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top += dy;
            if (hit == HTBOTTOM || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) r.bottom += dy;
            int minW = S(200), minH = S(180);
            if (r.right - r.left < minW) { if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left = r.right - minW; else r.right = r.left + minW; }
            if (r.bottom - r.top < minH) { if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top = r.bottom - minH; else r.bottom = r.top + minH; }
            SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        MiniScope sc;
        if (g_miniDragging) { int dx = p.x - g_miniDragStart.x, dy = p.y - g_miniDragStart.y; if (abs(dx) + abs(dy) > 3) g_miniDragMoved = true;
            if (g_miniDragMoved) { g_cx = g_miniDragCx - dx / (7800.0 * g_scale); g_cy = g_miniDragCy - dy / (7817.0 * g_scale); g_set.miniFollow = false; InvalidateRect(h, nullptr, FALSE); } return 0; }
        std::wstring tip; for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) tip = bt.tip;
        if (tip != g_hoverTip) { g_hoverTip = tip; g_hoverPt = p; InvalidateRect(h, nullptr, FALSE); }
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
        return 0; }
    case WM_MOUSELEAVE: { MiniScope sc; if (!g_hoverTip.empty()) { g_hoverTip.clear(); InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_NCLBUTTONUP:
        if (g_miniResizeHit) { g_miniResizeHit = 0; KillTimer(h, 77); if (GetCapture() == h) ReleaseCapture(); SaveMiniRect(); SaveSettings(); return 0; }
        break;
    case WM_LBUTTONUP: {
        if (g_miniResizeHit) { g_miniResizeHit = 0; KillTimer(h, 77); if (GetCapture() == h) ReleaseCapture(); SaveMiniRect(); SaveSettings(); return 0; }
        if (!g_miniDragging) return 0; g_miniDragging = false; ReleaseCapture();
        if (g_miniDragMoved) { SaveSettings(); return 0; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        MiniScope sc;
        for (auto& pn : g_pins) { double x, y; WorldToScreen(pn.x, pn.y, x, y); if (hypot(x - p.x, y - p.y) < 12) { g_targetType = 1; g_targetId = pn.id; InvalidateRect(g_hwnd, nullptr, FALSE); RedrawMini(); return 0; } }
        for (auto& kv : g_peers) { if (!kv.second.hasPos) continue; double x, y; WorldToScreen(kv.second.x, kv.second.y, x, y); if (hypot(x - p.x, y - p.y) < 12) { g_targetType = 2; g_targetId = kv.first; InvalidateRect(g_hwnd, nullptr, FALSE); RedrawMini(); return 0; } }
        return 0; }
    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); int d = GET_WHEEL_DELTA_WPARAM(w);
        MiniScope sc; ZoomAt(d > 0 ? 1.2 : 1 / 1.2, p.x, p.y); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_RBUTTONUP: { POINT s{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ClientToScreen(h, &s); ShowMiniMenu(s.x, s.y); return 0; }
    case WM_KEYDOWN: {
        if (w == VK_NUMPAD0) { SetMiniMode(false); return 0; }
        { MiniScope sc; if (HandleNumpad(w)) { SaveSettings(); InvalidateRect(h, nullptr, FALSE); return 0; } }
        return 0; }
    case WM_CLOSE: SetMiniMode(false); return 0;   // closing the Mini-Map never closes the main map
    }
    return DefWindowProcW(h, msg, w, l);
}
static void ToggleFullscreen() {
    if (!g_hwnd) return;
    if (!g_fullscreen) {
        GetWindowRect(g_hwnd, &g_fsPrevRect); g_fsPrevMini = g_miniMode;
        MONITORINFO mi{sizeof mi}; GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowPos(g_hwnd, nullptr, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOZORDER | SWP_NOACTIVATE);
        g_fullscreen = true;
    } else {
        g_fullscreen = false;
        SetWindowPos(g_hwnd, nullptr, g_fsPrevRect.left, g_fsPrevRect.top, g_fsPrevRect.right - g_fsPrevRect.left, g_fsPrevRect.bottom - g_fsPrevRect.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
static void ResetWindowPosition() {
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    SetWindowPos(g_hwnd, nullptr, wa.left + S(60), wa.top + S(60), 760, 600, SWP_NOZORDER | SWP_NOACTIVATE);
    FitMap(); SetStatus(L"Window position reset.");
}
static void ZoomCenter(double f) { RECT m = MapRect(); ZoomAt(f, (m.left + m.right) / 2, (m.top + m.bottom) / 2); }
static void ChangeMarkerSize(int dir) {
    g_set.sizePlayer = StepPct(g_set.sizePlayer, dir, 40, 300);
    SetStatus(Fmt(L"Player / tracking marker size: %d%%", g_set.sizePlayer), 3000);
}
static std::wstring PctLabel(int v) { std::wstring n = SizePresetName(v); return std::to_wstring(v) + L"%" + (n == L"custom" ? L"" : L" (" + n + L")"); }

static void ShowMarkersMenu(int x, int y) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Marker scaling");
    AppendMenuW(m, MF_STRING | (!g_set.markerTrack ? MF_CHECKED : 0), IDM_MK_FIXED, L"Fixed (same screen size at any zoom)");
    AppendMenuW(m, MF_STRING | (g_set.markerTrack ? MF_CHECKED : 0), IDM_MK_TRACK, L"Track (markers grow / shrink with zoom)");
    const int presets[4] = {70, 100, 140, 190}; const wchar_t* pn[4] = {L"S  (70%)", L"M  (100%)", L"L  (140%)", L"XL  (190%)"};
    struct G { const wchar_t* name; int cur; int base; int up; int dn; };
    G gs[4] = {{L"Player / tracking marker size", g_set.sizePlayer, IDM_MK_P0, IDM_MK_P_UP, IDM_MK_P_DN}, {L"Packmate marker size", g_set.sizePack, IDM_MK_M0, IDM_MK_M_UP, IDM_MK_M_DN},
               {L"POI icon + label size", g_set.sizePoi, IDM_MK_I0, IDM_MK_I_UP, IDM_MK_I_DN}, {L"Custom pin size", g_set.sizePin, IDM_MK_N0, IDM_MK_N_UP, IDM_MK_N_DN}};
    for (auto& gg : gs) {
        HMENU sub = CreatePopupMenu();
        for (int i = 0; i < 4; i++) AppendMenuW(sub, MF_STRING | (gg.cur == presets[i] ? MF_CHECKED : 0), gg.base + i, pn[i]);
        AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sub, MF_STRING, gg.up, L"Bigger (+10%)");
        AppendMenuW(sub, MF_STRING, gg.dn, L"Smaller (-10%)");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, (std::wstring(gg.name) + L":  " + PctLabel(gg.cur)).c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Num7 = player marker smaller,  Num1 = bigger");
    AppendMenuW(m, MF_STRING, IDM_MK_RESET, L"Reset all sizes to M (100%) and Fixed");
    TrackPopupMenu(m, TPM_RIGHTBUTTON, x, y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
}
static void ShowMapControlMenu(int x, int y) {
    HMENU m = CreatePopupMenu(), mo = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (g_set.numpad ? MF_CHECKED : 0), IDM_NUMPAD, L"Numpad controls (while this window has focus)");
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Num+ / Num- zoom    Num8/2/4/6 pan    Num5 center");
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Num0 floating Mini-Map    Num7 / Num1 marker size");
    AppendMenuW(m, MF_STRING | (g_set.hotkeys ? MF_CHECKED : 0), IDM_HOTKEYS, L"Global hotkeys (Ctrl+Alt+...)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.follow ? MF_CHECKED : 0), IDM_FOLLOW, L"Follow me (keep centered)");
    AppendMenuW(m, MF_STRING, IDM_FIT, L"Show whole map");
    AppendMenuW(m, MF_STRING | (g_set.clickThrough ? MF_CHECKED : 0), IDM_CLICK, L"Click-through lock\tCtrl+Alt+C");
    AppendMenuW(m, MF_STRING | (g_set.topmost ? MF_CHECKED : 0), IDM_TOPMOST, L"Always on top");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.miniControls ? MF_CHECKED : 0), IDM_MINICTRL, L"Mini-Map compact controls");
    const int cs[5] = {100, 130, 160, 200, 80};
    for (int i = 0; i < 5; i++) AppendMenuW(mo, MF_STRING | (g_set.miniCtrlScale == cs[i] ? MF_CHECKED : 0), IDM_MINICTRL_SIZE + i, Fmt(L"%d%%", cs[i]).c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)mo, Fmt(L"Mini controls size: %d%%", g_set.miniCtrlScale).c_str());
    AppendMenuW(m, MF_STRING | (g_set.miniFollow ? MF_CHECKED : 0), IDM_MINIFOLLOW, L"Mini-Map follows me");
    AppendMenuW(m, MF_STRING | (g_set.miniTopmost ? MF_CHECKED : 0), IDM_MINI_TOPMOST, L"Mini-Map always on top");
    AppendMenuW(m, MF_STRING | (g_set.miniClickThrough ? MF_CHECKED : 0), IDM_MINI_LOCK, L"Mini-Map click-through lock");
    HMENU mop = CreatePopupMenu();
    for (int v : {100, 90, 80, 70, 60, 45, 30}) AppendMenuW(mop, MF_STRING | (g_set.miniOpacity == v ? MF_CHECKED : 0), IDM_MINI_OP0 + v, Fmt(L"%d%%", v).c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)mop, L"Mini-Map opacity");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_RESETPOS, L"Reset window position");
    TrackPopupMenu(m, TPM_RIGHTBUTTON, x, y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
}
static void ShowMiniMenu(int x, int y) {
    HMENU m = CreatePopupMenu(), mop = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_MINI, L"Close floating Mini-Map\tNum0");
    AppendMenuW(m, MF_STRING | (g_set.miniFollow ? MF_CHECKED : 0), IDM_MINIFOLLOW, L"Follow me");
    AppendMenuW(m, MF_STRING, IDM_CENTER, L"Center on me\tNum5");
    for (int v : {100, 90, 80, 70, 60, 45, 30}) AppendMenuW(mop, MF_STRING | (g_set.miniOpacity == v ? MF_CHECKED : 0), IDM_MINI_OP0 + v, Fmt(L"%d%%", v).c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)mop, L"Mini-Map opacity");
    AppendMenuW(m, MF_STRING | (g_set.miniControls ? MF_CHECKED : 0), IDM_MINICTRL, L"Compact controls");
    AppendMenuW(m, MF_STRING | (g_set.miniTopmost ? MF_CHECKED : 0), IDM_MINI_TOPMOST, L"Mini-Map always on top");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.miniClickThrough ? MF_CHECKED : 0), IDM_MINI_LOCK, L"Mini-Map click-through lock");
    AppendMenuW(m, MF_STRING, IDM_PACK, L"Pack room...");
    AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
    TrackPopupMenu(m, TPM_RIGHTBUTTON, x, y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
}

static void HandleCommand(int id) {
    switch (id) {
    case IDM_HELP: g_showHelp = !g_showHelp; break;
    case IDM_DEMO: SetDemo(!g_demo); break;
    case IDM_DEMO_PEERS: g_set.demoPeers = !g_set.demoPeers; if (!g_set.demoPeers) for (auto it = g_peers.begin(); it != g_peers.end();) { if (it->second.sim) it = g_peers.erase(it); else ++it; } break;
    case IDM_PACK: DialogPack(); break;
    case IDM_LEAVE: LeavePack(true); SetStatus(L"Left the pack room."); break;
    case IDM_COPYCODE: if (g_room) { CopyText(g_roomPretty); SetStatus(L"Pack room code copied: " + g_roomPretty); } break;
    case IDM_DOWNLOAD: StartDownload(); break;
    case IDM_CUSTOM: LoadCustomMap(); break;
    case IDM_RESETMAP: ResetGatewayMap(); break;
    case IDM_STYLE_0: case IDM_STYLE_1: case IDM_STYLE_2: SetMapStyle(id - IDM_STYLE_0); break;
    case IDM_STYLE_CYCLE: SetMapStyle((std::clamp(g_set.mapStyle, 0, 2) + 1) % 3); break;
    case IDM_SEC_AUTO: g_set.secondaryRegions = 0; SetStatus(L"Secondary regions: Auto (shown when zoomed in)."); break;
    case IDM_SEC_ON: g_set.secondaryRegions = 1; SetStatus(L"Secondary regions: On."); break;
    case IDM_SEC_OFF: g_set.secondaryRegions = 2; SetStatus(L"Secondary regions: Off (primary regions only)."); break;
    case IDM_SEC_CYCLE: g_set.secondaryRegions = (g_set.secondaryRegions + 1) % 3; SetStatus(std::wstring(L"Secondary regions: ") + (g_set.secondaryRegions == 1 ? L"On" : g_set.secondaryRegions == 2 ? L"Off" : L"Auto")); break;
    case IDM_CLICK: ToggleClickThrough(); break;
    case IDM_TOPMOST: g_set.topmost = !g_set.topmost; ApplyTopmost(); break;
    case IDM_FOLLOW: g_set.follow = !g_set.follow; if (g_set.follow) CenterOnPlayer(); break;
    case IDM_SNAPZOOM: g_set.snapZoomGps = !g_set.snapZoomGps; SaveSettings(); SetStatus(g_set.snapZoomGps ? L"Snap & zoom on GPS copy ON: each GPS copy centers the map on you and zooms in (never zooms out)." : L"Snap & zoom on GPS copy OFF.", 6000); break;
    case IDM_TRAIL: g_set.trail = !g_set.trail; break;
    case IDM_COMPASS: g_set.compass = !g_set.compass; break;
    case IDM_ROSTER: g_set.roster = !g_set.roster; break;
    case IDM_TOOLBAR: g_set.toolbar = !g_set.toolbar; break;
    case IDM_HOTKEYS: g_set.hotkeys = !g_set.hotkeys; RegisterHotkeys(g_set.hotkeys); SetStatus(g_set.hotkeys ? L"Hotkeys on: Ctrl+Alt+C lock, F center, R roster, P ping, D demo, T trail, +/- zoom" : L"Hotkeys off.", 7000); break;
    case IDM_GRID: g_set.showGrid = !g_set.showGrid; break;
    case IDM_L_WATER: g_set.showWater = !g_set.showWater; break;
    case IDM_L_LOC: g_set.showLocations = !g_set.showLocations; break;
    case IDM_L_SANCT: g_set.showSanct = !g_set.showSanct; break;
    case IDM_L_MIGR: g_set.showMigr = !g_set.showMigr; break;
    case IDM_PEERTRAILS: g_set.peerTrails = !g_set.peerTrails; break;
    case IDM_FIT: FitMap(); break;
    case IDM_CENTER: CenterOnPlayer(); break;
    case IDM_CLEARTRAIL: g_trail.clear(); break;
    case IDM_OPENFOLDER: ShellExecuteW(nullptr, L"open", g_dataDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case IDM_README: { std::wstring p = ExeDir() + L"\\README.md"; if (!FileExists(p)) p = ExeDir() + L"\\README.txt"; ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break; }
    case IDM_EXIT: PostMessageW(g_hwnd, WM_CLOSE, 0, 0); break;
    case IDM_PASTE: g_lastClip.clear(); CheckClipboard(true); break;
    case IDM_CTX_PING: SendPing(g_ctxWorldPt.x, g_ctxWorldPt.y, L"Rally"); break;
    case IDM_CTX_DELETE: if (!g_ctxPin.empty()) DeletePin(g_ctxPin); break;
    case IDM_CTX_EDITPIN: if (!g_ctxPin.empty()) EditPinDialog(); break;
    case IDM_ICON_1X: if (!g_ctxIcon.empty()) { SetIconScale(g_ctxIcon, 1); SetStatus(L"Icon highlight: 1x (Normal)"); } break;
    case IDM_ICON_2X: if (!g_ctxIcon.empty()) { SetIconScale(g_ctxIcon, 2); SetStatus(L"Icon highlight: 2x (Double)"); } break;
    case IDM_ICON_3X: if (!g_ctxIcon.empty()) { SetIconScale(g_ctxIcon, 3); SetStatus(L"Icon highlight: 3x (Triple star)"); } break;
    case IDM_CTX_TARGET: if (!g_ctxPin.empty()) { g_targetType = 1; g_targetId = g_ctxPin; } else if (!g_ctxPeer.empty()) { g_targetType = 2; g_targetId = g_ctxPeer; } break;
    case IDM_CTX_TARGET + 50: g_targetType = 0; break;
    case IDM_CTX_PIN_HERE: if (g_hasPos) PinDialogAt(PK_CUSTOM, g_px, g_py); break;
    case IDM_CTX_COPY: CopyText(Fmt(L"%.1f, %.1f, 0", (double)g_ctxWorldPt.x, (double)g_ctxWorldPt.y)); SetStatus(L"Coordinates copied."); break;
    case IDM_MINI: SetMiniMode(!g_miniOpen); return;
    case IDM_QUESTS: g_showQuests = !g_showQuests; g_showLayers = false; break;
    case IDM_LP_PANEL: g_showLayers = !g_showLayers; g_showQuests = false; break;
    case IDM_LYRESETALL: ResetAllLayerStyles(); SetStatus(L"All layer colors, sizes and opacity reset to defaults."); break;
    case IDM_NUMPAD: g_set.numpad = !g_set.numpad; SetStatus(g_set.numpad ? L"Numpad controls ON (work while this window has focus)." : L"Numpad controls OFF."); break;
    case IDM_MINICTRL: g_set.miniControls = !g_set.miniControls; break;
    case IDM_MINIFOLLOW: g_set.miniFollow = !g_set.miniFollow; break;
    case IDM_MINI_TOPMOST: g_set.miniTopmost = !g_set.miniTopmost; ApplyMiniStyles(); break;
    case IDM_MINI_LOCK: g_set.miniClickThrough = !g_set.miniClickThrough; ApplyMiniStyles(); SetStatus(g_set.miniClickThrough ? L"Mini-Map click-through ON: mouse goes through the Mini-Map. Use Map Control to unlock." : L"Mini-Map click-through OFF.", 6000); break;
    case IDM_FULLSCREEN: ToggleFullscreen(); break;
    case IDM_RESETPOS: ResetWindowPosition(); break;
    case IDM_LP_POI: g_set.showLocations = !g_set.showLocations; break;
    case IDM_LP_WATER: g_set.showWater = !g_set.showWater; break;
    case IDM_LP_SANCT: g_set.showSanct = !g_set.showSanct; break;
    case IDM_LP_MIGR: g_set.showMigr = !g_set.showMigr; break;
    case IDM_LP_SPAWN: g_set.showSpawns = !g_set.showSpawns; break;
    case IDM_LP_SP_ANIMAL: g_set.spawnAnimal = !g_set.spawnAnimal; break;
    case IDM_LP_SP_PLANT: g_set.spawnPlant = !g_set.spawnPlant; break;
    case IDM_LP_SP_MINERAL: g_set.spawnMineral = !g_set.spawnMineral; break;
    case IDM_LP_PINS: g_set.showPins = !g_set.showPins; break;
    case IDM_LP_PACK: g_set.showPack = !g_set.showPack; break;
    case IDM_LP_GRID: g_set.showGrid = !g_set.showGrid; break;
    case IDM_LP_PTRAILS: g_set.peerTrails = !g_set.peerTrails; break;
    case IDM_LP_STRIP: g_set.rightStrip = !g_set.rightStrip; break;
    case IDM_LP_POIBIG: g_set.sizePoi = StepPct(g_set.sizePoi, 1, 40, 300); break;
    case IDM_LP_POISMALL: g_set.sizePoi = StepPct(g_set.sizePoi, -1, 40, 300); break;
    case IDM_MK_FIXED: g_set.markerTrack = false; break;
    case IDM_MK_TRACK: g_set.markerTrack = true; break;
    case IDM_MK_P_UP: g_set.sizePlayer = StepPct(g_set.sizePlayer, 1, 40, 300); break;
    case IDM_MK_P_DN: g_set.sizePlayer = StepPct(g_set.sizePlayer, -1, 40, 300); break;
    case IDM_MK_M_UP: g_set.sizePack = StepPct(g_set.sizePack, 1, 40, 300); break;
    case IDM_MK_M_DN: g_set.sizePack = StepPct(g_set.sizePack, -1, 40, 300); break;
    case IDM_MK_I_UP: g_set.sizePoi = StepPct(g_set.sizePoi, 1, 40, 300); break;
    case IDM_MK_I_DN: g_set.sizePoi = StepPct(g_set.sizePoi, -1, 40, 300); break;
    case IDM_MK_N_UP: g_set.sizePin = StepPct(g_set.sizePin, 1, 40, 300); break;
    case IDM_MK_N_DN: g_set.sizePin = StepPct(g_set.sizePin, -1, 40, 300); break;
    case IDM_MK_RESET: g_set.sizePlayer = g_set.sizePack = g_set.sizePoi = g_set.sizePin = 100; g_set.markerTrack = false; break;
    default:
        if (id >= IDM_LYEDIT0 && id < IDM_LYEDIT0 + LY_COUNT) { RECT cr; GetClientRect(g_hwnd, &cr); g_showLayers = false; OpenLayerEditor(id - IDM_LYEDIT0, {cr.right / 2, cr.bottom - BottomBarH() - StatusH()}); }
        else if (id >= IDM_MINI_OP0 + 30 && id <= IDM_MINI_OP0 + 100) { g_set.miniOpacity = id - IDM_MINI_OP0; ApplyMiniOpacity(); }
        else if (id >= IDM_MINICTRL_SIZE && id < IDM_MINICTRL_SIZE + 5) { const int cs[5] = {100, 130, 160, 200, 80}; g_set.miniCtrlScale = cs[id - IDM_MINICTRL_SIZE]; }
        else if (id >= 900 && id < 900 + 6) { int i = id - 900; while ((int)g_set.goals.size() < 6) g_set.goals += L'0'; g_set.goals[i] = g_set.goals[i] == L'1' ? L'0' : L'1'; }
        else if (id >= IDM_MK_P0 && id < IDM_MK_N0 + 4) { const int presets[4] = {70, 100, 140, 190}; int grp = (id - IDM_MK_P0) / 10, i = (id - IDM_MK_P0) % 10;
            if (i < 4) { int v = presets[i]; if (grp == 0) g_set.sizePlayer = v; else if (grp == 1) g_set.sizePack = v; else if (grp == 2) g_set.sizePoi = v; else g_set.sizePin = v; } }
        else if (id >= IDM_ZONE_OP0 && id <= IDM_ZONE_OP0 + 200) { g_set.zoneOpacity = id - IDM_ZONE_OP0; SetStatus(Fmt(L"Zone opacity: %d%%", g_set.zoneOpacity)); }
        else if (id >= IDM_SPEED_BASE && id < IDM_SPEED_BASE + 5) { const double speeds[5] = {2.5, 4.0, 5.0, 7.0, 10.0}; g_set.speed = speeds[id - IDM_SPEED_BASE]; }
        else if (id >= IDM_PIN_BASE && id < IDM_PIN_BASE + PK_RALLY) PinDialogAt(id - IDM_PIN_BASE, g_ctxWorldPt.x, g_ctxWorldPt.y);
    }
    SaveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void FirstRun() {
    if (g_set.firstRunDone) return;
    g_set.firstRunDone = true; g_showHelp = true; SaveSettings();
    if (g_map) return;
    int r = MessageBoxW(g_hwnd,
        L"Welcome to MMQ: The Isle Edition!\n\n"
        L"Download the Gateway map image now?\n\n"
        L"The map picture comes from VulnonaMAP (vulnona.com), a fan-made map. Its artwork belongs to the game's developer, "
        L"so this app does not include it; it downloads it straight to your PC for your own personal use, just like opening the website.\n\n"
        L"Yes = download (about 2.5 MB)      No = use the built-in stylized map (works offline; you can download later from the menu)",
        L"MMQ: The Isle Edition - first run", MB_YESNO | MB_ICONQUESTION);
    if (r == IDYES) StartDownload();
}

static int cr_bottom_bars(HWND h) { RECT cr; GetClientRect(h, &cr); return cr.bottom - StatusH() - BottomBarH(); }
static bool HandleNumpad(WPARAM key) {
    if (!g_set.numpad) return false;
    bool numlock = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    auto pan = [&](double dx, double dy) { RECT m = MapRect(); g_cx += dx * (m.right - m.left) * 0.15 / (7800.0 * g_scale); g_cy += dy * (m.bottom - m.top) * 0.15 / (7817.0 * g_scale); if (g_set.follow) g_set.follow = false; };
    switch (key) {
    case VK_ADD: ZoomCenter(1.25); return true;
    case VK_SUBTRACT: ZoomCenter(0.8); return true;
    case VK_NUMPAD5: CenterOnPlayer(); return true;
    case VK_NUMPAD0: SetMiniMode(!g_miniOpen); return true;
    case VK_NUMPAD7: ChangeMarkerSize(-1); return true;
    case VK_NUMPAD1: ChangeMarkerSize(1); return true;
    case VK_NUMPAD8: pan(0, -1); return true;
    case VK_NUMPAD2: pan(0, 1); return true;
    case VK_NUMPAD4: pan(-1, 0); return true;
    case VK_NUMPAD6: pan(1, 0); return true;
    }
    (void)numlock;
    return false;
}
static int g_mainResizeHit = 0; static POINT g_mainResizeStart{}; static RECT g_mainResizeRect{};
static void EndMainResize(HWND h) {
    if (!g_mainResizeHit) return;
    g_mainResizeHit = 0; KillTimer(h, 78);
    if (GetCapture() == h) ReleaseCapture();
    if (!IsIconic(h) && !g_fullscreen) {
        RECT r; GetWindowRect(h, &r);
        g_set.winX = r.left; g_set.winY = r.top; g_set.winW = r.right - r.left; g_set.winH = r.bottom - r.top;
    }
    SaveSettings();
}
static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = h;
        UINT dpi = GetDpiForWindow(h); g_dpi = dpi ? dpi / 96.0f : 1.0f; g_dpiEarly = g_dpi;
        AddClipboardFormatListener(h);
        g_clipSeq = GetClipboardSequenceNumber();
        SetTimer(h, T_TICK, 250, nullptr); SetTimer(h, T_CLIP, 500, nullptr);
        DragAcceptFiles(h, TRUE);
        return 0; }
    case WM_DPICHANGED: { g_dpi = HIWORD(w) / 96.0f; g_dpiEarly = g_dpi; RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_CLIPBOARDUPDATE: CheckClipboard(false); return 0;
    case WM_TIMER:
        if (w == 78) {
            if (g_mainResizeHit && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) EndMainResize(h);
            return 0; }
        if (w == T_CLIP) CheckClipboard(false);
        if (w == T_TICK) {
            ULONGLONG now = GetTickCount64();
            if (g_demo) DemoStep();
            g_pins.erase(std::remove_if(g_pins.begin(), g_pins.end(), [&](Pin& p) { return p.until && now > p.until; }), g_pins.end());
            for (auto it = g_peers.begin(); it != g_peers.end();) { if (!it->second.sim && now - it->second.seen > 15 * 60000) it = g_peers.erase(it); else ++it; }
            if (g_nc) {
                if (g_posDirty && now - g_lastPosSent > 1000) SendPos();
                if (now - g_lastHello > 20000) { JV o = JV::Obj(); o.set("type", JV::Str("hello")); o.set("re", JV::Bool(true)); SendMsg(o, "p", false); g_lastHello = now; if (g_hasPos && now - g_lastPosSent > 15000) g_posDirty = true; }
            }
            InvalidateRect(h, nullptr, FALSE);
            if (g_miniHwnd && IsWindowVisible(g_miniHwnd)) InvalidateRect(g_miniHwnd, nullptr, FALSE);
        }
        return 0;
    case WM_NET_IN: HandleNet(); return 0;
    case WM_NET_STATE: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_DL_DONE: { DlResult* r = (DlResult*)l; g_downloading = false; if (r->ok) LoadMapImage();   // keep current zoom / pan when a style finishes downloading
        SetStatus(r->msg + (r->ok ? L"" : L" The previous map keeps working."), 9000); delete r;
        if (g_miniHwnd && IsWindowVisible(g_miniHwnd)) InvalidateRect(g_miniHwnd, nullptr, FALSE);
        InvalidateRect(h, nullptr, FALSE);
        if (g_dlQueued >= 0) { int q = g_dlQueued; g_dlQueued = -1; if (!StyleCached(q)) StartStyleDownload(q); }
        return 0; }
    case WM_PAINT: Paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        if (g_set.clickThrough) return HTTRANSPARENT;
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); RECT cr; GetClientRect(h, &cr);
        if (g_fullscreen) {
            if (p.y < TopBarH()) { for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) return HTCLIENT; }
            return HTCLIENT; }
        for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) return HTCLIENT;   // buttons win over the resize border
        int b = std::max(8, S(10)); bool L = p.x < b, R = p.x >= cr.right - b, T = p.y < b, B = p.y >= cr.bottom - b;
        if (T && L) return HTTOPLEFT; if (T && R) return HTTOPRIGHT; if (B && L) return HTBOTTOMLEFT; if (B && R) return HTBOTTOMRIGHT;
        if (L) return HTLEFT; if (R) return HTRIGHT; if (T) return HTTOP; if (B) return HTBOTTOM;
        if (p.y < TopBarH()) { for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) return HTCLIENT; return g_fullscreen ? HTCLIENT : HTCAPTION; }
        return HTCLIENT; }
    case WM_NCLBUTTONDBLCLK: if (w == HTCAPTION) { FitMap(); InvalidateRect(h, nullptr, FALSE); return 0; } break;
    case WM_NCLBUTTONDOWN: {   // WS_POPUP has no sizing frame: drag-resize the borderless main window ourselves
        int hit = (int)w;
        if (!g_fullscreen && !g_set.clickThrough && hit >= HTLEFT && hit <= HTBOTTOMRIGHT) {
            g_mainResizeHit = hit; GetCursorPos(&g_mainResizeStart); GetWindowRect(h, &g_mainResizeRect);
            SetCapture(h); SetTimer(h, 78, 30, nullptr); return 0; }
        break; }
    case WM_SETCURSOR: {
        LRESULT hit = LOWORD(l);
        LPCWSTR cur = nullptr;
        if (!g_fullscreen && !g_set.clickThrough) {
            if (hit == HTLEFT || hit == HTRIGHT) cur = IDC_SIZEWE; else if (hit == HTTOP || hit == HTBOTTOM) cur = IDC_SIZENS;
            else if (hit == HTTOPLEFT || hit == HTBOTTOMRIGHT) cur = IDC_SIZENWSE; else if (hit == HTTOPRIGHT || hit == HTBOTTOMLEFT) cur = IDC_SIZENESW;
        }
        if (cur) { SetCursor(LoadCursorW(nullptr, cur)); return TRUE; }
        break; }
    case WM_NCLBUTTONUP:
        if (g_mainResizeHit) { EndMainResize(h); return 0; }
        break;
    case WM_LBUTTONDOWN: {
        if (g_showHelp) { g_showHelp = false; g_set.helpSeen = true; InvalidateRect(h, nullptr, FALSE); return 0; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        SetFocus(h);
        if (g_editLayer >= 0 && !g_miniMode) {
            if (HandleEditorClick(p)) { if (g_edDrag) SetCapture(h); InvalidateRect(h, nullptr, FALSE); return 0; }
            bool onChip = false; for (auto& bt : g_btns) if (PtInRect(&bt.r, p) && bt.id >= B_CHIP0 && bt.id < B_CHIP0 + 8) onChip = true;
            bool onPanelEdit = false; for (auto& pr : g_panelRows) if (PtInRect(&pr.r, p) && pr.id >= PR_EDIT && pr.id < PR_EDIT + LY_COUNT) onPanelEdit = true;
            CloseLayerEditor(); InvalidateRect(h, nullptr, FALSE);
            if (!onChip && !onPanelEdit) return 0;
        }
        if ((g_showLayers || g_showQuests) && !g_miniMode) {
            for (auto& pr : g_panelRows) if (PtInRect(&pr.r, p)) {
                if (pr.id >= PR_EDIT && pr.id < PR_EDIT + LY_COUNT) { int ly = pr.id - PR_EDIT; OpenLayerEditor(ly, {g_layersRect.right + S(170), pr.r.bottom + S(4)}); if (g_layersRect.right + S(340) > 0) { RECT cr; GetClientRect(h, &cr); if (g_layersRect.right + S(336) > cr.right) g_editAnchor = {(g_layersRect.left + g_layersRect.right) / 2, g_layersRect.top}; } }
                else if (!HandlePanelRow(pr.id)) HandleCommand(pr.id);
                InvalidateRect(h, nullptr, FALSE); return 0; }
            bool inPanel = (g_showLayers && PtInRect(&g_layersRect, p)) || (g_showQuests && PtInRect(&g_questsRect, p));
            bool onToggle = false; for (auto& bt : g_btns) if (PtInRect(&bt.r, p) && (bt.id == B_LAYERS || bt.id == B_QUESTS)) onToggle = true;
            if (inPanel) return 0;
            g_showLayers = false; g_showQuests = false; InvalidateRect(h, nullptr, FALSE);
            if (!onToggle) return 0;
        }
        for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) {
            switch (bt.id) {
            case B_MINI: SetMiniMode(!g_miniOpen); break;
            case B_QUESTS: g_showQuests = !g_showQuests; g_showLayers = false; break;
            case B_LAYERS: g_showLayers = !g_showLayers; g_showQuests = false; break;
            case B_MARKERS: { POINT s{bt.r.left, bt.r.top}; ClientToScreen(h, &s); ShowMarkersMenu(s.x, s.y); break; }
            case B_MAPCTL: { POINT s{bt.r.left, bt.r.top}; ClientToScreen(h, &s); ShowMapControlMenu(s.x, s.y); break; }
            case B_ZOOM: ZoomCenter(1.25); break;
            case B_FULL: ToggleFullscreen(); break;
            case B_MC_ZIN: ZoomCenter(1.25); break;
            case B_MC_ZOUT: ZoomCenter(0.8); break;
            case B_MC_CENTER: CenterOnPlayer(); break;
            case B_MC_FULL: SetMiniMode(false); break;
            case B_RS_POI: g_set.showLocations = !g_set.showLocations; SaveSettings(); break;
            case B_RS_WATER: g_set.showWater = !g_set.showWater; SaveSettings(); break;
            case B_RS_SANCT: g_set.showSanct = !g_set.showSanct; SaveSettings(); break;
            case B_RS_MIGR: g_set.showMigr = !g_set.showMigr; SaveSettings(); break;
            case B_RS_SPAWN: g_set.showSpawns = !g_set.showSpawns; SaveSettings(); break;
            case B_RS_PINS: g_set.showPins = !g_set.showPins; SaveSettings(); break;
            case B_RS_PACK: g_set.showPack = !g_set.showPack; SaveSettings(); break;
            case B_CLOSE: PostMessageW(h, WM_CLOSE, 0, 0); break;
            case B_MIN: ShowWindow(h, SW_MINIMIZE); break;
            case B_MENU: { POINT s{bt.r.left, bt.r.bottom}; ClientToScreen(h, &s); ShowMainMenu(s.x, s.y); break; }
            case B_HELP: g_showHelp = !g_showHelp; break;
            case B_DEMO: SetDemo(!g_demo); break;
            case B_PACK: DialogPack(); break;
            case B_CENTER: CenterOnPlayer(); break;
            case B_FOLLOW: g_set.follow = !g_set.follow; if (g_set.follow) CenterOnPlayer(); break;
            case B_TRAIL: g_set.trail = !g_set.trail; break;
            case B_ROSTER: g_set.roster = !g_set.roster; break;
            case B_LOCK: ToggleClickThrough(); break;
            case B_DL: StartDownload(); break;
            case B_FOOD: g_set.showSpawns = !g_set.showSpawns; SaveSettings(); SetStatus(g_set.showSpawns ? L"Food / AI spawns ON." : L"Food / AI spawns OFF."); break;
            case B_STYLE: SetMapStyle((std::clamp(g_set.mapStyle, 0, 2) + 1) % 3); break;
            case B_STYLE_DET: SetMapStyle(0); break;
            case B_STYLE_LIGHT: SetMapStyle(1); break;
            case B_STYLE_DARK: SetMapStyle(2); break;
            case B_FIT: FitMap(); break;
            default:
                if (bt.id >= B_CHIP0 && bt.id < B_CHIP0 + 8) { int ly = CHIP_LAYERS[bt.id - B_CHIP0]; SetLayerOn(ly, !LayerOn(ly)); SaveSettings(); }
                break;
            }
            InvalidateRect(h, nullptr, FALSE); return 0; }
        RECT m = MapRect(); if (!PtInRect(&m, p)) return 0;
        g_dragging = true; g_dragMoved = false; g_dragStart = p; g_dragCx = g_cx; g_dragCy = g_cy; SetCapture(h); return 0; }
    case WM_MOUSEMOVE: {
        if (g_mainResizeHit && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) EndMainResize(h);
        if (g_mainResizeHit) {
            POINT c; GetCursorPos(&c); int dx = c.x - g_mainResizeStart.x, dy = c.y - g_mainResizeStart.y;
            RECT r = g_mainResizeRect; int hit = g_mainResizeHit;
            if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left += dx;
            if (hit == HTRIGHT || hit == HTTOPRIGHT || hit == HTBOTTOMRIGHT) r.right += dx;
            if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top += dy;
            if (hit == HTBOTTOM || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) r.bottom += dy;
            int minW = S(380), minH = S(300);
            if (r.right - r.left < minW) { if (hit == HTLEFT || hit == HTTOPLEFT || hit == HTBOTTOMLEFT) r.left = r.right - minW; else r.right = r.left + minW; }
            if (r.bottom - r.top < minH) { if (hit == HTTOP || hit == HTTOPLEFT || hit == HTTOPRIGHT) r.top = r.bottom - minH; else r.bottom = r.top + minH; }
            SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        { RECT mm = MapRect(); bool on = PtInRect(&mm, p) != 0; if (on != g_cursorOnMap || (on && (p.x != g_cursorPt.x || p.y != g_cursorPt.y))) { g_cursorOnMap = on; g_cursorPt = p; if (g_set.showSpawns) InvalidateRect(h, nullptr, FALSE); } }
        if (g_edDrag) { ApplySliderAt(g_edDrag, p.x); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (g_dragging) { int dx = p.x - g_dragStart.x, dy = p.y - g_dragStart.y; if (abs(dx) + abs(dy) > 3) g_dragMoved = true;
            if (g_dragMoved) { g_cx = g_dragCx - dx / (7800.0 * g_scale); g_cy = g_dragCy - dy / (7817.0 * g_scale); if (g_set.follow) g_set.follow = false; InvalidateRect(h, nullptr, FALSE); } return 0; }
        std::wstring tip; for (auto& bt : g_btns) if (PtInRect(&bt.r, p)) tip = bt.tip;
        if (tip != g_hoverTip) { g_hoverTip = tip; g_hoverPt = p; InvalidateRect(h, nullptr, FALSE); }
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
        return 0; }
    case WM_MOUSELEAVE: g_cursorOnMap = false; if (!g_hoverTip.empty()) { g_hoverTip.clear(); InvalidateRect(h, nullptr, FALSE); } else InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: {
        if (g_mainResizeHit) { EndMainResize(h); return 0; }
        if (g_edDrag) { g_edDrag = 0; ReleaseCapture(); SaveSettings(); return 0; }
        if (!g_dragging) return 0; g_dragging = false; ReleaseCapture();
        if (g_dragMoved) return 0;
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        // click on a pin or packmate selects it as navigation target
        for (auto& pn : g_pins) { double x, y; WorldToScreen(pn.x, pn.y, x, y); if (hypot(x - p.x, y - p.y) < 12) { g_targetType = 1; g_targetId = pn.id; InvalidateRect(h, nullptr, FALSE); return 0; } }
        for (auto& kv : g_peers) { if (!kv.second.hasPos) continue; double x, y; WorldToScreen(kv.second.x, kv.second.y, x, y); if (hypot(x - p.x, y - p.y) < 12) { g_targetType = 2; g_targetId = kv.first; InvalidateRect(h, nullptr, FALSE); return 0; } }
        return 0; }
    case WM_LBUTTONDBLCLK: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; RECT m = MapRect(); if (!PtInRect(&m, p)) return 0;
        double wx, wy; ScreenToWorld(p.x, p.y, wx, wy); SendPing(wx, wy, L"Rally"); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_RBUTTONUP: { if (g_showHelp) return 0; POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        for (auto& bt : g_btns) if (bt.id == B_ZOOM && PtInRect(&bt.r, p)) { ZoomCenter(0.8); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (!g_miniMode) for (auto& bt : g_btns) if (bt.id >= B_CHIP0 && bt.id < B_CHIP0 + 8 && PtInRect(&bt.r, p)) { OpenLayerEditor(CHIP_LAYERS[bt.id - B_CHIP0], {(bt.r.left + bt.r.right) / 2, bt.r.top}); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (!g_miniMode && g_showLayers) for (auto& pr : g_panelRows) if (PtInRect(&pr.r, p) && ((pr.id >= PR_TOGGLE && pr.id < PR_TOGGLE + LY_COUNT) || (pr.id >= PR_EDIT && pr.id < PR_EDIT + LY_COUNT))) {
            int ly = pr.id >= PR_EDIT ? pr.id - PR_EDIT : pr.id - PR_TOGGLE; OpenLayerEditor(ly, {g_layersRect.right + S(170), pr.r.bottom + S(4)}); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (g_editLayer >= 0 && PtInRect(&g_editRect, p)) return 0;
        POINT s = p; ClientToScreen(h, &s);
        if (g_miniMode) { ShowMiniMenu(s.x, s.y); return 0; }
        if (p.y < TopBarH() || p.y >= cr_bottom_bars(h)) { ShowMainMenu(s.x, s.y); } else ShowContext(p.x, p.y); return 0; }
    case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); int d = GET_WHEEL_DELTA_WPARAM(w); ZoomAt(d > 0 ? 1.2 : 1 / 1.2, p.x, p.y); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_CHAR:
        if (g_editLayer >= 0 && g_hexFocus) {
            wchar_t c = (wchar_t)w;
            if (c == L'\r' || c == 27) { Color col; if (c == L'\r' && ParseHex(g_hexBuf, col)) { g_ly[g_editLayer].hasCol = true; g_ly[g_editLayer].col = col; SaveSettings(); } g_hexFocus = false; }
            else if (c == L'\b') { if (!g_hexBuf.empty()) g_hexBuf.pop_back(); }
            else if (g_hexBuf.size() < 6 && ((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F'))) { g_hexBuf += (wchar_t)towupper(c); Color col; if (g_hexBuf.size() == 6 && ParseHex(g_hexBuf, col)) { g_ly[g_editLayer].hasCol = true; g_ly[g_editLayer].col = col; SaveSettings(); } }
            InvalidateRect(h, nullptr, FALSE); return 0; }
        break;
    case WM_KEYDOWN:
        if (g_editLayer >= 0 && w == VK_ESCAPE) { CloseLayerEditor(); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (g_editLayer >= 0 && g_hexFocus) return 0;
        if (HandleNumpad(w)) { SaveSettings(); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (w == VK_F1) g_showHelp = !g_showHelp;
        else if (w == VK_ESCAPE) { if (g_showHelp) g_showHelp = false; else g_targetType = 0; }
        else if (w == VK_ADD || w == VK_OEM_PLUS) { RECT m = MapRect(); ZoomAt(1.25, (m.left + m.right) / 2, (m.top + m.bottom) / 2); }
        else if (w == VK_SUBTRACT || w == VK_OEM_MINUS) { RECT m = MapRect(); ZoomAt(0.8, (m.left + m.right) / 2, (m.top + m.bottom) / 2); }
        else if (w == 'F') CenterOnPlayer();
        InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_HOTKEY: {
        RECT m = MapRect();
        switch (w) { case HK_CLICK: ToggleClickThrough(); break; case HK_CENTER: CenterOnPlayer(); break; case HK_ROSTER: g_set.roster = !g_set.roster; break;
        case HK_PING: PingMySpot(); break; case HK_DEMO: SetDemo(!g_demo); break; case HK_TRAIL: g_set.trail = !g_set.trail; break;
        case HK_ZIN: ZoomAt(1.25, (m.left + m.right) / 2, (m.top + m.bottom) / 2); break; case HK_ZOUT: ZoomAt(0.8, (m.left + m.right) / 2, (m.top + m.bottom) / 2); break; }
        InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_COMMAND: HandleCommand(LOWORD(w)); return 0;
    case WM_APP + 10:
        if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_LBUTTONUP) { POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            HMENU m = CreatePopupMenu(); AppendMenuW(m, MF_STRING, IDM_CLICK, g_set.clickThrough ? L"Unlock click-through" : L"Lock click-through"); AppendMenuW(m, MF_STRING, IDM_DEMO, g_demo ? L"Stop Demo Mode" : L"Start Demo Mode");
            AppendMenuW(m, MF_STRING, IDM_HELP, L"Quick Start / Help"); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, IDM_EXIT, L"Exit");
            TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr); DestroyMenu(m); }
        return 0;
    case WM_DROPFILES: {
        HDROP hd = (HDROP)w; wchar_t f[MAX_PATH]; UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; i++) { DragQueryFileW(hd, i, f, MAX_PATH); std::wstring p = f, low = p; for (auto& c : low) c = towlower(c);
            if (low.size() > 5 && low.substr(low.size() - 5) == L".json") g_set.mapCal = p; else g_set.mapImage = p; }
        DragFinish(hd); LoadMapData(); FitMap(); SaveSettings(); SetStatus(L"Dropped map loaded (" + g_mapSource + L").", 6000); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_SIZE: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO* mm = (MINMAXINFO*)l; if (g_miniMode) mm->ptMinTrackSize = {S(200), S(180)}; else mm->ptMinTrackSize = {S(380), S(300)}; return 0; }
    case WM_CLOSE: SaveSettings(); SavePins(); DestroyWindow(h); return 0;
    case WM_DESTROY: LeavePack(true); TrayRemove(); RemoveClipboardFormatListener(h); RegisterHotkeys(false); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

// ---------------------------------------------------------------- self tests that need the app (image decoding, data files)
static int AppSelfTest(const std::wstring& dir) {
    CreateDirectoryW(dir.c_str(), nullptr);
    int fails = RunCoreTests((dir + L"\\selftest_core.txt").c_str());
    FILE* f = _wfopen((dir + L"\\selftest_app.txt").c_str(), L"w, ccs=UTF-8"); int checks = 0, af = 0;
    auto C = [&](bool ok, const std::wstring& s) { checks++; if (!ok) af++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", s.c_str()); };
    std::string cal = LoadResourceBytes(101); Calibration c; C(ParseCalibration(cal, c), L"embedded Gateway calibration loads");
    std::string pois = LoadResourceBytes(102); PoiData pd; bool pok3 = ParsePois(pois, pd); C(pok3 && pd.points.size() > 50 && pd.zones.size() >= 15, Fmt(L"embedded POI data loads (%d points, %d zones)", (int)pd.points.size(), (int)pd.zones.size()));
    for (const wchar_t* n : {L"\\gateway_basemap.webp", L"\\gateway_water.webp"}) {
        std::wstring p = dir + n; if (!FileExists(p)) continue; std::string b = ReadFileBytes(p); Bitmap* bm = BitmapFromMemory(b.data(), b.size());
        C(bm && bm->GetWidth() > 1000, Fmt(L"decode %ls -> %dx%d", n, bm ? (int)bm->GetWidth() : 0, bm ? (int)bm->GetHeight() : 0)); delete bm;
    }

    // ---- v0.1.4: per-layer style persistence (colour, size, opacity, reset) ----
    {
        std::wstring saved = g_dataDir;
        std::wstring td = dir + L"\\ini_test"; CreateDirectoryW(td.c_str(), nullptr);
        DeleteFileW((td + L"\\MiniMapQuest_TheIsle.ini").c_str());
        g_dataDir = td;
        LoadSettings();
        bool defs = true; for (int i = 0; i < LY_COUNT; i++) if (g_ly[i].hasCol || g_ly[i].size != 100 || g_ly[i].opacity != 100) defs = false;
        C(defs, L"layer styles start at defaults (default colour, 100% size, 100% opacity)");
        C(g_set.opacity == 100, L"main window opacity is 100% (fully solid)");
        g_ly[LY_SANCT].hasCol = true; g_ly[LY_SANCT].col = Color(255, 255, 60, 60); g_ly[LY_SANCT].size = 160; g_ly[LY_SANCT].opacity = 45;
        g_ly[LY_FOOD].size = 200; g_ly[LY_FOOD].opacity = 15;
        g_ly[LY_PLAYER].hasCol = true; g_ly[LY_PLAYER].col = Color(255, 80, 230, 255); g_ly[LY_PLAYER].opacity = 180;
        g_set.showSecondary = false;
        SaveSettings();
        for (int i = 0; i < LY_COUNT; i++) ResetLayerStyle(i);
        g_set.showSecondary = true;
        LoadSettings();
        C(g_ly[LY_SANCT].hasCol && g_ly[LY_SANCT].col.GetR() == 255 && g_ly[LY_SANCT].col.GetG() == 60 && g_ly[LY_SANCT].size == 160 && g_ly[LY_SANCT].opacity == 45, L"Sanctuaries colour/size/opacity survive save + reload");
        C(g_ly[LY_FOOD].size == 200 && g_ly[LY_FOOD].opacity == 15 && !g_ly[LY_FOOD].hasCol, L"Food size 200% and opacity 15% survive save + reload");
        C(g_ly[LY_PLAYER].hasCol && g_ly[LY_PLAYER].col.GetB() == 255 && g_ly[LY_PLAYER].opacity == 180, L"Player marker colour and opacity survive save + reload");
        C(!g_set.showSecondary, L"Secondary Regions / POIs on-off survives save + reload");
        C(LyIni(L"sanctuaries_color") == L"#FF3C3C" && LyIni(L"food_opacity") == L"15", L"[layer_styles] ini keys written (sanctuaries_color=#FF3C3C, food_opacity=15)");
        ResetLayerStyle(LY_SANCT); SaveSettings(); LoadSettings();
        C(!g_ly[LY_SANCT].hasCol && g_ly[LY_SANCT].size == 100 && g_ly[LY_SANCT].opacity == 100, L"Reset to Default restores one layer and persists");
        C(g_ly[LY_FOOD].size == 200, L"Reset of one layer leaves other layers unchanged");
        ResetAllLayerStyles(); SaveSettings(); LoadSettings();
        bool allDef = true; for (int i = 0; i < LY_COUNT; i++) if (g_ly[i].hasCol || g_ly[i].size != 100 || g_ly[i].opacity != 100) allDef = false;
        C(allDef, L"Reset all restores every layer default");
        WritePrivateProfileStringW(L"layer_styles", L"water_size", L"900", IniPath().c_str());
        WritePrivateProfileStringW(L"layer_styles", L"water_opacity", L"1", IniPath().c_str());
        WritePrivateProfileStringW(L"layer_styles", L"water_color", L"not-a-color", IniPath().c_str());
        WritePrivateProfileStringW(L"isle", L"opacity", L"40", IniPath().c_str());
        LoadSettings();
        C(g_ly[LY_WATER].size == LY_SIZE_MAX && g_ly[LY_WATER].opacity == LY_OP_MIN && !g_ly[LY_WATER].hasCol, L"out-of-range ini values are clamped (size 25-200, opacity 15-200) and bad colours ignored");
        C(g_set.opacity == 100, L"a saved main-window opacity of 40% is ignored; main map stays 100%");
        Color hx; C(ParseHex(L"#1a2B3c", hx) && hx.GetR() == 0x1a && hx.GetG() == 0x2b && hx.GetB() == 0x3c && !ParseHex(L"#12", hx), L"hex colour parsing accepts #RRGGBB and rejects short input");
        WritePrivateProfileStringW(L"layer_styles", L"food_size", L"10", IniPath().c_str());
        LoadSettings();
        C(g_ly[LY_FOOD].size == LY_SIZE_MIN && LY_SIZE_MIN == 25, L"layer size can go down to 25% and lower ini values clamp to 25%");

        // ---- v1.4: pin edits and per-icon 2x/3x favorites ----
        DeleteFileW((td + L"\\pins_isle.json").c_str());
        DeleteFileW((td + L"\\icon_favorites.json").c_str());
        g_pins.clear();
        {
            std::string old = "[{\"id\":\"old1\",\"name\":\"Old nest\",\"owner\":\"\",\"kind\":3,\"x\":10,\"y\":20,\"z\":0,\"shared\":false}]";
            WriteFileBytes(PinsPath(), old.data(), old.size());
        }
        LoadPins();
        C(g_pins.size() == 1 && g_pins[0].name == L"Old nest" && g_pins[0].scale == 1 && !g_pins[0].fav && !g_pins[0].hasCol, L"existing pins without scale/favorite/color load as 1x defaults");
        g_pins[0].name = L"Edited nest"; g_pins[0].scale = 2; g_pins[0].fav = true; g_pins[0].hasCol = true; g_pins[0].col = Color(255, 255, 215, 0);
        Pin extra; extra.id = L"p3"; extra.name = L"Triple pin"; extra.kind = PK_CUSTOM; extra.scale = 3; extra.fav = true; g_pins.push_back(extra);
        SavePins();
        g_pins.clear();
        LoadPins();
        C(g_pins.size() == 2 && g_pins[0].name == L"Edited nest" && g_pins[0].scale == 2 && g_pins[0].fav && g_pins[0].hasCol && g_pins[0].col.GetR() == 255 && g_pins[0].col.GetG() == 215, L"edited pin label, color, 2x size and favorite survive save + reload");
        C(g_pins.size() == 2 && g_pins[1].scale == 3 && g_pins[1].fav, L"pin 3x size and favorite survive save + reload");
        g_iconFav.clear();
        SetIconScale(IconKey(L"water", L"Lake", 100, 200), 2);
        SetIconScale(IconKey(L"food", L"Boar", -390000, 188000), 3);
        g_iconFav.clear();
        LoadIconFavs();
        C(IconScale(IconKey(L"water", L"Lake", 100, 200)) == 2, L"per-icon 2x override survives save + reload");
        C(IconScale(IconKey(L"food", L"Boar", -390000, 188000)) == 3, L"per-icon 3x favorite override survives save + reload");
        SetIconScale(IconKey(L"water", L"Lake", 100, 200), 1);
        g_iconFav.clear(); LoadIconFavs();
        C(IconScale(IconKey(L"water", L"Lake", 100, 200)) == 1 && IconScale(IconKey(L"food", L"Boar", -390000, 188000)) == 3, L"setting an icon back to 1x clears only that override");
        g_pins.clear();

        // ---- v1.5: Snap & zoom on GPS copy ----
        {
            DeleteFileW((td + L"\\MiniMapQuest_TheIsle.ini").c_str());
            LoadSettings();
            C(g_set.snapZoomGps, L"v1.5: Snap & zoom on GPS copy is ON by default (no ini)");
            C(wcscmp(APP_VER, L"1.5") == 0, Fmt(L"v1.5: version string is %ls", APP_VER));
            LoadMapData();
            HWND tw = CreateWindowExW(0, L"STATIC", L"mmq-selftest", WS_POPUP, 0, 0, 1280, 820, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            HWND savedHwnd = g_hwnd; g_hwnd = tw;
            auto putClip = [&](const wchar_t* txt) {
                if (!OpenClipboard(tw)) return false;
                EmptyClipboard(); size_t n = wcslen(txt);
                HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (n + 1) * 2); memcpy(GlobalLock(h), txt, (n + 1) * 2); GlobalUnlock(h);
                SetClipboardData(CF_UNICODETEXT, h); CloseClipboard(); return true;
            };
            auto pct = [&]() { return g_scale / FitScale() * 100.0; };
            auto centered = [&]() { double nx, ny; g_cal.WorldToNorm(g_px, g_py, nx, ny); return fabs(nx - g_cx) < 1e-6 && fabs(ny - g_cy) < 1e-6; };
            const wchar_t* A = L"-123,456.789, 234,567.891, 12,345.6";
            const wchar_t* B = L"210,000.5, -80,250.25, 9,000.0";
            g_hasPos = false; g_lastClip.clear(); g_clipSeq = 0; g_demo = false;
            // 1) zoomed out to Fit (100%): GPS copy centers and zooms in to ~335%
            FitMap(); putClip(A); CheckClipboard(false);
            C(g_hasPos && centered(), L"v1.5: GPS copy at 100 pct Fit centers the map on the player pin");
            C(pct() > 320 && pct() < 350, Fmt(L"v1.5: GPS copy at 100 pct Fit zooms in to %.0fpct (target 320-350pct)", pct()));
            // 2) already zoomed in closer (500%): centers without zooming out
            g_scale = FitScale() * 5.0; g_cx = 0.1; g_cy = 0.9; putClip(B); CheckClipboard(false);
            C(centered(), L"v1.5: GPS copy while at 500 pct centers the map on the new pin");
            C(fabs(pct() - 500) < 1.0, Fmt(L"v1.5: GPS copy while at 500 pct does not zoom out (now %.0fpct)", pct()));
            // 3) manual pan, then GPS copy (same coordinates as last time, standing still) still snaps and zooms
            g_cx += 0.2; g_cy -= 0.15; g_scale = FitScale();
            bool wasOff = !centered();
            putClip(B); CheckClipboard(false);
            C(wasOff && centered(), L"v1.5: after panning, the next GPS copy (even with unchanged coordinates) snaps back to the pin");
            C(pct() > 320 && pct() < 350, Fmt(L"v1.5: after panning, the next GPS copy zooms in to %.0fpct", pct()));
            // 4) Demo Mode position updates never snap or zoom
            g_cx = 0.3; g_cy = 0.3; g_scale = FitScale(); g_demo = true;
            UpdatePosition(g_px + 5000, g_py + 5000, g_pz, L"demo");
            C(!centered() && fabs(pct() - 100) < 1.0, Fmt(L"v1.5: Demo Mode movement does not snap or zoom (%.0fpct)", pct()));
            g_demo = false;
            // 5) toggle OFF disables snap and persists to ini
            g_set.snapZoomGps = false; SaveSettings();
            LoadSettings();
            C(!g_set.snapZoomGps && IniInt(L"snap_zoom_gps", 1) == 0, L"v1.5: Snap & zoom OFF persists to INI as snap_zoom_gps=0");
            g_cx = 0.3; g_cy = 0.3; g_scale = FitScale(); double ox = g_cx, oy = g_cy;
            putClip(A); CheckClipboard(false);
            C(fabs(g_cx - ox) < 1e-9 && fabs(g_cy - oy) < 1e-9 && fabs(pct() - 100) < 1.0, L"v1.5: with Snap & zoom OFF, a GPS copy moves the pin but leaves the view alone");
            g_set.snapZoomGps = true; SaveSettings(); LoadSettings();
            C(g_set.snapZoomGps && IniInt(L"snap_zoom_gps", 0) == 1, L"v1.5: Snap & zoom ON persists to INI as snap_zoom_gps=1");
            // non-position clipboard text never moves the view
            g_cx = 0.3; g_cy = 0.3; putClip(L"hello pack"); CheckClipboard(false);
            C(fabs(g_cx - 0.3) < 1e-9, L"v1.5: non-coordinate clipboard text does not snap the map");
            g_hwnd = savedHwnd; if (tw) DestroyWindow(tw);
            g_hasPos = false;
        }
        g_dataDir = saved;
    }
    if (f) { fwprintf(f, L"\n%d/%d app checks passed\n", checks - af, checks); fclose(f); }
    return fails + af;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int show) {
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput gsi; GdiplusStartup(&g_gdip, &gsi, nullptr);
    g_dataDir = DataDir();
    if (argc >= 2 && wcscmp(argv[1], L"--selftest") == 0) { std::wstring dir = argc >= 3 ? argv[2] : g_dataDir + L"\\selftest"; int r = AppSelfTest(dir); GdiplusShutdown(g_gdip); return r; }
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"MiniMapQuest_TheIsle_single_instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND other = FindWindowW(L"MMQIsleMain", nullptr); if (other) { ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); } return 0; }
    LoadSettings(); LoadMapData(); LoadPins(); LoadIconFavs();
    g_myId = NewId();
    bool startDemo = false, shot = false, startMini = false; int openPanel = 0; std::wstring shotPath;
    for (int i = 1; i < argc; i++) { if (wcscmp(argv[i], L"--demo") == 0) startDemo = true; if (wcsncmp(argv[i], L"--screenshot=", 13) == 0) { shot = true; shotPath = argv[i] + 13; } if (wcscmp(argv[i], L"--help") == 0) g_showHelp = true;
        if (wcsncmp(argv[i], L"--mapstyle=", 11) == 0) { std::wstring v = argv[i] + 11; g_set.mapStyle = (v == L"light") ? 1 : (v == L"dark") ? 2 : 0; }
        if (wcscmp(argv[i], L"--mini") == 0) startMini = true; if (wcscmp(argv[i], L"--layers") == 0) openPanel = 1; if (wcscmp(argv[i], L"--quests") == 0) openPanel = 2;
        if (wcsncmp(argv[i], L"--edit-layer=", 13) == 0) { std::wstring v = argv[i] + 13; for (int k = 0; k < LY_COUNT; k++) if (v == LYKEY[k]) g_startEdit = k; }
        if (wcscmp(argv[i], L"--dump-layout") == 0) g_dumpLayout = true; }

    WNDCLASSEXW wc{sizeof wc}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"MMQIsleMain"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon; RegisterClassExW(&wc);
    int x = g_set.winX, y = g_set.winY;
    if (x != CW_USEDEFAULT) { RECT r{x, y, x + g_set.winW, y + g_set.winH}; if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) { x = y = CW_USEDEFAULT; } }
    HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW | (g_set.topmost ? WS_EX_TOPMOST : 0), L"MMQIsleMain", (std::wstring(APP_TITLE) + L" " + APP_VER).c_str(), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
        x == CW_USEDEFAULT ? CW_USEDEFAULT : x, y == CW_USEDEFAULT ? CW_USEDEFAULT : y, g_set.winW, g_set.winH, nullptr, nullptr, hi, nullptr);
    if (!h) return 1;
    ApplyOpacity();
    if (g_set.clickThrough) ApplyClickThrough();
    RegisterHotkeys(g_set.hotkeys);
    TrayAdd();
    FitMap();
    if (g_set.fullScale > 0) { g_scale = g_set.fullScale; g_cx = g_set.fullCx; g_cy = g_set.fullCy; }
    if (startMini || g_set.miniMode) { g_set.miniMode = false; g_miniMode = false; SetMiniMode(true); }
    if (g_startEdit >= 0) { RECT cr; GetClientRect(h, &cr); OpenLayerEditor(g_startEdit, {cr.right / 2, cr.bottom - BottomBarH() - StatusH()}); }
    if (openPanel == 1) g_showLayers = true; else if (openPanel == 2) g_showQuests = true; else if (openPanel == 3) g_showHelp = true;
    ShowWindow(h, show); UpdateWindow(h);
    if (startDemo) SetDemo(true);
    if (g_set.mapImage.empty()) {   // v0.1.3: make sure the saved map style (and its water layer) is cached; downloads once, in the background
        int ms = std::clamp(g_set.mapStyle, 0, 2);
        if (ms > 0 && (!StyleCached(ms) || !g_isleWater)) StartStyleDownload(ms);
    }
    CheckClipboard(true);
    if (!shot) FirstRun();
    if (shot) {   // test hook: render, save PNG of the window, exit
        SetTimer(h, 99, 2500, nullptr);
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (shot && msg.message == WM_TIMER && msg.wParam == 99) {
            RECT r; GetWindowRect(h, &r); int W = r.right - r.left, H = r.bottom - r.top;
            HDC sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc); HBITMAP bm = CreateCompatibleBitmap(sdc, W, H); HGDIOBJ old = SelectObject(mdc, bm);
            PrintWindow(h, mdc, 2 /*PW_RENDERFULLCONTENT*/);
            Bitmap b(bm, nullptr); CLSID png{}; UINT num = 0, sz = 0; GetImageEncodersSize(&num, &sz); std::vector<BYTE> buf(sz); ImageCodecInfo* ici = (ImageCodecInfo*)buf.data(); GetImageEncoders(num, sz, ici);
            for (UINT i = 0; i < num; i++) if (wcscmp(ici[i].MimeType, L"image/png") == 0) png = ici[i].Clsid;
            b.Save(shotPath.c_str(), &png, nullptr);
            SelectObject(mdc, old); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
            DestroyWindow(h); continue;
        }
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    GdiplusShutdown(g_gdip);
    if (mutex) CloseHandle(mutex);
    return 0;
}
