// Automated tests for Mini Map Quest: The Isle Edition core.
#include "core.h"
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <string>
#include <algorithm>

using namespace isle;
static int g_fail = 0, g_checks = 0;
static FILE* g_out = nullptr;
static void C(bool ok, const std::string& what) { g_checks++; if (!ok) g_fail++; std::string l = std::string(ok ? "PASS  " : "FAIL  ") + what + "\n"; fputs(l.c_str(), stdout); if (g_out) { fputs(l.c_str(), g_out); fflush(g_out); } }
static bool Near(double a, double b, double eps = 0.01) { return fabs(a - b) <= eps; }

static void ExpectCoord(const wchar_t* in, bool ok, double x = 0, double y = 0, double z = 0) {
    Coord c; std::wstring why; bool r = ParseCoords(in, c, &why);
    std::string label = "parse [" + ToUtf8(in) + "]";
    if (!ok) { C(!r, label + " -> rejected" + (r ? " (but parsed " + std::to_string(c.x) + ", " + std::to_string(c.y) + ", " + std::to_string(c.z) + ")" : "")); return; }
    bool good = r && Near(c.x, x, 0.002) && Near(c.y, y, 0.002) && Near(c.z, z, 0.002);
    C(good, label + (r ? " -> " + std::to_string(c.x) + ", " + std::to_string(c.y) + ", " + std::to_string(c.z) : " -> rejected (" + ToUtf8(why) + ")") + " expected " + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z));
}

int RunCoreTests(const wchar_t* outPath) {
    if (outPath) g_out = _wfopen(outPath, L"w, ccs=UTF-8");
    // ---- parser: US format
    ExpectCoord(L"-123,456.789, 123,456.789, 12,345.6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"88,879.526, 288,696.110, 21,112.882", true, 88879.526, 288696.110, 21112.882);
    ExpectCoord(L"-12,345.6, -234,567.8, 9,876.5", true, -12345.6, -234567.8, 9876.5);
    ExpectCoord(L"1,234.5,2,345.6,3,456.7", true, 1234.5, 2345.6, 3456.7);          // no spaces after separators
    ExpectCoord(L"-123456.789,-234567.891,3456.7", true, -123456.789, -234567.891, 3456.7);
    ExpectCoord(L"  -1,000.5, 2,000.25, 300  \r\n", true, -1000.5, 2000.25, 300);    // surrounding whitespace ok
    // prefix / labels / unicode minus
    ExpectCoord(L"Asset Location: -123,456.789, 123,456.789, 12,345.6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"X=-88,879.526, Y=288,696.110, Z=21,112.882", true, -88879.526, 288696.110, 21112.882);
    ExpectCoord(L"\u2212123,456.789, 123,456.789, 12,345.6", true, -123456.789, 123456.789, 12345.6);
    // EU formats
    ExpectCoord(L"-123.456,789, 123.456,789, 12.345,6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"-123 456,789, 123 456,789, 12 345,6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"-123456,789, 123456,789, 12345,6", true, -123456.789, 123456.789, 12345.6);
    // EU decimals with NO space after the separating commas are genuinely ambiguous; the game copies ", " separated values.
    ExpectCoord(L"-123.456,789; 123.456,789; 12.345,6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"-123'456.789, 123'456.789, 12'345.6", true, -123456.789, 123456.789, 12345.6);
    ExpectCoord(L"-123\u00A0456,789, 123\u00A0456,789, 12\u00A0345,6", true, -123456.789, 123456.789, 12345.6);
    // Legacy
    ExpectCoord(L"(Lat: -123,456.789 Long: 123,456.789 Alt: 12.345)", true, -123456.789, 123456.789, 12.345);
    ExpectCoord(L"Lat: 10,000.5 Long: -20,000.25 Alt: 300", true, 10000.5, -20000.25, 300);
    ExpectCoord(L"(Lat: -123.456,789 Long: 123.456,789 Alt: 12,345)", true, -123456.789, 123456.789, 12.345);
    // rejects
    ExpectCoord(L"hello world", false);
    ExpectCoord(L"", false);
    ExpectCoord(L"12, 34", false);
    ExpectCoord(L"1, 2, 3, 4", false);
    ExpectCoord(L"meet at 10, 20, 30 tomorrow", false);
    ExpectCoord(L"line1\n1, 2, 3", false);
    ExpectCoord(L"5,000,000, 0, 0", false);   // out of range
    ExpectCoord(L"https://example.com/a,b,c", false);

    // ---- calibration
    Calibration cal;
    const char* calJson = R"({"map_name":"Gateway","world_bounds":{"min_x":-607000,"max_x":509000,"min_y":-505000,"max_y":607000},"pixel_bounds":{"min_x":0,"max_x":7800,"min_y":0,"max_y":7817},"invert_y":false,"invert_x":false,"swap_axes":true})";
    std::string err; C(ParseCalibration(calJson, cal, &err), "calibration JSON loads");
    double nx, ny;
    cal.WorldToNorm(-607000, -505000, nx, ny); C(Near(nx, 0) && Near(ny, 0), "world (-607000,-505000) -> top-left (0,0)");
    cal.WorldToNorm(509000, 607000, nx, ny); C(Near(nx, 1) && Near(ny, 1), "world (509000,607000) -> bottom-right (1,1)");
    cal.WorldToNorm(0, 0, nx, ny);
    double ex = (0 + 505000.0) / 1112000.0, ey = (0 + 607000.0) / 1116000.0;
    C(Near(nx, ex, 1e-9) && Near(ny, ey, 1e-9), "origin: pixel_x from world Y, pixel_y from world X (axes swapped)");
    // compare with the documented formula in pixels of the 7800x7817 image
    double wx = 88879.526, wy = 288696.110;
    double rawX = (wx / 1000 + 607) * (7817.0 / 1116.0), rawY = (wy / 1000 + 505) * (7800.0 / 1112.0);
    cal.WorldToNorm(wx, wy, nx, ny);
    C(Near(nx * 7800, rawY, 1e-6) && Near(ny * 7817, rawX, 1e-6), "matches Isle Overlay worldToPixel formula");
    double bx, by; cal.NormToWorld(nx, ny, bx, by); C(Near(bx, wx, 1e-6) && Near(by, wy, 1e-6), "inverse transform round trip");
    cal.WorldToNorm(-400000, 0, nx, ny); double nx2, ny2; cal.WorldToNorm(-300000, 0, nx2, ny2);
    C(ny < ny2, "moving toward -X (north) moves up on the image");
    cal.WorldToNorm(0, 100000, nx2, ny2); double nx3, ny3; cal.WorldToNorm(0, 0, nx3, ny3);
    C(nx2 > nx3, "moving toward +Y (east) moves right on the image");
    // scaled to any basemap resolution: normalized coords are resolution independent
    cal.WorldToNorm(wx, wy, nx, ny); Calibration half = cal; half.pxMaxX = 3900; half.pxMaxY = 3908; double hnx, hny; half.WorldToNorm(wx, wy, hnx, hny); C(Near(nx, hnx, 1e-12) && Near(ny, hny, 1e-12), "normalized mapping independent of image resolution");

    // ---- distance / bearing
    C(Near(DistanceM(0, 0, 30000, 40000), 500), "distance 3-4-5 triangle = 500 m");
    C(Near(BearingDeg(0, 0, -10000, 0), 0), "bearing to -X = 0 deg (north)");
    C(Near(BearingDeg(0, 0, 0, 10000), 90), "bearing to +Y = 90 deg (east)");
    C(Near(BearingDeg(0, 0, 10000, 0), 180), "bearing to +X = 180 deg (south)");
    C(Near(BearingDeg(0, 0, 0, -10000), 270), "bearing to -Y = 270 deg (west)");
    C(Near(BearingDeg(0, 0, -10000, 10000), 45), "bearing north-east = 45 deg");
    C(wcscmp(CompassPoint(0), L"N") == 0 && wcscmp(CompassPoint(46), L"NE") == 0 && wcscmp(CompassPoint(350), L"N") == 0 && wcscmp(CompassPoint(225), L"SW") == 0, "16-point compass names");
    C(Near(EtaSeconds(600, 5), 120), "ETA 600 m at 5 m/s = 120 s");

    // ---- crypto
    unsigned char h[32]; Sha256("abc", 3, h); C(Hex(h, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 test vector");
    Pbkdf2("password", "salt", 1, h); C(Hex(h, 32) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b", "PBKDF2-HMAC-SHA256 test vector (1 iteration)");
    Pbkdf2("password", "salt", 2, h); C(Hex(h, 32) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43", "PBKDF2-HMAC-SHA256 test vector (2 iterations)");
    Room r1, r2, r3; std::wstring rerr, code = RoomNewCode('E');
    C(RoomOpen(code, r1, rerr) && r1.topic.rfind("isle1/", 0) == 0 && r1.topic.size() == 6 + 16, "room open, topic isle1/<16 hex> " + r1.topic);
    { std::string a = ToUtf8(r1.code); std::string t = "isle-topic-v1|" + a; Sha256(t.data(), t.size(), h); C(r1.topic == "isle1/" + Hex(h, 8), "topic = isle1/ + SHA-256('isle-topic-v1|' + code)"); }
    C(r1.topic.find(ToUtf8(r1.code.substr(1))) == std::string::npos, "room code does not appear in the topic");
    std::wstring messy = RoomPretty(code); for (auto& c : messy) c = towlower(c); messy.insert(3, L" ");
    C(RoomOpen(messy, r2, rerr) && r2.topic == r1.topic && r2.roomId == r1.roomId, "same code typed lower-case with spaces/dashes -> same topic");
    // same key: decrypt across the two openings
    std::string msg = "{\"type\":\"pos\",\"x\":-12345.6,\"y\":288696.1}";
    Bytes s = r1.key.Seal(msg, "p"); std::string out;
    C(s.size() == msg.size() + 29 && s[0] == 1, "sealed format 0x01 | nonce(12) | ciphertext | tag(16)");
    C(r2.key.Open(s, "p", out) && out == msg, "AES-256-GCM seal/open round trip (same room typed differently)");
    C(std::search(s.begin(), s.end(), msg.begin(), msg.end(), [](unsigned char a, char b) { return a == (unsigned char)b; }) == s.end(), "ciphertext does not contain the plaintext");
    Bytes tp = s; tp[20] ^= 1; C(!r1.key.Open(tp, "p", out), "tampered ciphertext rejected");
    Bytes tg = s; tg.back() ^= 1; C(!r1.key.Open(tg, "p", out), "tampered tag rejected");
    C(!r1.key.Open(s, "t", out), "message replayed onto another channel rejected (AAD)");
    C(RoomOpen(RoomNewCode('H'), r3, rerr) && r3.topic != r1.topic && r3.broker == 'H', "another code -> another topic; H = HiveMQ");
    C(!r3.key.Open(s, "p", out), "another room's key cannot decrypt");
    Bytes s2 = r1.key.Seal(msg, "p"); C(s2 != s, "same text encrypts differently each time (random nonce)");
    Room rc; C(RoomOpen(L"Rex Pack 2026", rc, rerr) && rc.custom && rc.broker == 'E', "custom shared phrase accepted");
    Room rc2; C(RoomOpen(L"  rex   pack 2026 ", rc2, rerr) && rc2.topic == rc.topic, "custom phrase normalized (case/spaces)");
    C(rc2.key.Open(s, "p", out) == false, "custom phrase room cannot read generated-code room");
    std::wstring n; bool cu; C(!RoomNormalize(L"abc", n, cu, rerr), "too-short custom phrase rejected");
    C(!RoomNormalize(L"", n, cu, rerr), "empty code rejected");
    // MQTT framing
    Bytes lb; MqLen(lb, 321); C(lb.size() == 2 && lb[0] == 0xC1 && lb[1] == 0x02, "MQTT remaining-length encoding");
    std::string fullTopic = r1.topic + "/p";
    Bytes pk = MqPublish(fullTopic, s), buf(pk.begin(), pk.begin() + 5); unsigned char hd; Bytes body; std::string tpc; Bytes pl;
    C(!MqTake(buf, hd, body), "partial MQTT packet waits for the rest");
    buf.insert(buf.end(), pk.begin() + 5, pk.end()); buf.push_back(0xD0); buf.push_back(0);
    C(MqTake(buf, hd, body) && MqParsePublish(hd, body, tpc, pl) && tpc == fullTopic && pl == s, "MQTT publish frame round trip");
    C(MqTake(buf, hd, body) && hd == 0xD0, "following PINGRESP frame parsed");
    std::string opened; C(r1.key.Open(pl, "p", opened) && opened == msg, "MQTT payload decrypts after framing round trip");
    // JSON
    JV j; C(JsonParse("{\"type\":\"pos\",\"name\":\"R\\u00e9x\",\"x\":1.5,\"ok\":true,\"a\":[1,2]}", j) && JStr(j, "type") == "pos" && Near(JNum(j, "x"), 1.5) && JBool(j, "ok") && j.get("a")->a.size() == 2, "JSON parse");
    JV again; C(JsonParse(JsonDump(j), again) && JStr(again, "name") == JStr(j, "name"), "JSON dump/parse round trip");

    // ---- v1.1: marker sizing, Mini-Map view rects, spawn data ----
    C(ClampPct(10, 40, 300) == 40 && ClampPct(999, 40, 300) == 300 && ClampPct(130, 40, 300) == 130, "size percent clamp (40..300)");
    C(StepPct(100, 1, 40, 300) == 110 && StepPct(100, -1, 40, 300) == 90 && StepPct(105, -1, 40, 300) == 100, "marker size steps up/down by 10%");
    C(StepPct(40, -1, 40, 300) == 40 && StepPct(300, 1, 40, 300) == 300, "marker size steps stop at limits");
    C(Near(MarkerFactor(100, false, 0.5, 0.1), 1.0) && Near(MarkerFactor(140, false, 0.5, 0.1), 1.4), "Fixed mode: marker factor = size only, ignores zoom");
    C(MarkerFactor(100, true, 0.8, 0.1) > MarkerFactor(100, true, 0.1, 0.1) && Near(MarkerFactor(100, true, 0.1, 0.1), 1.0), "Track mode: markers grow as the map zooms in");
    C(Near(MarkerFactor(100, true, 100.0, 0.1), 2.5) && Near(MarkerFactor(100, true, 0.0001, 0.1), 0.6), "Track mode: zoom scaling is clamped (0.6x..2.5x)");
    C(std::wstring(SizePresetName(70)) == L"S" && std::wstring(SizePresetName(100)) == L"M" && std::wstring(SizePresetName(140)) == L"L" && std::wstring(SizePresetName(190)) == L"XL", "size preset names S/M/L/XL");
    { ViewState v; v.x = 5000; v.y = 4000; v.w = 340; v.h = 340; ViewState c = ClampViewRect(v, 200, 180, 0, 0, 1920, 1080);
      C(c.x >= 0 && c.y >= 0 && c.x + c.w <= 1920 && c.y + c.h <= 1080, "mini rect fully off-screen is brought back onto the desktop");
      ViewState ok; ok.x = 1500; ok.y = 700; ok.w = 340; ok.h = 340; ViewState c2 = ClampViewRect(ok, 200, 180, 0, 0, 1920, 1080);
      C(c2.x == 1500 && c2.y == 700 && c2.w == 340 && c2.h == 340, "mini rect already on screen is kept (separate saved position/size)");
      ViewState tiny; tiny.x = 10; tiny.y = 10; tiny.w = 50; tiny.h = 40; ViewState c3 = ClampViewRect(tiny, 200, 180, 0, 0, 1920, 1080);
      C(c3.w == 200 && c3.h == 180, "mini rect respects the minimum size");
      ViewState neg; neg.x = -1900; neg.y = 100; neg.w = 400; neg.h = 300; ViewState c4 = ClampViewRect(neg, 200, 180, -1920, 0, 3840, 1080);
      C(c4.x == -1900 && c4.y == 100, "mini rect on a left secondary monitor is kept"); }
    { std::vector<Spawn> sp; const char* js = "{\"spawns\":[{\"name\":\"Boar\",\"type\":\"Boar\",\"kind\":\"animal\",\"x\":-373000,\"y\":-71000},{\"name\":\"Melon\",\"type\":\"Melon\",\"kind\":\"plant\",\"x\":1000,\"y\":2000}]}";
      C(ParseSpawns(js, sp) && sp.size() == 2 && sp[0].kind == "animal" && sp[0].x == -373000 && sp[1].name == L"Melon", "spawn data parser");
      C(!ParseSpawns("not json", sp), "spawn data parser rejects garbage"); }

    std::string sum = "\n" + std::to_string(g_checks - g_fail) + "/" + std::to_string(g_checks) + " checks passed, " + std::to_string(g_fail) + " failed\n";
    fputs(sum.c_str(), stdout); if (g_out) { fputs(sum.c_str(), g_out); fclose(g_out); }
    return g_fail; }
