#pragma once
#include "core.h"
#include <windows.h>
#include <winhttp.h>
namespace isle {
struct NetConn {
    std::wstring host, path; INTERNET_PORT port = 443; std::string clientId, sub;
    HINTERNET hS = nullptr, hC = nullptr, hW = nullptr; CRITICAL_SECTION cs; HANDLE thR = nullptr, thS = nullptr, evOut = nullptr, evStop = nullptr;
    std::vector<std::pair<Bytes, bool>> out; std::vector<std::pair<std::string, Bytes>> in;
    volatile LONG state = 0, stop = 0;
    HWND notify = nullptr; UINT msgIn = 0, msgState = 0; std::wstring lastErr; int fails = 0; ULONGLONG lastRx = 0, lastPing = 0;
    long sent = 0, recvd = 0;
    NetConn(); ~NetConn();
    void SetState(LONG s, const std::wstring& err = L"");
    std::wstring LastErr();
    void CloseWs();
    bool SendRaw(const Bytes& p);
    void Publish(const std::string& topic, const Bytes& payload, bool low);
    bool Take(std::vector<std::pair<std::string, Bytes>>& v);
    std::wstring Err(const wchar_t* what);
    bool Open(std::wstring& err);
    void RecvLoop();
    void SendLoop();
    static DWORD WINAPI RecvThread(LPVOID p);
    static DWORD WINAPI SendThread(LPVOID p);
    void Start();
    void Stop();
};
void BrokerFor(char letter, std::wstring& host, INTERNET_PORT& port, std::wstring& path);
int HttpsGet(const std::wstring& url, Bytes& out, std::wstring& err, size_t maxBytes = 40 * 1024 * 1024);
}
