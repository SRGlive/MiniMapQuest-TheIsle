// Live network test: two clients join the same pack room through the real public MQTT broker,
// exchange an AES-256-GCM sealed position, and a third client with a different code must not read it.
#include "core.h"
#include "net.h"
#include <cstdio>
using namespace isle;

static bool WaitOnline(NetConn& c, int ms) { ULONGLONG t0 = GetTickCount64(); while (GetTickCount64() - t0 < (ULONGLONG)ms) { if (c.state == 2) return true; Sleep(100); } return false; }

int wmain(int argc, wchar_t** argv) {
    int fails = 0;
    auto C = [&](bool ok, const std::string& s) { if (!ok) fails++; printf("%s  %s\n", ok ? "PASS" : "FAIL", s.c_str()); };
    char broker = (argc > 1 && argv[1][0] == 'H') ? 'H' : 'E';
    std::wstring code = RoomNewCode(broker), err;
    Room ra, rb, rc; std::wstring other = RoomNewCode(broker);
    C(RoomOpen(code, ra, err) && RoomOpen(RoomPretty(code), rb, err) && RoomOpen(other, rc, err), "rooms opened");
    NetConn a, b, c;
    auto setup = [&](NetConn& n, Room& r, const char* id) { BrokerFor(r.broker, n.host, n.port, n.path); n.clientId = id; n.sub = r.topic + "/#"; n.Start(); };
    unsigned char rnd[4]; RandomBytes(rnd, 4); std::string sfx = Hex(rnd, 4);
    setup(a, ra, ("isletest-a-" + sfx).c_str()); setup(b, rb, ("isletest-b-" + sfx).c_str()); setup(c, rc, ("isletest-c-" + sfx).c_str());
    C(WaitOnline(a, 20000), "client A connected over TLS WebSocket: " + ToUtf8(a.host));
    C(WaitOnline(b, 20000), "client B connected");
    C(WaitOnline(c, 20000), "client C (different room) connected");
    Sleep(1500);   // let subscriptions settle
    std::string msg = "{\"v\":1,\"type\":\"pos\",\"from\":\"aaa\",\"name\":\"Rexy\",\"dino\":\"Carno\",\"stage\":\"Adult\",\"x\":-123456.7,\"y\":234567.8,\"z\":21000}";
    Bytes sealed = ra.key.Seal(msg, "p");
    a.Publish(ra.topic + "/p", sealed, false);
    std::string got; bool ok = false; bool leaked = false; bool sawPlain = false;
    ULONGLONG t0 = GetTickCount64();
    while (GetTickCount64() - t0 < 15000 && !ok) {
        std::vector<std::pair<std::string, Bytes>> v;
        if (b.Take(v)) for (auto& m : v) { if (m.first == rb.topic + "/p" && rb.key.Open(m.second, "p", got) && got == msg) ok = true;
            std::string raw(m.second.begin(), m.second.end()); if (raw.find("Rexy") != std::string::npos) sawPlain = true; }
        Sleep(100);
    }
    C(ok, "client B received and decrypted A's position through the broker");
    C(!sawPlain, "broker traffic did not contain plaintext names");
    Sleep(1500);
    std::vector<std::pair<std::string, Bytes>> v; c.Take(v);
    for (auto& m : v) if (m.first.rfind(ra.topic, 0) == 0) leaked = true;
    C(!leaked, "client C on a different room code received nothing from A's room");
    // wrong key cannot open
    std::string out; C(!rc.key.Open(sealed, "p", out), "different room key cannot decrypt the sealed position");
    a.Stop(); b.Stop(); c.Stop();
    printf("%s\n", fails ? "NETWORK TEST FAILED" : "NETWORK TEST PASSED");
    return fails; }
