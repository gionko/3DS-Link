// "This is the Download Play child" (1.1.5, DPAPP-visible-4) through the IPC front-end: UdsHle counts the scans and the connects of the PREPARED CHILD (SetDlpChild) for the signal of
// azl/child_home.hpp - and of no other title.
//
//   * a title that is not the prepared child (no SetDlpChild): its scans and its ConnectToNetwork count for nothing (the signal stays at zero);
//   * the prepared child with no host in the room: every scan (command 0x0F) is one more empty scan, the first scan's clock is kept, and after the count of the header
//     (kZeroScansToShow) and 2.5 s the verdict is FromHome;
//   * the prepared child with a host of its game in the room (an Azahar host, as in the FFE replay): the first scan hears it, the verdict is Joined and stays Joined; a
//     ConnectToNetwork is seen too, whatever it answers;
//   * the notice marked as shown is never due again.
//
//   child_home_hle_test        (needs no room server; built by Tests/ipc_test/build.sh)
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <vector>

#include "azl/child_home.hpp"
#include "azl/log.hpp"

#include "hle_harness.hpp"

using namespace azl;

static const u32 kWlanCommId = 0x000F8210;  // the child's scan asks for the id of its game's lobby (the log: asks wlancommid 0x000f8210)
static const u8 kNetworkId8 = 1;

struct Beaconer {
    explicit Beaconer(AzaharHost& h) : host(h), thread([this] {
        while (!stop.load()) {
            host.SendBeacon();
            for (int i = 0; i < 10 && !stop.load(); ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    }) {}
    ~Beaconer() {
        stop = true;
        thread.join();
    }
    AzaharHost& host;
    std::atomic<bool> stop{false};
    std::thread thread;
};

// One scan as the child makes it: the words of the logs (type 1, mode 2, 330 ms), through the front-end.
static u32 ScanOnce(HleConsole& ds, Handle uds, std::vector<u8>& buffer, u32 cancel) {
    std::fill(buffer.begin(), buffer.end(), 0);
    const Reply r = ds.Call(uds, req::Scan(buffer.data(), static_cast<u32>(buffer.size()), kWlanCommId, kNetworkId8, cancel));
    CHECK_EQ(r.result(), 0u);
    return LoadLE32(buffer.data() + 8);
}

static void InitializeUds(HleConsole& ds, Handle uds, const char* name) {
    const NodeInfo me = MakeNode(0x371100020a5cc011ULL, name, 0);
    const Reply r = ds.Call(uds, req::Initialize(me, 0x14000, 0x400));
    CHECK_EQ(r.result(), 0u);
}

// A title that is not the prepared child: nothing is counted, whatever it scans and connects to.
static void TestNotTheChild() {
    std::printf("a title that is not the prepared child: its scans and connects count for nothing\n");
    NetworkInfo net = MakeNetworkInfo(4, 148);
    StoreBE32(net.wlan_comm_id_be, kWlanCommId);
    net.id = kNetworkId8;
    MockRoom room;
    AzaharHost host(room, 1, net, MakeNode(0x0000000100000001ULL, "Host", 0));
    Beaconer beacons(host);
    HleConsole ds(room, 3);
    CHECK(!ds.hle->dlp_child());
    const Handle uds = ds.Open("nwm::UDS");
    InitializeUds(ds, uds, "Player");
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    std::vector<u8> scan(0x4000);
    const u32 cancel = ds.kernel.CreateEvent();
    CHECK_EQ(ScanOnce(ds, uds, scan, cancel), 1u);
    NetworkInfo scanned;
    CHECK(FirstScannedNetwork(scan, &scanned));
    ds.Call(uds, req::Connect(1, &scanned));
    const childhome::Snapshot s = ds.hle->child_home().Look();
    CHECK_EQ(s.scans, 0u);
    CHECK(!s.heard_host && !s.connected && s.first_scan_ms == 0);
}

// The prepared child, no host in the room: the empty scans count; after kZeroScansToShow of them and 2.5 s, FromHome; marked shown, never again.
static void TestFromHome() {
    std::printf("the prepared child with no host in the room: %u empty scans, then the verdict says FromHome, once\n", static_cast<unsigned>(childhome::kZeroScansToShow + 1));
    MockRoom room;
    HleConsole ds(room, 3);
    ds.hle->SetDlpChild(true);
    CHECK(ds.hle->dlp_child());
    const Handle uds = ds.Open("nwm::UDS");
    InitializeUds(ds, uds, "Player");
    std::vector<u8> scan(0x4000);
    const u32 cancel = ds.kernel.CreateEvent();
    for (u32 i = 1; i <= childhome::kZeroScansToShow + 1; ++i) {
        CHECK_EQ(ScanOnce(ds, uds, scan, cancel), 0u);
        const childhome::Snapshot s = ds.hle->child_home().Look();
        CHECK_EQ(s.scans, i);
        CHECK_EQ(s.zero_scans, i);
        CHECK(!s.heard_host && !s.connected);
        CHECK(s.first_scan_ms != 0);
        // never before the count's last scan, whatever the clock says
        const childhome::Verdict v = childhome::Judge(s, s.first_scan_ms + 600000);
        CHECK(v == (i < childhome::kZeroScansToShow ? childhome::Verdict::Waiting : childhome::Verdict::FromHome));
    }
    const childhome::Snapshot s = ds.hle->child_home().Look();
    // and never before the time: the scans took 330 ms each here (kZeroScansToShow + 1 of them)
    CHECK(childhome::Judge(s, s.first_scan_ms + 100) == childhome::Verdict::Waiting);
    CHECK(childhome::Judge(s, s.first_scan_ms + childhome::kMinMsToShow) == childhome::Verdict::FromHome);
    ds.hle->child_home().MarkShown();
    CHECK(childhome::Judge(ds.hle->child_home().Look(), s.first_scan_ms + 600000) == childhome::Verdict::Shown);
}

// The prepared child, a host of its game in the room: the first scan hears it (a Join); a connection is seen; the verdict never says FromHome.
static void TestJoin() {
    std::printf("the prepared child with a host of its game in the room: the scan hears it, the connection is seen: Joined, for good\n");
    NetworkInfo net = MakeNetworkInfo(4, 148);
    StoreBE32(net.wlan_comm_id_be, kWlanCommId);
    net.id = kNetworkId8;
    MockRoom room;
    AzaharHost host(room, 1, net, MakeNode(0x0000000100000001ULL, "Host", 0));
    Beaconer beacons(host);
    HleConsole ds(room, 3);
    ds.hle->SetDlpChild(true);
    const Handle uds = ds.Open("nwm::UDS");
    InitializeUds(ds, uds, "Player");
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    std::vector<u8> scan(0x4000);
    const u32 cancel = ds.kernel.CreateEvent();
    CHECK_EQ(ScanOnce(ds, uds, scan, cancel), 1u);
    childhome::Snapshot s = ds.hle->child_home().Look();
    CHECK_EQ(s.scans, 1u);
    CHECK_EQ(s.zero_scans, 0u);
    CHECK(s.heard_host && !s.connected);
    CHECK(childhome::Judge(s, s.first_scan_ms + 600000) == childhome::Verdict::Joined);
    NetworkInfo scanned;
    CHECK(FirstScannedNetwork(scan, &scanned));
    ds.Call(uds, req::Connect(1, &scanned));
    s = ds.hle->child_home().Look();
    CHECK(s.heard_host && s.connected);
    CHECK(s.connect_ms >= s.hit_ms);
    CHECK(childhome::Judge(s, s.first_scan_ms + 600000) == childhome::Verdict::Joined);
}

int main() {
    LogOn log_on;
    Watchdog dog(120);
    dog.Step("a title that is not the child");
    TestNotTheChild();
    dog.Step("the child from HOME");
    TestFromHome();
    dog.Step("the child by a Join");
    TestJoin();
    std::printf("child_home_hle_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
