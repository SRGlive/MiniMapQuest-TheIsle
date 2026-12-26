// Mini Map Quest: The Isle Edition - portable core (parser, calibration, navigation math, crypto, MQTT framing, JSON)
#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>

namespace isle {

// ---------------- coordinate parser ----------------
struct Coord { double x = 0, y = 0, z = 0; bool legacy = false; };
// Parses a whole clipboard string. Accepts Evrima "X, Y, Z" (US / EU / space-thousands locales,
// unicode minus, optional "Asset Location:" prefix, optional X= Y= Z= labels) and Legacy
// "(Lat: ..., Long: ..., Alt: ...)". Rejects anything that is not exactly one coordinate record.
bool ParseCoords(const std::wstring& text, Coord& out, std::wstring* why = nullptr);

// ---------------- calibration ----------------
struct Calibration {
    std::wstring mapName = L"Gateway";
    double minX = -607000, maxX = 509000;   // world X (cm)
    double minY = -505000, maxY = 607000;   // world Y (cm)
    double pxMinX = 0, pxMaxX = 7800;       // reference image pixels
    double pxMinY = 0, pxMaxY = 7817;
    bool swapAxes = true, invertX = false, invertY = false;
    std::wstring basemapUrl = L"https://vulnona.com/game/map/map/Gateway_v0.21.7/base/3.webp";
    std::wstring waterUrl = L"https://vulnona.com/game/map/map/Gateway_v0.21.7/water/3.webp";
    // normalized (0..1) position on the map image
    void WorldToNorm(double wx, double wy, double& nx, double& ny) const;
    void NormToWorld(double nx, double ny, double& wx, double& wy) const;
    // screen direction (unit vector, +x right, +y down) of a world movement
    void WorldDirToScreen(double dwx, double dwy, double& sx, double& sy) const;
};
bool ParseCalibration(const std::string& json, Calibration& c, std::string* err = nullptr);

// ---------------- navigation math ----------------
// Gateway: north = -X, east = +Y (verified from VulnonaMAP grid gates: letters run north->south as X grows, numbers run west->east as Y grows)
double DistanceM(double x1, double y1, double x2, double y2);           // horizontal distance in meters (cm / 100)
double BearingDeg(double fromX, double fromY, double toX, double toY);  // 0 = north, 90 = east
const wchar_t* CompassPoint(double bearingDeg);                         // 16-point compass
double EtaSeconds(double distM, double speedMps);

// ---------------- POI data ----------------
struct Poi { std::wstring name; std::string kind; double x = 0, y = 0; };
struct Zone { std::wstring name; std::string kind; double cx = 0, cy = 0; std::vector<std::pair<double,double>> pts; };
struct PoiData { std::vector<Poi> points; std::vector<Zone> zones; std::wstring attribution; };
bool ParsePois(const std::string& json, PoiData& out);

// ---------------- AI food spawn data (VulnonaMAP Gateway) ----------------
struct Spawn { std::wstring name; std::string type; std::string kind; double x = 0, y = 0; };   // kind: animal | plant | mineral
bool ParseSpawns(const std::string& json, std::vector<Spawn>& out);

// ---------------- view / marker sizing helpers (Mini-Map mode, marker sizes, numpad) ----------------
int ClampPct(int v, int lo, int hi);                       // clamp a size percentage
int StepPct(int v, int dir, int lo, int hi, int step = 10); // next/previous size step
// Marker scale factor: sizePct/100 in Fixed mode; in Track mode it also follows the zoom (relative to refScale, softly, clamped).
double MarkerFactor(int sizePct, bool trackZoom, double viewScale, double refScale);
const wchar_t* SizePresetName(int pct);                    // S / M / L / XL / custom percentage label
struct ViewState { int x = 0, y = 0, w = 760, h = 600; double scale = 0; int opacity = 92; };
// Keeps a window rect on the virtual desktop; recentres when it is fully off-screen.
ViewState ClampViewRect(ViewState v, int minW, int minH, int vx, int vy, int vw, int vh);

// ---------------- crypto (same design as Mini Map Quest multiplayer) ----------------
typedef std::vector<unsigned char> Bytes;
std::string Hex(const unsigned char* d, size_t n);
bool Sha256(const void* d, size_t n, unsigned char out[32]);
bool Pbkdf2(const std::string& pw, const std::string& salt, unsigned iters, unsigned char out[32]);
void RandomBytes(void* p, size_t n);

struct AesKey {
    void* alg = nullptr; void* key = nullptr; bool ok = false;
    bool Init(const unsigned char raw[32]);
    void Free();
    ~AesKey() { Free(); }
    AesKey() {}
    AesKey(const AesKey&) = delete; AesKey& operator=(const AesKey&) = delete;
    // sealed = 0x01 | nonce(12) | ciphertext | tag(16)
    Bytes Seal(const std::string& pt, const std::string& aad);
    bool Open(const Bytes& s, const std::string& aad, std::string& pt);
};

// Room codes: MMQ style "E-ABCD-EFGH-JKMN" (broker letter + 12 chars, 60 bits) or a custom shared phrase (6..40 chars, broker E).
struct Room {
    std::wstring code;     // normalized
    std::wstring pretty;   // dashed for display
    char broker = 'E';
    std::string topic;     // isle1/<16 hex>
    std::wstring roomId;   // short id for logs (never the code)
    AesKey key;
    bool custom = false;
};
std::wstring RoomNewCode(char broker);
std::wstring RoomPretty(const std::wstring& n);
bool RoomNormalize(const std::wstring& raw, std::wstring& norm, bool& custom, std::wstring& err);
bool RoomOpen(const std::wstring& raw, Room& r, std::wstring& err);

// ---------------- MQTT 3.1.1 framing (QoS 0) ----------------
void MqLen(Bytes& b, size_t n);
Bytes MqConnect(const std::string& cid, int keepAlive);
Bytes MqSubscribe(const std::string& topic, int pid);
Bytes MqPublish(const std::string& topic, const Bytes& payload);
Bytes MqPing();
Bytes MqDisconnect();
bool MqTake(Bytes& buf, unsigned char& hdr, Bytes& body);
bool MqParsePublish(unsigned char hdr, const Bytes& body, std::string& topic, Bytes& payload);

// ---------------- tiny JSON ----------------
struct JV {
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false; double n = 0; std::string s;
    std::vector<JV> a; std::vector<std::pair<std::string, JV>> o;
    static JV Str(const std::string& v) { JV j; j.t = STR; j.s = v; return j; }
    static JV Num(double v) { JV j; j.t = NUM; j.n = v; return j; }
    static JV Bool(bool v) { JV j; j.t = BOOL; j.b = v; return j; }
    static JV Obj() { JV j; j.t = OBJ; return j; }
    static JV Arr() { JV j; j.t = ARR; return j; }
    void set(const std::string& k, JV v) { for (auto& p : o) if (p.first == k) { p.second = std::move(v); return; } o.emplace_back(k, std::move(v)); }
    const JV* get(const std::string& k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
};
bool JsonParse(const std::string& text, JV& out);
std::string JsonDump(const JV& v);
std::string JStr(const JV& o, const char* k, const std::string& def = "");
double JNum(const JV& o, const char* k, double def = 0);
bool JBool(const JV& o, const char* k, bool def = false);

// ---------------- UTF ----------------
std::string ToUtf8(const std::wstring& w);
std::wstring FromUtf8(const std::string& s);

}  // namespace isle
