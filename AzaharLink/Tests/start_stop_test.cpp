// Start / Stop again and again (the table of L1 in REGISTRO-MODIFICHE-ERRORI.md: what is taken at a start is given back at the stop).
// The two parts of the plugin and of the app that run on the PC as they are, many times in a row, and the count of what they hold after
// every round back where it started:
//  - RoomClient (the network thread, its ENet host, its socket, ENet's memory): against a room of this process, every way a session ends - the
//    polite Stop, the quick StopWithin of the EXIT, a Stop while the room does not answer, the room that drops the client, a Start over a joined
//    session, the destructor - and the thread that Stop abandons (stuck more than kStopJoinMs), which gives everything back once it wakes up;
//  - UdsEngine (the kernel's events): Initialize, binds, a network hosted and destroyed, Unbind, a service stop, Shutdown, and the engine
//    destroyed with its binds still open; a bind refused takes no event.
// The counts are the link's (--wrap of enet_initialize / enet_deinitialize, enet_host_create / enet_host_destroy, enet_socket_create /
// enet_socket_destroy, enet_malloc / enet_free: only what the network thread takes, platform::IsNetThread) and the process's own (the threads in
// /proc/self/task, the descriptors in /proc/self/fd); the kernel's events are a KernelOps that counts them. A release that is forgotten leaves a
// count above zero after the rounds, and the test fails.
#include <dirent.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <enet/enet.h>

#include "azl/platform.hpp"
#include "azl/room_client.hpp"
#include "azl/room_proto.hpp"
#include "support.hpp"

using namespace azl;

// ---- the link's counts ------------------------------------------------------------------------------------------------------------
namespace {

struct NetCounts {
    std::mutex m;
    int init_depth = 0;          ///< enet_initialize - enet_deinitialize, on the network thread
    std::set<void*> hosts;       ///< ENet hosts the network thread created and nobody destroyed
    std::set<long> sockets;      ///< sockets the network thread created and nobody destroyed
    std::set<void*> allocations; ///< ENet's memory the network thread took and nobody gave back
    u32 hosts_made = 0;          ///< (how many there were: the rounds did run)
};
NetCounts g_net;

} // namespace

extern "C" {
int __real_enet_initialize(void);
void __real_enet_deinitialize(void);
ENetHost* __real_enet_host_create(const ENetAddress*, size_t, size_t, enet_uint32, enet_uint32);
void __real_enet_host_destroy(ENetHost*);
ENetSocket __real_enet_socket_create(ENetSocketType);
void __real_enet_socket_destroy(ENetSocket);
void* __real_enet_malloc(size_t);
void __real_enet_free(void*);

int __wrap_enet_initialize(void) {
    const int rc = __real_enet_initialize();
    if (rc == 0 && platform::IsNetThread()) {
        std::lock_guard<std::mutex> l(g_net.m);
        ++g_net.init_depth;
    }
    return rc;
}
void __wrap_enet_deinitialize(void) {
    if (platform::IsNetThread()) {
        std::lock_guard<std::mutex> l(g_net.m);
        --g_net.init_depth;
    }
    __real_enet_deinitialize();
}
ENetHost* __wrap_enet_host_create(const ENetAddress* address, size_t peers, size_t channels, enet_uint32 in, enet_uint32 out) {
    ENetHost* host = __real_enet_host_create(address, peers, channels, in, out);
    if (host != nullptr && platform::IsNetThread()) {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.hosts.insert(host);
        ++g_net.hosts_made;
    }
    return host;
}
void __wrap_enet_host_destroy(ENetHost* host) {
    {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.hosts.erase(host);
    }
    __real_enet_host_destroy(host);
}
ENetSocket __wrap_enet_socket_create(ENetSocketType type) {
    const ENetSocket s = __real_enet_socket_create(type);
    if (s != ENET_SOCKET_NULL && platform::IsNetThread()) {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.sockets.insert(static_cast<long>(s));
    }
    return s;
}
void __wrap_enet_socket_destroy(ENetSocket s) {
    {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.sockets.erase(static_cast<long>(s));
    }
    __real_enet_socket_destroy(s);
}
void* __wrap_enet_malloc(size_t size) {
    void* p = __real_enet_malloc(size);
    if (p != nullptr && platform::IsNetThread()) {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.allocations.insert(p);
    }
    return p;
}
void __wrap_enet_free(void* p) {
    if (p != nullptr) {
        std::lock_guard<std::mutex> l(g_net.m);
        g_net.allocations.erase(p);
    }
    __real_enet_free(p);
}
} // extern "C"

namespace {

// ---- the process's counts ---------------------------------------------------------------------------------------------------------
int CountEntries(const char* dir) {
    DIR* d = opendir(dir);
    if (d == nullptr) {
        return -1;
    }
    int n = 0;
    while (const dirent* e = readdir(d)) {
        if (e->d_name[0] != '.') {
            ++n;
        }
    }
    closedir(d);
    return n - (std::strcmp(dir, "/proc/self/fd") == 0 ? 1 : 0); // (the descriptor of the listing itself)
}

template <typename F>
bool WaitFor(F&& done, int timeout_ms = 5000) {
    for (int i = 0; i < timeout_ms; ++i) {
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

struct Baseline {
    int threads = 0;
    int fds = 0;
};

Baseline TakeBaseline() {
    Baseline b;
    b.threads = CountEntries("/proc/self/task");
    b.fds = CountEntries("/proc/self/fd");
    return b;
}

/// Everything the network thread took is given back, and the process holds the threads and descriptors it held before the rounds.
void CheckBalanced(const char* what, const Baseline& base) {
    // (a joined thread leaves /proc/self/task a moment after its join: waited for, never assumed)
    const bool threads_back = WaitFor([&] { return CountEntries("/proc/self/task") == base.threads; }, 3000);
    const bool fds_back = WaitFor([&] { return CountEntries("/proc/self/fd") == base.fds; }, 3000);
    std::lock_guard<std::mutex> l(g_net.m);
    std::printf("  %s: threads %d (before %d), descriptors %d (before %d), enet init %d, hosts %zu, sockets %zu, enet blocks %zu\n", what,
                CountEntries("/proc/self/task"), base.threads, CountEntries("/proc/self/fd"), base.fds, g_net.init_depth, g_net.hosts.size(),
                g_net.sockets.size(), g_net.allocations.size());
    CHECK(threads_back);
    CHECK(fds_back);
    CHECK_EQ(g_net.init_depth, 0);
    CHECK_EQ(g_net.hosts.size(), std::size_t(0));
    CHECK_EQ(g_net.sockets.size(), std::size_t(0));
    CHECK_EQ(g_net.allocations.size(), std::size_t(0));
}

// ---- a room of this process -------------------------------------------------------------------------------------------------------
/// The least a room has to be: it takes the join; Drop() ends the client's connection from the room's side (a kick, the room gone).
class TinyRoom {
public:
    TinyRoom() {
        ENetAddress address{};
        address.host = ENET_HOST_ANY;
        address.port = 0;
        host_ = enet_host_create(&address, 4, room::kNumChannels, 0, 0);
        ENetAddress bound{};
        enet_socket_get_address(host_->socket, &bound);
        port_ = bound.port;
        thread_ = std::thread([this] { Loop(); });
    }
    ~TinyRoom() {
        stop_ = true;
        thread_.join();
        enet_host_destroy(host_);
    }
    u16 port() const {
        return port_;
    }
    void Drop() {
        drop_ = true;
    }
    bool Dropped() const {
        return !drop_.load();
    }

private:
    void Loop() {
        while (!stop_.load()) {
            if (drop_.load()) {
                if (peer_ != nullptr) {
                    enet_peer_disconnect_now(peer_, 0);
                    peer_ = nullptr;
                }
                drop_ = false;
            }
            ENetEvent event;
            while (enet_host_service(host_, &event, 2) > 0) {
                if (event.type == ENET_EVENT_TYPE_CONNECT) {
                    peer_ = event.peer;
                } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                    if (event.peer == peer_) {
                        peer_ = nullptr;
                    }
                } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    if (event.packet->dataLength > 0 && event.packet->data[0] == room::IdJoinRequest) {
                        const u8 reply[] = {room::IdJoinSuccess, 0x00, 0x1F, 0x32, 0x00, 0x00, 0x77};
                        enet_peer_send(event.peer, 0, enet_packet_create(reply, sizeof(reply), ENET_PACKET_FLAG_RELIABLE));
                    }
                    enet_packet_destroy(event.packet);
                }
            }
        }
    }
    ENetHost* host_ = nullptr;
    ENetPeer* peer_ = nullptr;
    u16 port_ = 0;
    std::atomic<bool> stop_{false};
    std::atomic<bool> drop_{false};
    std::thread thread_;
};

RoomClient::Config ConfigFor(u16 port) {
    RoomClient::Config config;
    config.host = "127.0.0.1"; // (a dotted quad: no resolver, nothing leaves the machine)
    config.port = port;
    config.nickname = "Cycles";
    config.console_id_hash = "3ds-cycles";
    config.game_name = "Test Game";
    config.game_id = 0x0004000000030800ULL;
    return config;
}

/// A port where nothing answers (a host bound there and closed again).
u16 DeadPort() {
    ENetAddress address{};
    address.host = ENET_HOST_ANY;
    address.port = 0;
    ENetHost* h = enet_host_create(&address, 1, 1, 0, 0);
    ENetAddress bound{};
    enet_socket_get_address(h->socket, &bound);
    enet_host_destroy(h);
    return bound.port;
}

constexpr int kCycles = 20;

// ---- RoomClient -------------------------------------------------------------------------------------------------------------------
void TestRoomClientCycles() {
    std::printf("RoomClient: start and stop, %d times each way\n", kCycles);
    TinyRoom room;
    const u16 dead = DeadPort();
    // (the room's thread and socket are there before the baseline, which is taken before any client ran: a thread that was joined leaves
    // /proc/self/task a moment later, so a baseline taken right after one could count it. One round first, alone)
    const Baseline base = TakeBaseline();
    {
        RoomClient first;
        CHECK(first.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return first.joined(); }));
        CHECK(first.Stop());
    }
    CheckBalanced("a first round", base);
    const u32 made_before = g_net.hosts_made;

    RoomClient client;
    // R1: joined, then the polite leave (the menu's "Connect to room" off, Plugin::Disconnect)
    for (int i = 0; i < kCycles; ++i) {
        CHECK(client.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return client.joined(); }));
        CHECK(client.Stop());
        CHECK(client.state() == RoomClient::State::Idle);
    }
    CheckBalanced("R1 joined, Stop", base);

    // R2: joined, then the quick stop of the game's EXIT (Plugin::RequestStop + Shutdown: StopWithin)
    for (int i = 0; i < kCycles; ++i) {
        CHECK(client.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return client.joined(); }));
        CHECK(client.StopWithin(1000));
    }
    CheckBalanced("R2 joined, StopWithin", base);

    // R3: the room does not answer, Stop during the connection's wait (the user gives up; the next attempt)
    for (int i = 0; i < kCycles; ++i) {
        CHECK(client.Start(ConfigFor(dead)));
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        CHECK(client.state() == RoomClient::State::Connecting);
        CHECK(client.Stop());
    }
    CheckBalanced("R3 no answer, Stop while connecting", base);

    // R4: the room drops the client (kicked, the room gone): the thread ends by itself, then Stop finds nothing to wait for
    for (int i = 0; i < kCycles; ++i) {
        CHECK(client.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return client.joined(); }));
        room.Drop();
        CHECK(WaitFor([&] { return client.state() == RoomClient::State::Idle; }));
        CHECK(client.error() == RoomClient::Error::LostConnection);
        CHECK(WaitFor([&] { return room.Dropped(); }));
        CHECK(client.Stop());
    }
    CheckBalanced("R4 dropped by the room", base);

    // R5: a Start over a joined session (RejoinPolicy's attempts, a room changed in the menu): Start stops the session before it
    for (int i = 0; i < kCycles; ++i) {
        CHECK(client.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return client.joined(); }));
    }
    CHECK(client.Stop());
    CheckBalanced("R5 Start over a joined session", base);

    // R6: the destructor of a joined client (the app's pages, a test) stops it
    for (int i = 0; i < kCycles; ++i) {
        RoomClient scoped;
        CHECK(scoped.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return scoped.joined(); }));
    }
    CheckBalanced("R6 destroyed while joined", base);

    // R7: the thread that Stop abandons (stuck in a callback longer than kStopJoinMs: a soc call, the card under a Log): Stop gives up and says so,
    // the thread is left on purpose (its stack and the client it holds), and once it wakes up it sees its session is over and gives back all it took
    {
        std::atomic<bool> hold{false}, held{false};
        client.SetTickCallback([&](u64) {
            if (hold.load()) {
                held = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(RoomClient::kStopJoinMs + 300));
                hold = false;
            }
        });
        CHECK(client.Start(ConfigFor(room.port())));
        CHECK(WaitFor([&] { return client.joined(); }));
        hold = true;
        CHECK(WaitFor([&] { return held.load(); }));
        CHECK(!client.Stop()); // (abandoned)
        CHECK(client.state() == RoomClient::State::Idle);
        CheckBalanced("R7 the abandoned thread, once it woke up", base);
        client.SetTickCallback(nullptr);
        CHECK(client.Start(ConfigFor(room.port()))); // (and the client is as good as new)
        CHECK(WaitFor([&] { return client.joined(); }));
        CHECK(client.Stop());
    }
    CheckBalanced("after the rounds", base);
    // (the rounds made their hosts: 20 x 6 + 20 destroyed scopes counted once each, at least)
    CHECK(g_net.hosts_made - made_before >= static_cast<u32>(6 * kCycles));
}

// ---- UdsEngine: the kernel's events ------------------------------------------------------------------------------------------------
/// A kernel that counts the events: those the engine owns (CreateEvent .. CloseEvent) and the copies the game was given (DuplicateForGame: the
/// game closes them, never the engine). `bad` counts what a kernel would refuse: a close, a signal, a clear or a wait on a handle that is not open.
class CountingKernel final : public KernelOps {
public:
    u32 CreateEvent() override {
        std::lock_guard<std::mutex> l(m_);
        const u32 h = next_++;
        own_.insert(h);
        return h;
    }
    u32 DuplicateForGame(u32 h) override {
        std::lock_guard<std::mutex> l(m_);
        if (!own_.count(h)) {
            ++bad_;
        }
        const u32 copy = next_++;
        game_.insert(copy);
        return copy;
    }
    void SignalEvent(u32 h) override {
        Use(h);
    }
    void ClearEvent(u32 h) override {
        Use(h);
    }
    bool WaitEvent(u32 h, s64) override {
        Use(h);
        return false;
    }
    void CloseEvent(u32 h) override {
        std::lock_guard<std::mutex> l(m_);
        if (own_.erase(h) == 0) {
            ++bad_; // (twice, never made, or the game's copy)
        }
    }
    void SleepNs(s64) override {}

    /// The game closes the handles it was given (its Finalize, or the process's end).
    void GameClosesItsHandles() {
        std::lock_guard<std::mutex> l(m_);
        game_.clear();
    }
    std::size_t Live() {
        std::lock_guard<std::mutex> l(m_);
        return own_.size();
    }
    std::size_t GameHandles() {
        std::lock_guard<std::mutex> l(m_);
        return game_.size();
    }
    u32 Bad() {
        std::lock_guard<std::mutex> l(m_);
        return bad_;
    }
    u32 Made() {
        std::lock_guard<std::mutex> l(m_);
        return next_ - 1;
    }

private:
    void Use(u32 h) {
        std::lock_guard<std::mutex> l(m_);
        if (!own_.count(h)) {
            ++bad_;
        }
    }
    std::mutex m_;
    std::set<u32> own_;
    std::set<u32> game_;
    u32 next_ = 1;
    u32 bad_ = 0;
};

UdsEngine::Transport QuietTransport() {
    UdsEngine::Transport t;
    t.send = [](WifiPacket&) {};
    t.get_mac = [] { return Mac{0x02, 0x1F, 0x32, 0x00, 0x00, 0x05}; };
    return t;
}

constexpr int kEngineCycles = 50;
constexpr u32 kRecv = 0x2E30;

void TestEngineCycles() {
    std::printf("UdsEngine: the kernel's events over %d rounds each way\n", kEngineCycles);
    CountingKernel kernel;
    {
        UdsEngine engine(&kernel, QuietTransport());
        const std::size_t own = kernel.Live(); // the engine's two (the connection status, the connect)
        CHECK_EQ(own, std::size_t(2));
        u32 ev = 0;
        // U1: Initialize, four binds, Shutdown (a game that ends its session the plain way)
        for (int i = 0; i < kEngineCycles; ++i) {
            CHECK_EQ(engine.Initialize(MakeNode(0x1234, "Cycles", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
            for (u32 b = 1; b <= 4; ++b) {
                u32 bind_event = 0;
                CHECK_EQ(engine.Bind(b, kRecv, static_cast<u8>(b), 0xFFFF, &bind_event), 0u);
            }
            CHECK_EQ(kernel.Live(), own + 4);
            CHECK_EQ(engine.Shutdown(), 0u);
            CHECK_EQ(kernel.Live(), own);
            kernel.GameClosesItsHandles();
        }
        // U2: a network hosted, binds, one Unbind, the network destroyed, Shutdown
        NetworkInfo ni = MakeNetworkInfo(4, 8);
        for (int i = 0; i < kEngineCycles; ++i) {
            CHECK_EQ(engine.Initialize(MakeNode(0x1234, "Cycles", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
            CHECK_EQ(engine.BeginHostingNetwork(reinterpret_cast<u8*>(&ni), sizeof(ni)), 0u);
            u32 bind_event = 0;
            CHECK_EQ(engine.Bind(1, kRecv, 1, 0xFFFF, &bind_event), 0u);
            CHECK_EQ(engine.Bind(2, kRecv, 2, 0xFFFF, &bind_event), 0u);
            CHECK_EQ(engine.Unbind(1), 0u);
            CHECK_EQ(kernel.Live(), own + 1);
            CHECK_EQ(engine.DestroyNetwork(), 0u);
            CHECK_EQ(engine.Shutdown(), 0u);
            CHECK_EQ(kernel.Live(), own);
            kernel.GameClosesItsHandles();
        }
        // U3: the service stops under the binds (the wireless switch, a sleep), then the game's Shutdown
        for (int i = 0; i < kEngineCycles; ++i) {
            CHECK_EQ(engine.Initialize(MakeNode(0x1234, "Cycles", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
            CHECK_EQ(engine.BeginHostingNetwork(reinterpret_cast<u8*>(&ni), sizeof(ni)), 0u);
            u32 bind_event = 0;
            CHECK_EQ(engine.Bind(1, kRecv, 1, 0xFFFF, &bind_event), 0u);
            CHECK_EQ(engine.Bind(2, kRecv, 2, 0xFFFF, &bind_event), 0u);
            CHECK(engine.StopService(i % 2 ? kServiceSleep : kServiceWirelessOff));
            CHECK_EQ(kernel.Live(), own);
            CHECK_EQ(engine.Shutdown(), 0u);
            CHECK_EQ(kernel.Live(), own);
            kernel.GameClosesItsHandles();
        }
        // U4: binds until the game's block is full: a bind refused takes no event
        for (int i = 0; i < kEngineCycles; ++i) {
            CHECK_EQ(engine.Initialize(MakeNode(0x1234, "Cycles", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
            u32 taken = 0;
            u32 refused = 0;
            for (u32 b = 1; b <= 10; ++b) {
                u32 bind_event = 0;
                (engine.Bind(b, kRecv, static_cast<u8>(b), 0xFFFF, &bind_event) == 0 ? taken : refused) += 1;
            }
            CHECK(refused > 0);
            CHECK_EQ(kernel.Live(), own + taken);
            CHECK_EQ(engine.Shutdown(), 0u);
            CHECK_EQ(kernel.Live(), own);
            kernel.GameClosesItsHandles();
        }
    }
    CHECK_EQ(kernel.Live(), std::size_t(0));
    // U5: the engine destroyed with its binds still open (no Shutdown): the destructor closes them and its own two
    for (int i = 0; i < kEngineCycles; ++i) {
        UdsEngine engine(&kernel, QuietTransport());
        u32 ev = 0;
        CHECK_EQ(engine.Initialize(MakeNode(0x1234, "Cycles", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
        u32 bind_event = 0;
        CHECK_EQ(engine.Bind(1, kRecv, 1, 0xFFFF, &bind_event), 0u);
        CHECK_EQ(engine.Bind(2, kRecv, 2, 0xFFFF, &bind_event), 0u);
    }
    kernel.GameClosesItsHandles();
    std::printf("  events: %zu open, %lu made, %lu refused by the kernel\n", kernel.Live(), static_cast<unsigned long>(kernel.Made()),
                static_cast<unsigned long>(kernel.Bad()));
    CHECK_EQ(kernel.Live(), std::size_t(0)); // (every engine is gone: none of its events is left open)
    CHECK_EQ(kernel.Bad(), 0u);
    CHECK(kernel.Made() > static_cast<u32>(10 * kEngineCycles));
}

} // namespace

int main() {
    CHECK_EQ(enet_initialize(), 0);
    TestRoomClientCycles();
    TestEngineCycles();
    enet_deinitialize();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
