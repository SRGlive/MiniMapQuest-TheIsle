// Mini Map Quest: The Isle Edition - network layer: MQTT 3.1.1 over secure WebSocket (WinHTTP, TLS by Windows)
// to a free public broker, exactly like Mini Map Quest multiplayer. Every payload is AES-256-GCM sealed.
#include "net.h"
#include <windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <algorithm>

namespace isle {

NetConn::NetConn() { InitializeCriticalSection(&cs); evOut = CreateEventW(nullptr, FALSE, FALSE, nullptr); evStop = CreateEventW(nullptr, TRUE, FALSE, nullptr); }

NetConn::~NetConn() { Stop(); DeleteCriticalSection(&cs); CloseHandle(evOut); CloseHandle(evStop); }

void NetConn::SetState(LONG s, const std::wstring& err) { EnterCriticalSection(&cs); if (!err.empty() || s == 2) lastErr = err; LeaveCriticalSection(&cs); InterlockedExchange(&state, s); if (notify) PostMessageW(notify, msgState, 0, 0); }

std::wstring NetConn::LastErr() { EnterCriticalSection(&cs); std::wstring e = lastErr; LeaveCriticalSection(&cs); return e; }

void NetConn::CloseWs() { EnterCriticalSection(&cs); HINTERNET w = hW, c = hC, s = hS; hW = hC = hS = nullptr; LeaveCriticalSection(&cs); if (w) WinHttpCloseHandle(w); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); }

bool NetConn::SendRaw(const Bytes& p) {
        EnterCriticalSection(&cs); HINTERNET w = hW;
        DWORD e = w ? WinHttpWebSocketSend(w, WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE, (PVOID)p.data(), (DWORD)p.size()) : ERROR_INVALID_HANDLE;
        LeaveCriticalSection(&cs); if (e == 0) InterlockedIncrement(&sent); return e == 0; }

void NetConn::Publish(const std::string& topic, const Bytes& payload, bool low) {
        Bytes p = MqPublish(topic, payload);
        EnterCriticalSection(&cs);
        if (low) out.erase(std::remove_if(out.begin(), out.end(), [](auto& q) { return q.second; }), out.end());   // drop older unsent positions
        if (out.size() < 500) out.emplace_back(p, low);
        LeaveCriticalSection(&cs); SetEvent(evOut); }

bool NetConn::Take(std::vector<std::pair<std::string, Bytes>>& v) { EnterCriticalSection(&cs); bool any = !in.empty(); v.swap(in); LeaveCriticalSection(&cs); return any; }

std::wstring NetConn::Err(const wchar_t* what) { wchar_t b[160]; swprintf(b, 160, L"%ls failed (error %lu)", what, GetLastError()); return b; }

bool NetConn::Open(std::wstring& err) {
        hS = WinHttpOpen(L"MiniMapQuest-TheIsle/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        if (!hS) hS = WinHttpOpen(L"MiniMapQuest-TheIsle/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
        if (!hS) { err = Err(L"WinHttpOpen"); return false; }
        WinHttpSetTimeouts(hS, 10000, 10000, 10000, 75000);
        hC = WinHttpConnect(hS, host.c_str(), port, 0); if (!hC) { err = Err(L"WinHttpConnect"); return false; }
        HINTERNET hR = WinHttpOpenRequest(hC, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE); if (!hR) { err = Err(L"WinHttpOpenRequest"); return false; }
        bool ok = WinHttpSetOption(hR, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) && WinHttpSendRequest(hR, L"Sec-WebSocket-Protocol: mqtt\r\n", (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(hR, nullptr);
        if (!ok) { err = Err((L"TLS / WebSocket handshake with " + host).c_str()); WinHttpCloseHandle(hR); return false; }
        DWORD code = 0, len = sizeof code; WinHttpQueryHeaders(hR, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr);
        if (code != 101) { err = L"broker answered HTTP " + std::to_wstring(code); WinHttpCloseHandle(hR); return false; }
        HINTERNET w = WinHttpWebSocketCompleteUpgrade(hR, 0); WinHttpCloseHandle(hR); if (!w) { err = Err(L"WebSocket upgrade"); return false; }
        EnterCriticalSection(&cs); hW = w; LeaveCriticalSection(&cs); return true; }

void NetConn::RecvLoop() {
        static const int BACK[5] = {3, 6, 15, 30, 60};
        while (!stop) {
            SetState(1); std::wstring err; bool online = false;
            if (Open(err)) {
                lastRx = GetTickCount64(); SendRaw(MqConnect(clientId, 45)); Bytes buf, body; std::vector<unsigned char> rb(65536);
                for (;;) {
                    DWORD got = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE bt; HINTERNET w; EnterCriticalSection(&cs); w = hW; LeaveCriticalSection(&cs); if (!w || stop) break;
                    DWORD e = WinHttpWebSocketReceive(w, rb.data(), (DWORD)rb.size(), &got, &bt);
                    if (e != 0) { if (!stop) { wchar_t b[96]; swprintf(b, 96, L"connection lost (error %lu)", e); err = b; } break; }
                    if (bt == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { err = L"broker closed the connection"; break; }
                    lastRx = GetTickCount64(); buf.insert(buf.end(), rb.begin(), rb.begin() + got); unsigned char hdr;
                    if (buf.size() > 4 * 1024 * 1024) { err = L"stream too large"; break; }
                    while (MqTake(buf, hdr, body)) {
                        if ((hdr & 0xF0) == 0x20) {
                            if (body.size() >= 2 && body[1] == 0) { online = true; fails = 0; SendRaw(MqSubscribe(sub, 1)); SetState(2, L""); SetEvent(evOut); }
                            else { err = L"broker refused the connection"; goto done; }
                        } else if ((hdr & 0xF0) == 0x30) {
                            std::string t; Bytes p; if (MqParsePublish(hdr, body, t, p)) { EnterCriticalSection(&cs); if (in.size() < 2000) in.emplace_back(t, p); LeaveCriticalSection(&cs); InterlockedIncrement(&recvd); if (notify) PostMessageW(notify, msgIn, 0, 0); }
                        }
                    }
                }
            }
        done:
            CloseWs(); if (stop) break; if (!online) fails++; int wait = BACK[std::min(fails, 4)]; if (err.empty()) err = L"disconnected";
            SetState(3, err + L" - retrying in " + std::to_wstring(wait) + L" s"); if (WaitForSingleObject(evStop, wait * 1000) == WAIT_OBJECT_0) break;
        }
        SetState(0); }

void NetConn::SendLoop() {
        while (!stop) {
            HANDLE hs[2] = {evStop, evOut}; DWORD r = WaitForMultipleObjects(2, hs, FALSE, 5000); if (r == WAIT_OBJECT_0 || stop) break;
            if (state != 2) continue;
            for (;;) {
                Bytes p; EnterCriticalSection(&cs); bool have = !out.empty(); if (have) { p = out.front().first; out.erase(out.begin()); } LeaveCriticalSection(&cs);
                if (!have) break; if (!SendRaw(p)) break;
            }
            ULONGLONG now = GetTickCount64();
            if (now - lastPing > 25000) { lastPing = now; SendRaw(MqPing()); }
            if (now - lastRx > 100000) CloseWs();
        } }

DWORD WINAPI NetConn::RecvThread(LPVOID p) { ((NetConn*)p)->RecvLoop(); return 0; }

DWORD WINAPI NetConn::SendThread(LPVOID p) { ((NetConn*)p)->SendLoop(); return 0; }

void NetConn::Start() { stop = 0; ResetEvent(evStop); thR = CreateThread(nullptr, 0, RecvThread, this, 0, nullptr); thS = CreateThread(nullptr, 0, SendThread, this, 0, nullptr); }

void NetConn::Stop() { InterlockedExchange(&stop, 1); SetEvent(evStop); CloseWs(); if (thR) { WaitForSingleObject(thR, 8000); CloseHandle(thR); thR = nullptr; } if (thS) { WaitForSingleObject(thS, 8000); CloseHandle(thS); thS = nullptr; } }



void BrokerFor(char letter, std::wstring& host, INTERNET_PORT& port, std::wstring& path) {
    if (letter == 'H') { host = L"broker.hivemq.com"; port = 8884; } else { host = L"broker.emqx.io"; port = 8084; }
    path = L"/mqtt";
}

int HttpsGet(const std::wstring& url, Bytes& out, std::wstring& err, size_t maxBytes) {
    URL_COMPONENTS uc{}; uc.dwStructSize = sizeof uc; wchar_t host[256]{}, path[2048]{};
    uc.lpszHostName = host; uc.dwHostNameLength = 255; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { err = L"bad URL"; return 0; }
    HINTERNET s = WinHttpOpen(L"Mozilla/5.0 MiniMapQuest-TheIsle/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!s) { err = L"WinHttpOpen failed"; return 0; }
    WinHttpSetTimeouts(s, 15000, 15000, 30000, 60000);
    int status = 0; HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    if (c) {
        HINTERNET r = WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
        if (r) {
            if (WinHttpSendRequest(r, L"Referer: https://vulnona.com/game/map/\r\n", (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
                DWORD code = 0, len = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr); status = (int)code;
                for (;;) { DWORD avail = 0; if (!WinHttpQueryDataAvailable(r, &avail) || avail == 0) break; size_t old = out.size(); out.resize(old + avail); DWORD got = 0; if (!WinHttpReadData(r, out.data() + old, avail, &got)) { out.resize(old); break; } out.resize(old + got); if (out.size() > maxBytes) { err = L"download too large"; break; } }
            } else err = L"network error " + std::to_wstring(GetLastError());
            WinHttpCloseHandle(r);
        }
        WinHttpCloseHandle(c);
    } else err = L"connect failed";
    WinHttpCloseHandle(s);
    return status;
}

}  // namespace isle
