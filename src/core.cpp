// Mini Map Quest: The Isle Edition - portable core implementation
#include "core.h"
#include <windows.h>
#include <bcrypt.h>
#include <cmath>
#include <cwctype>
#include <cstring>
#include <cstdlib>
#include <algorithm>

namespace isle {

std::string ToUtf8(const std::wstring& w) { if (w.empty()) return ""; int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
std::wstring FromUtf8(const std::string& s) { if (s.empty()) return L""; int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }

// ================================================================ coordinate parser
static bool IsSpaceCh(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\u00A0' || c == L'\u202F' || c == L'\u2009'; }
static bool IsThouCh(wchar_t c) { return IsSpaceCh(c) || c == L'\'' || c == L'\u2019'; }

static std::wstring TrimWs(const std::wstring& s) { size_t a = 0, b = s.size(); while (a < b && (iswspace(s[a]) || IsSpaceCh(s[a]) || s[a] == L'\uFEFF' || s[a] == L'\u200B')) a++; while (b > a && (iswspace(s[b - 1]) || IsSpaceCh(s[b - 1]) || s[b - 1] == L'\u200B')) b--; return s.substr(a, b - a); }

static bool StartsWithI(const std::wstring& s, const wchar_t* p) { size_t n = wcslen(p); if (s.size() < n) return false; for (size_t i = 0; i < n; i++) if (towlower(s[i]) != towlower(p[i])) return false; return true; }

// scan one number token starting at i; returns false if no number there
static bool ScanNumber(const std::wstring& s, size_t& i, std::wstring& tok, bool spacedSeps) {
    size_t st = i;
    if (i < s.size() && (s[i] == L'-' || s[i] == L'+' || s[i] == L'\u2212' || s[i] == L'\u2013')) i++;
    if (i >= s.size() || !iswdigit(s[i])) { i = st; return false; }
    bool seenDot = false, seenComma = false;
    while (i < s.size()) {
        wchar_t c = s[i];
        if (iswdigit(c)) { i++; continue; }
        if (c == L'.') { seenDot = true; i++; continue; }
        if (c == L',') {
            bool nextDigit = i + 1 < s.size() && iswdigit(s[i + 1]);
            if (!nextDigit) break;                       // ", " or trailing comma -> separator / end
            if (spacedSeps) { i++; continue; }           // every ","+digit is inside the number
            if (seenDot) break;                          // US style: after the decimal dot a comma separates numbers
            if (seenComma) { i++; continue; }            // second comma inside a number can only be thousands
            // first comma, no dot yet: "12,345.6" (thousands) vs "12345.6,123" / "12,5,3" (separator)
            size_t j = i + 1, nd = 0; while (j < s.size() && iswdigit(s[j])) { j++; nd++; }
            bool followedByCommaDigit = j < s.size() && s[j] == L',' && j + 1 < s.size() && iswdigit(s[j + 1]);
            bool followedByDot = j < s.size() && s[j] == L'.';
            if (nd == 3 && (followedByCommaDigit || followedByDot)) { seenComma = true; i++; continue; }
            if (nd == 3 && !(j < s.size() && (s[j] == L';' || s[j] == L'|'))) {
                // "12,345" could be thousands or a separator; thousands groups are followed by end or separator later
                // if the rest of the string still has to supply more numbers, prefer thousands only when followed by space-less end
            }
            break;                                       // treat as separator
        }
        if (IsThouCh(c)) {
            size_t j = i; while (j < s.size() && IsSpaceCh(s[j])) j++;
            if ((c == L'\'' || c == L'\u2019') ? (i + 1 < s.size() && iswdigit(s[i + 1])) : (j == i + 1 && j < s.size() && iswdigit(s[j]))) { i++; continue; }
            break;
        }
        break;
    }
    tok = s.substr(st, i - st);
    while (!tok.empty() && (tok.back() == L'.' || tok.back() == L',')) { tok.pop_back(); i--; }
    return true;
}

enum DecStyle { DEC_UNKNOWN, DEC_DOT, DEC_COMMA };

static DecStyle TokenDecStyle(const std::wstring& t) {
    size_t ld = t.rfind(L'.'), lc = t.rfind(L',');
    int nd = (int)std::count(t.begin(), t.end(), L'.'), nc = (int)std::count(t.begin(), t.end(), L',');
    if (nd && nc) return ld > lc ? DEC_DOT : DEC_COMMA;
    if (nd > 1) return DEC_COMMA;
    if (nc > 1) return DEC_DOT;
    if (nc == 1) { std::wstring tail = t.substr(lc + 1); return tail.size() == 3 ? DEC_UNKNOWN : DEC_COMMA; }
    return DEC_UNKNOWN;
}

static bool TokenToDouble(const std::wstring& tok, DecStyle line, double& out) {
    std::wstring t;
    for (wchar_t c : tok) { if (IsThouCh(c)) continue; if (c == L'\u2212' || c == L'\u2013') c = L'-'; t += c; }
    if (t.empty()) return false;
    DecStyle st = TokenDecStyle(t);
    if (st == DEC_UNKNOWN) st = line;
    std::wstring r;
    for (size_t i = 0; i < t.size(); i++) {
        wchar_t c = t[i];
        if (c == L'.' || c == L',') { bool isDec = (st == DEC_COMMA) ? (c == L',') : (c == L'.'); if (isDec) r += L'.'; continue; }
        r += c;
    }
    if (r.empty() || r == L"-" || r == L"+") return false;
    wchar_t* end = nullptr; out = wcstod(r.c_str(), &end);
    return end && *end == 0 && std::isfinite(out);
}

static bool Valid(double x, double y, double z) { return fabs(x) <= 2000000 && fabs(y) <= 2000000 && fabs(z) <= 2000000; }

bool ParseCoords(const std::wstring& text, Coord& out, std::wstring* why) {
    auto fail = [&](const wchar_t* w) { if (why) *why = w; return false; };
    if (text.size() > 600) return fail(L"too long");
    std::wstring s = TrimWs(text);
    if (s.empty()) return fail(L"empty");
    for (wchar_t c : s) if (c == L'\n' || c == L'\r') return fail(L"more than one line");
    if (s.size() > 256) return fail(L"too long");
    for (const wchar_t* p : {L"asset location", L"location", L"coordinates", L"coords"}) {
        if (StartsWithI(s, p)) { std::wstring rest = TrimWs(s.substr(wcslen(p))); if (!rest.empty() && (rest[0] == L':' || rest[0] == L'=')) { s = TrimWs(rest.substr(1)); break; } }
    }
    if (s.size() >= 2 && ((s.front() == L'(' && s.back() == L')') || (s.front() == L'[' && s.back() == L']'))) s = TrimWs(s.substr(1, s.size() - 2));
    std::wstring low = s; for (auto& c : low) c = towlower(c);
    std::vector<std::wstring> toks;
    size_t lat = low.find(L"lat"), lng = low.find(L"long"), alt = low.find(L"alt");
    bool legacy = lat != std::wstring::npos && lng != std::wstring::npos && lat < lng;
    if (legacy) {
        auto after = [&](size_t kw, size_t kwlen, std::wstring& tok) {
            size_t i = kw + kwlen; while (i < s.size() && (s[i] == L'.' || IsSpaceCh(s[i]))) i++;
            if (i < s.size() && (s[i] == L':' || s[i] == L'=')) i++;
            while (i < s.size() && IsSpaceCh(s[i])) i++;
            return ScanNumber(s, i, tok, true);
        };
        std::wstring a, b, c = L"0";
        if (!after(lat, 3, a)) return fail(L"legacy lat");
        if (!after(lng, 4, b)) return fail(L"legacy long");
        if (alt != std::wstring::npos && alt > lng) { if (!after(alt, 3, c)) return fail(L"legacy alt"); }
        toks = {a, b, c};
    } else {
        bool spacedSeps = false;
        for (size_t k = 0; k + 1 < s.size(); k++) if ((s[k] == L',' || s[k] == L';') && IsSpaceCh(s[k + 1])) spacedSeps = true;
        for (size_t k = 0; k + 1 < s.size(); k++) if (IsSpaceCh(s[k]) && (s[k + 1] == L',' || s[k + 1] == L';')) spacedSeps = true;
        if (s.find(L';') != std::wstring::npos || s.find(L'|') != std::wstring::npos) spacedSeps = true;
        size_t i = 0;
        for (int k = 0; k < 3; k++) {
            while (i < s.size() && IsSpaceCh(s[i])) i++;
            if (i < s.size() && iswalpha(s[i])) {
                size_t j = i; while (j < s.size() && iswalpha(s[j])) j++;
                std::wstring lab = low.substr(i, j - i);
                if (lab == L"x" || lab == L"y" || lab == L"z") {
                    while (j < s.size() && IsSpaceCh(s[j])) j++;
                    if (j < s.size() && (s[j] == L'=' || s[j] == L':')) { j++; while (j < s.size() && IsSpaceCh(s[j])) j++; i = j; }
                    else return fail(L"unexpected word");
                } else return fail(L"unexpected word");
            }
            std::wstring tok;
            if (!ScanNumber(s, i, tok, spacedSeps)) return fail(L"expected a number");
            toks.push_back(tok);
            while (i < s.size() && IsSpaceCh(s[i])) i++;
            if (k < 2) {
                if (i < s.size() && (s[i] == L',' || s[i] == L';' || s[i] == L'|')) { i++; continue; }
                return fail(L"missing separator");
            }
        }
        while (i < s.size() && IsSpaceCh(s[i])) i++;
        if (i != s.size()) return fail(L"trailing text");
    }
    DecStyle line = DEC_UNKNOWN;
    for (auto& t : toks) { DecStyle d = TokenDecStyle(t); if (d != DEC_UNKNOWN) { line = d; break; } }
    double v[3];
    for (int k = 0; k < 3; k++) if (!TokenToDouble(toks[k], line, v[k])) return fail(L"bad number");
    if (!Valid(v[0], v[1], v[2])) return fail(L"out of range");
    out.x = v[0]; out.y = v[1]; out.z = v[2]; out.legacy = legacy;
    return true;
}

// ================================================================ calibration
void Calibration::WorldToNorm(double wx, double wy, double& nx, double& ny) const {
    double rx = (wx - minX) / (maxX - minX);
    double ry = (wy - minY) / (maxY - minY);
    double hx = swapAxes ? ry : rx, vy = swapAxes ? rx : ry;
    if (invertX) hx = 1 - hx;
    if (invertY) vy = 1 - vy;
    nx = hx; ny = vy;
}
void Calibration::NormToWorld(double nx, double ny, double& wx, double& wy) const {
    double hx = nx, vy = ny;
    if (invertX) hx = 1 - hx;
    if (invertY) vy = 1 - vy;
    double rx = swapAxes ? vy : hx, ry = swapAxes ? hx : vy;
    wx = minX + rx * (maxX - minX);
    wy = minY + ry * (maxY - minY);
}
void Calibration::WorldDirToScreen(double dwx, double dwy, double& sx, double& sy) const {
    double ax, ay, bx, by;
    WorldToNorm(0, 0, ax, ay); WorldToNorm(dwx, dwy, bx, by);
    sx = bx - ax; sy = by - ay; double l = sqrt(sx * sx + sy * sy); if (l > 0) { sx /= l; sy /= l; }
}

// ================================================================ navigation
double DistanceM(double x1, double y1, double x2, double y2) { return sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)) / 100.0; }
double BearingDeg(double fromX, double fromY, double toX, double toY) {
    double north = -(toX - fromX), east = (toY - fromY);
    if (north == 0 && east == 0) return 0;
    double d = atan2(east, north) * 180.0 / 3.14159265358979323846;
    if (d < 0) d += 360;
    return d;
}
const wchar_t* CompassPoint(double b) {
    static const wchar_t* P[16] = {L"N", L"NNE", L"NE", L"ENE", L"E", L"ESE", L"SE", L"SSE", L"S", L"SSW", L"SW", L"WSW", L"W", L"WNW", L"NW", L"NNW"};
    int i = (int)floor(fmod(b + 360.0, 360.0) / 22.5 + 0.5) % 16; return P[i];
}
double EtaSeconds(double distM, double speedMps) { return speedMps > 0.05 ? distM / speedMps : -1; }

// ================================================================ crypto
std::string Hex(const unsigned char* d, size_t n) { static const char* H = "0123456789abcdef"; std::string s; for (size_t i = 0; i < n; i++) { s += H[d[i] >> 4]; s += H[d[i] & 15]; } return s; }
bool Sha256(const void* d, size_t n, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; bool ok = false;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) == 0) { ok = BCryptHashData(h, (PUCHAR)d, (ULONG)n, 0) == 0 && BCryptFinishHash(h, out, 32, 0) == 0; BCryptDestroyHash(h); }
        BCryptCloseAlgorithmProvider(a, 0); }
    return ok; }
bool Pbkdf2(const std::string& pw, const std::string& salt, unsigned iters, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a = nullptr; if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) return false;
    bool ok = BCryptDeriveKeyPBKDF2(a, (PUCHAR)pw.data(), (ULONG)pw.size(), (PUCHAR)salt.data(), (ULONG)salt.size(), iters, out, 32, 0) == 0; BCryptCloseAlgorithmProvider(a, 0); return ok; }
void RandomBytes(void* p, size_t n) { BCryptGenRandom(nullptr, (PUCHAR)p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }

bool AesKey::Init(const unsigned char raw[32]) {
    Free(); BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;
    alg = a;
    if (BCryptSetProperty(a, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) != 0) return false;
    if (BCryptGenerateSymmetricKey(a, &k, nullptr, 0, (PUCHAR)raw, 32, 0) != 0) return false;
    key = k; ok = true; return true; }
void AesKey::Free() { if (key) BCryptDestroyKey((BCRYPT_KEY_HANDLE)key); if (alg) BCryptCloseAlgorithmProvider((BCRYPT_ALG_HANDLE)alg, 0); key = nullptr; alg = nullptr; ok = false; }
Bytes AesKey::Seal(const std::string& pt, const std::string& aad) {
    Bytes o(1 + 12 + pt.size() + 16); o[0] = 1; RandomBytes(&o[1], 12);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = &o[1]; ai.cbNonce = 12; ai.pbTag = &o[13 + pt.size()]; ai.cbTag = 16;
    ai.pbAuthData = (PUCHAR)aad.data(); ai.cbAuthData = (ULONG)aad.size(); ULONG got = 0;
    if (!ok || BCryptEncrypt((BCRYPT_KEY_HANDLE)key, (PUCHAR)pt.data(), (ULONG)pt.size(), &ai, nullptr, 0, pt.empty() ? nullptr : &o[13], (ULONG)pt.size(), &got, 0) != 0) return {};
    return o; }
bool AesKey::Open(const Bytes& s, const std::string& aad, std::string& pt) {
    if (!ok || s.size() < 29 || s[0] != 1) return false; size_t n = s.size() - 29; pt.assign(n, '\0');
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = (PUCHAR)&s[1]; ai.cbNonce = 12; ai.pbTag = (PUCHAR)&s[13 + n]; ai.cbTag = 16;
    ai.pbAuthData = (PUCHAR)aad.data(); ai.cbAuthData = (ULONG)aad.size(); ULONG got = 0;
    return BCryptDecrypt((BCRYPT_KEY_HANDLE)key, n ? (PUCHAR)&s[13] : nullptr, (ULONG)n, &ai, nullptr, 0, n ? (PUCHAR)&pt[0] : nullptr, (ULONG)n, &got, 0) == 0; }

static const char* NALPHA = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
std::wstring RoomNewCode(char broker) { unsigned char r[12]; RandomBytes(r, 12); std::wstring c(1, (wchar_t)broker); for (int i = 0; i < 12; i++) c += (wchar_t)NALPHA[r[i] & 31]; return c; }
std::wstring RoomPretty(const std::wstring& n) { return n.size() == 13 && (n[0] == L'E' || n[0] == L'H') ? n.substr(0, 1) + L"-" + n.substr(1, 4) + L"-" + n.substr(5, 4) + L"-" + n.substr(9, 4) : n; }
bool RoomNormalize(const std::wstring& raw, std::wstring& norm, bool& custom, std::wstring& err) {
    norm.clear(); custom = false;
    std::wstring t = TrimWs(raw);
    std::wstring compact; for (wchar_t c : t) { if (c == L'-' || c == L' ' || c == L'\t') continue; compact += towupper(c); }
    std::wstring mmq = compact; for (auto& c : mmq) if (c == L'O') c = L'0';
    bool mmqLike = mmq.size() == 13 && (mmq[0] == L'E' || mmq[0] == L'H');
    if (mmqLike) {
        bool okAlpha = true; for (size_t i = 1; i < 13; i++) if (mmq[i] > 127 || !strchr(NALPHA, (char)mmq[i])) okAlpha = false;
        if (okAlpha) { norm = mmq; return true; }
    }
    // custom shared phrase: keep inner spaces as single spaces, upper-case, 6..40 chars
    std::wstring c; bool sp = false;
    for (wchar_t ch : t) { if (iswspace(ch)) { sp = true; continue; } if (sp && !c.empty()) c += L' '; sp = false; c += towupper(ch); }
    if (c.size() < 6) { err = L"Use a generated code like E-ABCD-EFGH-JKMN, or a shared phrase of at least 6 characters."; return false; }
    if (c.size() > 40) { err = L"That phrase is too long (max 40 characters)."; return false; }
    for (wchar_t ch : c) if (ch < 32) { err = L"That phrase has an unsupported character."; return false; }
    norm = c; custom = true; return true; }
bool RoomOpen(const std::wstring& raw, Room& r, std::wstring& err) {
    std::wstring n; bool custom = false; if (!RoomNormalize(raw, n, custom, err)) return false;
    std::string a = ToUtf8(n); unsigned char h[32], k[32];
    std::string t = "isle-topic-v1|" + a; Sha256(t.data(), t.size(), h); r.topic = "isle1/" + Hex(h, 8);
    std::string ri = "isle-room-v1|" + a; Sha256(ri.data(), ri.size(), h); r.roomId = FromUtf8(Hex(h, 6));
    if (!Pbkdf2(a, "isle-key-v1", 100000, k) || !r.key.Init(k)) { err = L"Windows crypto (BCrypt) failed."; SecureZeroMemory(k, 32); return false; }
    SecureZeroMemory(k, 32); r.code = n; r.pretty = custom ? n : RoomPretty(n); r.broker = custom ? 'E' : (char)n[0]; r.custom = custom; return true; }

// ================================================================ MQTT
void MqLen(Bytes& b, size_t n) { do { unsigned char c = n % 128; n /= 128; if (n) c |= 128; b.push_back(c); } while (n); }
static void MqStr(Bytes& b, const std::string& s) { b.push_back((unsigned char)(s.size() >> 8)); b.push_back((unsigned char)(s.size() & 255)); b.insert(b.end(), s.begin(), s.end()); }
static Bytes MqPack(unsigned char hdr, const Bytes& body) { Bytes p; p.push_back(hdr); MqLen(p, body.size()); p.insert(p.end(), body.begin(), body.end()); return p; }
Bytes MqConnect(const std::string& cid, int keepAlive) { Bytes b; MqStr(b, "MQTT"); b.push_back(4); b.push_back(2); b.push_back((unsigned char)(keepAlive >> 8)); b.push_back((unsigned char)keepAlive); MqStr(b, cid); return MqPack(0x10, b); }
Bytes MqSubscribe(const std::string& topic, int pid) { Bytes b; b.push_back((unsigned char)(pid >> 8)); b.push_back((unsigned char)pid); MqStr(b, topic); b.push_back(0); return MqPack(0x82, b); }
Bytes MqPublish(const std::string& topic, const Bytes& payload) { Bytes b; MqStr(b, topic); b.insert(b.end(), payload.begin(), payload.end()); return MqPack(0x30, b); }
Bytes MqPing() { return Bytes{0xC0, 0x00}; }
Bytes MqDisconnect() { return Bytes{0xE0, 0x00}; }
bool MqTake(Bytes& buf, unsigned char& hdr, Bytes& body) {
    if (buf.size() < 2) return false; size_t n = 0, mul = 1, i = 1;
    for (;; i++) { if (i >= buf.size() || i > 4) return false; n += (buf[i] & 127) * mul; mul *= 128; if (!(buf[i] & 128)) break; }
    if (buf.size() < i + 1 + n) return false; hdr = buf[0]; body.assign(buf.begin() + i + 1, buf.begin() + i + 1 + n); buf.erase(buf.begin(), buf.begin() + i + 1 + n); return true; }
bool MqParsePublish(unsigned char hdr, const Bytes& body, std::string& topic, Bytes& payload) {
    if ((hdr & 0xF0) != 0x30 || body.size() < 2) return false; size_t tl = (body[0] << 8) | body[1]; if (body.size() < 2 + tl) return false;
    topic.assign(body.begin() + 2, body.begin() + 2 + tl); size_t p = 2 + tl; if ((hdr & 6) != 0) p += 2; if (p > body.size()) return false; payload.assign(body.begin() + p, body.end()); return true; }

// ================================================================ JSON
static void SkipWs(const std::string& s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
static bool ParseVal(const std::string& s, size_t& i, JV& v, int depth);
static void Utf8Append(std::string& o, unsigned cp) { if (cp < 0x80) o += (char)cp; else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); } else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); } else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 63)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); } }
static bool ParseStr(const std::string& s, size_t& i, std::string& out) {
    if (i >= s.size() || s[i] != '"') return false; i++;
    while (i < s.size()) {
        unsigned char c = s[i++];
        if (c == '"') return true;
        if (c == '\\') {
            if (i >= s.size()) return false; char e = s[i++];
            switch (e) { case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break; case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break; case 'r': out += '\r'; break; case 't': out += '\t'; break;
            case 'u': { if (i + 4 > s.size()) return false; unsigned cp = (unsigned)strtoul(s.substr(i, 4).c_str(), nullptr, 16); i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') { unsigned lo = (unsigned)strtoul(s.substr(i + 2, 4).c_str(), nullptr, 16); if (lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); i += 6; } }
                Utf8Append(out, cp); break; }
            default: return false; }
        } else out += (char)c;
    }
    return false; }
static bool ParseVal(const std::string& s, size_t& i, JV& v, int depth) {
    if (depth > 64) return false; SkipWs(s, i); if (i >= s.size()) return false; char c = s[i];
    if (c == '"') { v = JV(); v.t = JV::STR; return ParseStr(s, i, v.s); }
    if (c == '{') { i++; v = JV::Obj(); SkipWs(s, i); if (i < s.size() && s[i] == '}') { i++; return true; }
        for (;;) { SkipWs(s, i); std::string k; if (!ParseStr(s, i, k)) return false; SkipWs(s, i); if (i >= s.size() || s[i] != ':') return false; i++; JV e; if (!ParseVal(s, i, e, depth + 1)) return false; v.o.emplace_back(k, std::move(e)); SkipWs(s, i); if (i < s.size() && s[i] == ',') { i++; continue; } if (i < s.size() && s[i] == '}') { i++; return true; } return false; } }
    if (c == '[') { i++; v = JV::Arr(); SkipWs(s, i); if (i < s.size() && s[i] == ']') { i++; return true; }
        for (;;) { JV e; if (!ParseVal(s, i, e, depth + 1)) return false; v.a.push_back(std::move(e)); SkipWs(s, i); if (i < s.size() && s[i] == ',') { i++; continue; } if (i < s.size() && s[i] == ']') { i++; return true; } return false; } }
    if (s.compare(i, 4, "true") == 0) { i += 4; v = JV::Bool(true); return true; }
    if (s.compare(i, 5, "false") == 0) { i += 5; v = JV::Bool(false); return true; }
    if (s.compare(i, 4, "null") == 0) { i += 4; v = JV(); return true; }
    char* end = nullptr; double d = strtod(s.c_str() + i, &end); if (end == s.c_str() + i) return false; i = end - s.c_str(); v = JV::Num(d); return true; }
bool JsonParse(const std::string& text, JV& out) { std::string s = text; if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s = s.substr(3); size_t i = 0; if (!ParseVal(s, i, out, 0)) return false; SkipWs(s, i); return i == s.size(); }
static void DumpStr(const std::string& s, std::string& o) { o += '"'; for (unsigned char c : s) { switch (c) { case '"': o += "\\\""; break; case '\\': o += "\\\\"; break; case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break; default: if (c < 32) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; } else o += (char)c; } } o += '"'; }
static void DumpVal(const JV& v, std::string& o) {
    char b[40];
    switch (v.t) {
    case JV::NUL: o += "null"; break;
    case JV::BOOL: o += v.b ? "true" : "false"; break;
    case JV::NUM: if (v.n == floor(v.n) && fabs(v.n) < 1e15) snprintf(b, 40, "%lld", (long long)v.n); else snprintf(b, 40, "%.6g", v.n); o += b; break;
    case JV::STR: DumpStr(v.s, o); break;
    case JV::ARR: o += '['; for (size_t i = 0; i < v.a.size(); i++) { if (i) o += ','; DumpVal(v.a[i], o); } o += ']'; break;
    case JV::OBJ: o += '{'; for (size_t i = 0; i < v.o.size(); i++) { if (i) o += ','; DumpStr(v.o[i].first, o); o += ':'; DumpVal(v.o[i].second, o); } o += '}'; break;
    } }
std::string JsonDump(const JV& v) { std::string o; DumpVal(v, o); return o; }
std::string JStr(const JV& o, const char* k, const std::string& def) { const JV* v = o.get(k); return v && v->t == JV::STR ? v->s : def; }
double JNum(const JV& o, const char* k, double def) { const JV* v = o.get(k); return v && v->t == JV::NUM ? v->n : def; }
bool JBool(const JV& o, const char* k, bool def) { const JV* v = o.get(k); return v && v->t == JV::BOOL ? v->b : def; }

// ================================================================ calibration / poi files
bool ParseCalibration(const std::string& json, Calibration& c, std::string* err) {
    JV j; if (!JsonParse(json, j) || j.t != JV::OBJ) { if (err) *err = "not valid JSON"; return false; }
    Calibration n;
    const JV* wb = j.get("world_bounds"); const JV* pb = j.get("pixel_bounds");
    if (!wb || !pb) { if (err) *err = "missing world_bounds or pixel_bounds"; return false; }
    n.minX = JNum(*wb, "min_x", n.minX); n.maxX = JNum(*wb, "max_x", n.maxX); n.minY = JNum(*wb, "min_y", n.minY); n.maxY = JNum(*wb, "max_y", n.maxY);
    n.pxMinX = JNum(*pb, "min_x", 0); n.pxMaxX = JNum(*pb, "max_x", 1); n.pxMinY = JNum(*pb, "min_y", 0); n.pxMaxY = JNum(*pb, "max_y", 1);
    n.swapAxes = JBool(j, "swap_axes", false); n.invertX = JBool(j, "invert_x", false); n.invertY = JBool(j, "invert_y", false);
    n.mapName = FromUtf8(JStr(j, "map_name", "Custom"));
    n.basemapUrl = FromUtf8(JStr(j, "basemap_url", "")); n.waterUrl = FromUtf8(JStr(j, "water_overlay_url", ""));
    if (n.minX == n.maxX || n.minY == n.maxY) { if (err) *err = "world bounds have zero size"; return false; }
    c = n; return true; }

bool ParsePois(const std::string& json, PoiData& out) {
    JV j; if (!JsonParse(json, j) || j.t != JV::OBJ) return false;
    out = PoiData(); out.attribution = FromUtf8(JStr(j, "attribution"));
    if (const JV* p = j.get("points"); p && p->t == JV::ARR) for (auto& e : p->a) { Poi q; q.name = FromUtf8(JStr(e, "name")); q.kind = JStr(e, "kind", "location"); q.x = JNum(e, "x"); q.y = JNum(e, "y"); out.points.push_back(q); }
    if (const JV* z = j.get("zones"); z && z->t == JV::ARR) for (auto& e : z->a) { Zone q; q.name = FromUtf8(JStr(e, "name")); q.kind = JStr(e, "kind", "migration"); q.cx = JNum(e, "cx"); q.cy = JNum(e, "cy");
        if (const JV* pts = e.get("pts"); pts && pts->t == JV::ARR) for (auto& p : pts->a) if (p.t == JV::ARR && p.a.size() >= 2) q.pts.emplace_back(p.a[0].n, p.a[1].n);
        out.zones.push_back(q); }
    return true; }


bool ParseSpawns(const std::string& json, std::vector<Spawn>& out) {
    JV j; if (!JsonParse(json, j) || j.t != JV::OBJ) return false;
    out.clear();
    if (const JV* p = j.get("spawns"); p && p->t == JV::ARR) for (auto& e : p->a) { Spawn q; q.name = FromUtf8(JStr(e, "name")); q.type = JStr(e, "type"); q.kind = JStr(e, "kind", "plant"); q.x = JNum(e, "x"); q.y = JNum(e, "y"); out.push_back(q); }
    return true; }

int ClampPct(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
int StepPct(int v, int dir, int lo, int hi, int step) {
    if (step <= 0) step = 10;
    int n;
    if (dir > 0) n = (v / step + 1) * step;
    else { n = (v / step) * step; if (n == v) n = v - step; }
    return ClampPct(n, lo, hi); }
double MarkerFactor(int sizePct, bool trackZoom, double viewScale, double refScale) {
    double f = ClampPct(sizePct, 40, 300) / 100.0;
    if (trackZoom && refScale > 0 && viewScale > 0) {
        double z = pow(viewScale / refScale, 0.35);
        if (z < 0.6) z = 0.6; if (z > 2.5) z = 2.5;
        f *= z;
    }
    return f; }
const wchar_t* SizePresetName(int pct) {
    switch (pct) { case 70: return L"S"; case 100: return L"M"; case 140: return L"L"; case 190: return L"XL"; }
    return L"custom"; }
ViewState ClampViewRect(ViewState v, int minW, int minH, int vx, int vy, int vw, int vh) {
    if (vw <= 0 || vh <= 0) return v;
    if (v.w < minW) v.w = minW; if (v.h < minH) v.h = minH;
    if (v.w > vw) v.w = vw; if (v.h > vh) v.h = vh;
    bool off = v.x + v.w < vx + 40 || v.x > vx + vw - 40 || v.y + v.h < vy + 20 || v.y > vy + vh - 20;
    if (off) { v.x = vx + (vw - v.w) / 2; v.y = vy + (vh - v.h) / 2; return v; }
    if (v.x < vx) v.x = vx; if (v.y < vy) v.y = vy;
    if (v.x + v.w > vx + vw) v.x = vx + vw - v.w; if (v.y + v.h > vy + vh) v.y = vy + vh - v.h;
    return v; }

}  // namespace isle
