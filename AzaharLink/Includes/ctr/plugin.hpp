// Plugin glue: configuration, logging to the SD card, and the wiring between the room client, the
// UDS engine, the IPC front-end and the svc hooks.
#pragma once

#include <3ds.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "azl/dlp_children.hpp"
#include "azl/dlp_clnt_book.hpp"
#include "azl/dlp_content_notice.hpp"
#include "azl/dlp_hub.hpp"
#include "azl/dlp_real_net.hpp"
#include "azl/ini_values.hpp"
#include "azl/link_policy.hpp"
#include "azl/log_files.hpp"
#include "azl/platform.hpp"
#include "azl/room_client.hpp"
#include "azl/room_members.hpp"
#include "azl/screen_text.hpp"
#include "azl/sleep_crumbs.hpp"
#include "azl/stats.hpp"
#include "azl/uds_engine.hpp"
#include "ctr/hook.hpp"
#include "ctr/kernel_ops.hpp"
#include "ctr/uds_hle.hpp"

namespace azl {
namespace ctr {

constexpr const char* kVersion = "1.1.5"; // (the log header and the menu text; the menu's ints and plgInfo say 1.1.5: Tests/set_version.py writes all of them)

/// "Mon DD YYYY HH:MM:SS" of the last build that changed any object: Sources/ctr/build_id.cpp, which the Makefile recompiles
/// after every other object. The log header prints it instead of plugin.cpp's own __DATE__ / __TIME__, which stay as old as
/// plugin.cpp: the first C-stick build of 2026-10-25 had a new main.cpp and a plugin.cpp of 10-23, and its logs said
/// "1.0.3 (built Oct 23 ...)" like the build without the fix (the logs could not tell the two apart).
extern const char kBuildStamp[];

struct Config {
    bool enabled = true;                  ///< false: the plugin stays completely out of the game
    std::string host;                     ///< room server address (IP or host name)
    u16 port = room::kDefaultPort;
    std::string nickname;                 ///< empty: use the name set on the console
    std::string password;
    bool tunnel_enabled = true;           ///< false: like enabled=0 (the real local wireless is used)
    bool autoconnect = true;              ///< join the room as soon as the game has booted
    int radio_like = 1;                   ///< 0 all reliable, 1 broadcast game data unreliably like the real radio, 2 unicast too, twice (ini::ParseRadioLike)
    bool socket_buffers = true;           ///< ask the soc service for bigger UDP buffers
    int net_core = -1;                    ///< core of the network thread (-1 any, 0 game core, 1 syscore)
    std::string menu_key = ini::kMenuKeyOff; ///< chord that opens the in-game menu; "off" (or "none", the default): it never opens
    std::string game_name;                ///< empty: read it from the game, shown in the room
    int debug = 0;                        ///< 0 no log at all (no file is written), 1 everything (an old 2 reads as 1)
    int rcvbuf_kb = ini::kRcvbufKbDefault; ///< ini key rcvbuf_kb: 8, 16, 32 or 64; it can only LOWER the receive ring
    int sleep_stop = ini::kSleepStopDefault; ///< ini key sleep_stop: 0 the sleep is only logged, 1 it ends the session of a client, 2 of a host too (see OnSleepEnter)
    bool chat = ini::kChatDefault;        ///< ini key chat: the chat of the room over the title (set at runtime by SetChatOn); OFF without a file or the key (DPAPP-2j, the user: chat, debug and menu off by default)
    std::string chat_key = ini::kDefaultChatKey; ///< ini key chat_key: the chord that opens it
    int chat_pos = ini::kChatPosDefault;  ///< ini key chat_pos: the corner of the chat's lines on the top screen (ini::ChatPos)
};

/// 1.1.5: the child's file as the plugin's thread reads it for the feed of the child (azl/dlp_child_feed.hpp, its File: Sources/ctr/plugin.cpp's
/// OpenChildFile and the others), and what the log says of the send under way (Plugin::ServeChildFeed). The plugin's thread only.
struct ChildFile {
    Handle handle = 0;      ///< the child's file while a send is under way (0: none)
    Result failed = 0;      ///< the last file call that failed (the log's line of the refusal or the stop)
    u32 reads = 0;          ///< the reads of this send ...
    u32 read_us_max = 0;    ///< ... and the longest one
    u64 began_ms = 0;       ///< when the send started
    u32 total = 0;          ///< the client's count of fragments
    u32 told = 0;           ///< the fragments the last line of progress said
    u8 node = 0;            ///< the client's node (0: no send under way)
};

class Plugin {
public:
    static Plugin& Get();

    /// Called from PatchProcess, before the game runs: reads the settings, builds the engine and
    /// patches the svc stubs (unless the plugin is switched off).
    void EarlyInit();
    /// Called from main(): opens the log file, starts the log writer, resolves the identity.
    void LateInit();
    /// Called when the game is closing, from the framework's exit event. Only flag stores: it runs
    /// on a tiny stack.
    void RequestStop();
    /// Bounded, orderly shutdown. Called at the end of main() (the framework waits 1 s for it).
    void Shutdown();

    /// False when the settings say "off" (enabled=0 or tunnel=0): no hooks, no network, nothing.
    bool active() const {
        return active_;
    }

    Config& config() {
        return config_;
    }
    bool LoadConfig();
    /// A file of the app's data folder read whole (the in-game menu's lists: servers.txt, public-lobbies*.txt), only when the user opens
    /// them in the menu, and never written. False when it is missing or empty; a bigger one is read up to its last whole line within `max_bytes`.
    static bool ReadDataFile(const char* path, std::size_t max_bytes, std::string& out);
    bool SaveConfig();

    /// Joins the configured room (background thread). Returns false if it cannot even start.
    bool Connect();
    void Disconnect();

    /// Per-frame bookkeeping: reconnect on lost connections, flush notifications.
    /// `want_connected` is the state requested by the user.
    /// Returns false when the plugin gave up and the request should be cancelled.
    bool Tick(bool want_connected);

    RoomClient& room() {
        return *room_;
    }

    /// The nickname that will be used in the room (configured, or taken from the console).
    std::string EffectiveNickname() const;
    std::string GameName() const;
    /// The nickname used for the current room session (the network thread and the main thread both look at it).
    std::string JoinedNickname() const;

    std::string StatusLine();
    std::string DetailText();

    /// Switches the log on (1) or off (0) now and remembers it in the settings. On: the log files are opened and
    /// everything is written; off: what is left is written, the files are closed and nothing is written again.
    /// Returns false if the capture ring could not be allocated (the main log is on all the same).
    bool SetDebugLevel(int level);
    /// 1.1.5 (DPAPP-visible-4), the frame callback, every frame: is it time to tell the player "this is the Download Play child" (azl/child_home.hpp)? Only the prepared child
    /// of a game ever says true, once per start, when its scans heard no host and it tried no connection (a start from HOME, not the Join of 3DS Link); `can_open`
    /// false (the chat's keyboard is open) says false without deciding anything. Logs, with debug on, the numbers of the signal as they come. The plugin's thread.
    bool ChildNoticeDue(bool can_open);
    /// The game's name for that notice, from the rows of azl/title_rules.hpp (a static text: nothing is allocated for it), "" when the row has none.
    const char* ChildNoticeName() const { return child_notice_name_; }
    /// The notice was shown (or could not be): never again for this start.
    void ChildNoticeDone();
    int debug_level() const {
        return config_.debug;
    }

    /// The chat's switch (ini key chat) and its corner (chat_pos), from the in-game menu: kept in the settings, saved to the ini
    /// and taken at once. The chat reads them through the two atomics on the network thread and the game's thread, where the
    /// Config (its strings) is the main thread's.
    void SetChatOn(bool on);
    void SetChatPos(int pos);
    bool chat_on() const {
        return chat_on_.load(std::memory_order_relaxed);
    }
    int chat_pos() const {
        return chat_pos_.load(std::memory_order_relaxed);
    }
    /// The chat's block (azl/chat_core.hpp): nullptr until the chat is first on in a session of the plugin, then the same block
    /// for good (never freed: the network thread and the drawing may hold it). The chat's switch is chat_on(), not this.
    ChatSink* chat_sink() const {
        return chat_sink_.load(std::memory_order_acquire);
    }

    /// True when the settings switch the in-game menu off (menu_key=off): it never opens, so everything that
    /// needs it (the room address, joining) has to come from the settings.
    bool menu_off() const {
        return ini::MenuKeyIsOff(config_.menu_key);
    }

    /// Something the user must see on screen: why the plugin switched itself off at start-up, or that the socket buffer is
    /// smaller than asked. Empty when all is well. Set once, in EarlyInit. (The memory the game has left is not in it: that is
    /// read about 20 s into the game, see CheckGameMemory.)
    const std::string& startup_issue() const {
        return startup_issue_;
    }

    /// Posts the start-up problem again once a minute (only while the plugin is OFF because of it).
    void RepeatStartupIssue();

    /// A process event of the framework (sleep, home, swap, exit). Only flag stores: it runs on the
    /// framework's small keep-alive thread; the log writer reports it.
    void NoteProcessEvent(int event);
    /// Old 3DS: the plugin's block is back and mapped (the framework's reply to Luma3DS about the swap has returned): the svc hook's gate opens
    /// (Sources/ctr/plugin.cpp, __wrap_PLGLDR__Reply; SWAP_EXIT opens it again, idempotent).
    void OnSwapBack();

    /// The game's APT session got "the console goes to sleep now" / "it woke up" (see ctr/hook.cpp). Called on the
    /// game's thread, so short and without waits or IPC. With `sleep_stop=1` in the settings (0, the default, only
    /// logs) the sleep ends the game's session through the engine's StopService, the way a console's sleep ends
    /// the wireless session, and asks the network thread to leave the room - but only for a console that is not hosting:
    /// the one host that went to sleep this way froze (PROVA 1), and a host that does nothing keeps its lobby (PROVA 2).
    /// `sleep_stop=2` forces it for a host too. The wake is only a flag.
    void OnSleepEnter();
    void OnWake();
    /// Whether the sleep that begins now is acted on (see OnSleepEnter): sleep_stop 2, or 1 and not hosting.
    bool SleepActs() const;
    /// The game's APT session or the framework told of something around a sleep (kAptNote* of azl/apt_sleep.hpp, or
    /// SleepCrumbs::kFwEnter / kFwExit): noted for the breadcrumb thread, which writes it down (AzaharLink.sleep.log, with the
    /// log on). Called on the game's thread inside its APT call, or on the framework's keep-alive thread: a few stores and
    /// one event signal.
    static void NoteSleepEvent(u32 kind, u32 value);
    /// The plugin's thread (the chat's input mirror, Sources/ctr/input_mirror.cpp, before it holds the game's threads): how many events the
    /// trail was given so far, and whether those are all on the card (true with the log off or no trail: there is nothing to wait for).
    /// The caller bounds its own wait and ends it at the gate's close (2026-11-10).
    static u32 TrailMark();
    static bool TrailOnCard(u32 mark);
    /// The game's APT session got the HOME button notification (ids 1 and 2; only called with the log on). Called on the
    /// game's thread: it only asks the log writer to put the queued lines on the card at once (an event signal; the
    /// SD card is never written on a game thread). The game may be about to close, and what is in memory then is lost.
    void OnHomeButton();

    /// Messages produced on worker threads, to be shown on the main thread.
    std::vector<std::string> TakeNotifications();
    void PostNotification(const std::string& message);

private:
    Plugin() = default;

    /// Where the name shown in the room came from (a stronger source is never replaced by a weaker).
    enum class NameSource { ProcessName = 0, RoomPeer, Icon, Config, Index /* 1.1.4, G4: a prepared child's game, from the index's row */ };

    /// Called by the log writer thread, once a second: the statistics window (at every level: the warnings and the
    /// menu's numbers come from it) and, with the log on, the queued lines and the capture.
    void ServiceLog();
    void LogStats(u64 now_ms);
    /// Keeps the numbers of the window that just closed for the status page of the menu (see DetailText).
    void NoteStatusNumbers(const Stats& s, u64 dt_ms, const RoomClient::LinkStats& link);
    /// The two lines of timing and wire instrumentation that follow the counters in the statistics block.
    void LogStatsTiming(const Stats& s, u64 dt_ms);
    void LogStatsWire(const Stats& s);
    /// The capture's own line of the window: what went into the ring, what did not and why, what the diet counted.
    void LogStatsCapture();
    /// "clock: console clock ..." in the main log and the capture, once a minute and after a wake-up: the lines of both only
    /// have the time since the plugin started, and a tick that stops in a sleep does not show it.
    void LogClockLine(const char* why);
    /// Who is in the room now against who was: a line for every player that came and every one that went.
    void NoteRoomMembers(const room::RoomInfo& info);
    /// Puts on screen what the counters of the last interval show is wrong (rate limited per kind).
    void CheckStatsWarnings(const Stats& s, u64 now_ms);
    /// With the log on: a notice when the log itself slows the game (the SD card busy, the capture dropping records).
    void CheckDebugLoad(const Stats& s, u64 window_ms);
    /// With the log on: a notice when the room's datagrams stop for 150 ms or more (the WiFi link, seen at the socket).
    void CheckLinkSilence(const Stats& s, u64 window_ms);
    /// Shows `message` unless this kind of warning was shown within the last minute; true if it was shown.
    bool Warn(int kind, const std::string& message);
    /// Once a second, from the log writer: notes whether the game made a UDS call since the last look (the counters are
    /// cleared every window, so a count that changed is activity, one that did not is not), for the text of "frames lost".
    void SampleUdsActivity(u64 now_ms);
    /// The memory the game has left (azl/screen_text.hpp): the reading about 20 s after the start and every 30 s, for the
    /// toast and the Status page. Nothing while the plugin is off.
    void CheckGameMemory(u64 now_ms);
    void LogAddressMap();
    /// Logs the memory state (nothing is logged with debug=0).
    void LogMemory(const char* when);
    /// With the log on: the application region at the start against the last launch of the same title (AzaharLink.mem).
    void CompareMemoryWithLastLaunch();
    /// Debug-independent (runs even at debug=0): one synchronous line to AzaharLink.log, and an OSD notice, when the
    /// APPLICATION region already holds far more than a fresh launch of this game would - a closed game still in memory.
    /// One comparison and at most one synchronous write; the only probe allowed with the log off.
    void CheckStartupOccupancy();
    /// Debug-independent too: the framework's connection to Luma3DS's plugin loader, made before PatchProcess (__wrap_plgLdrInit in
    /// Sources/ctr/plugin.cpp, azl/plg_guard.hpp). One synchronous line to AzaharLink.log when it took more than one try, came without its
    /// arbiter or did not come; false when there is none (the plugin then stays out of this launch).
    bool CheckPluginLoaderLink();
    /// Free bytes of the plugin heap (its fixed capacity minus what is allocated), -1 if the capacity is unknown.
    long HeapFreeBytes() const;
    void StartLogWriter();
    void WakeLogWriter();
    /// The swap of the plugin's block in the trail: the event and the memory regions. WaitForTrail gives the thread a moment to put it on the card (the log on only).
    static void NoteSwapToTrail(u32 kind, u32 number);
    void WaitForTrail(u32 timeout_ms);
    void RaiseRosalinaReplyWait();
    /// Plugin::Tick: Luma3DS's plugin word read through its alias; its changes in the log (debug=1), and a synchronous line the first time
    /// it reads 0 with the plugin running (Rosalina lost this game: no HOME, no EXIT; REGISTRO, phase Q).
    void WatchLumaWord(u64 now_ms);
    /// The exit guard (azl/exit_guard.hpp), run by the trampoline (Sources/ctr/exit_tramp.s) on the exiting game's thread, on its own stack.
    static void RunExitGuard();
    /// The hook's TrailWaiter (ctr/hook.hpp): after the close command (12), on the game's thread, the trail gets kCloseTrailWaitMs at most to put
    /// the close on the card. The log on only, a New 3DS only (an Old 3DS's HOME goes through the swap), ended at once by the gate's close.
    static void WaitForCloseTrail();
    /// The breadcrumb thread (azl/sleep_crumbs.hpp): started with the log on, once; it never writes with the log off.
    void StartCrumbs();
    /// Reports the process events the framework signalled since the last call.
    void LogProcessEvents();
    /// Reads the link state the system keeps in the shared page (no IPC) and logs a change.
    void SampleLinkState(u64 now_ms);
    /// What the first socket of the room got for SO_RCVBUF, on screen when it is below the request.
    void CheckSocketBuffer();

    void ResolveIdentity();
    void ResolveGameName();
    /// 1.1.4 (G1/G2.3), the system's Download Play application in the room only: the table of the children the app prepared, read once from the
    /// index (LateInit, the plugin's thread) and published to the adapter; nothing else of a block is read here (ServeDownloadPlayClient).
    void LoadDlpChildren();
    /// 1.1.4 (G1), the plugin's thread (Tick): the block of ONE child a heard host announces, when the book asked for it (never on a game's thread,
    /// never all of them at once), and the notice of a StartSession the book refused.
    void ServeDownloadPlayClient();
    /// 1.1.4 (G1, contract K7), the plugin's thread (Tick, beside ServeDownloadPlayClient: it runs with or without the room's link): reads the seam
    /// of the book to G3 - the prepared title armed, the passphrase ready - and logs its changes. The jump itself is G3's.
    void NoteClntSeam();
    /// 1.1.4 (H5/H3), the plugin's thread (Tick), a game that hosts the real Download Play only (the adapter, not the Download Play application):
    /// the line of how the host's wait for its guests' children ended (H5), and the notice on the screen that names a guest ejected because it
    /// asked for the content and was not sent it (H3: the room's name of the player, never a MAC; once per guest for the game's run).
    /// 1.1.5: first the feed of the child (ServeChildFeed), when the game sends it.
    void NoteRealDlpHost();
    /// 1.1.5, the plugin's thread (NoteRealDlpHost): the feed of the child (azl/dlp_child_feed.hpp) served - the open the adapter asked for, the
    /// reads ahead, what a finished send held given back - and what happened, on the screen (D9: the room's name, never a MAC) and in the log (the
    /// node, the counts, the times and the cause: never a MAC, never a name).
    void ServeChildFeed();
    /// 1.1.4 (G4, contract K8), EarlyInit, a title of the band of the prepared children only: is it the Download Play child the app prepared (the
    /// index's row whose `prepared` is this title)? If so, its rules and name are that row's game, and the plugin loader's words of this launch
    /// (the 16 bytes of the jump, G3) are taken and wiped from the header. No row: nothing changes.
    void NotePreparedChild();
    /// 1.1.4 (G4), EarlyInit, the prepared child only (JoinsEarly): the room is joined before the game's first instruction - its host's game
    /// waits 20 s for it - with what LateInit sets before a room starts, set here first with the same values.
    void EarlyConnect();
    void OnRoomInfo(const room::RoomInfo& info);

    /// The room link left Joined (state callback: the network thread, or whoever stopped the client). Returns true if
    /// the screen was told something that takes the place of the generic "Room: <error>" message.
    bool OnRoomLeft(RoomClient::Error error);
    /// The room was joined. Returns true if the screen was told so (the game's session had been ended).
    bool OnRoomJoined();
    /// The game's session ends because the link is gone; says so on screen. Returns true if the screen was told.
    bool DropSession(RoomClient::Error error);
    /// A message for the screen, at most one every 5 s (one per change).
    void Announce(const std::string& text);
    /// The console woke up (the game's notification, or the framework's event when the game never showed us the
    /// sleep): the next attempt to join is at once. Main thread, once per frame.
    void HandleWake(u64 now_ms);
    /// The chat on: its block (allocated the first time, then kept) handed to the room client; off: the room client has none (its
    /// chat packets dropped unread, nothing sent), the block kept for the next time it is on. Nothing at all while the plugin is off.
    void WireChat(bool on);

    bool initialized_ = false;
    bool config_from_old_place_ = false; ///< the settings were read from /luma/plugins/AzaharLink.ini (an older app wrote them there)
    bool config_unreadable_ = false; ///< F7-rev: the last LoadConfig found AzaharLink.ini (or its .bak) and could not read it whole: SaveConfig never writes over it
    bool late_initialized_ = false;
    bool shut_down_ = false;
    bool active_ = true;
    std::atomic<bool> shutting_down_{false};

    Config config_;
    Mac console_mac_{};
    std::string console_name_;      ///< user name set on the console (sanitised), may be empty
    std::string process_name_;      ///< the 8-character name from the game's exheader
    mutable platform::Mutex name_mutex_; ///< guards game_name_ / name_source_ / joined_nickname_
    std::string game_name_;
    NameSource name_source_ = NameSource::ProcessName;
    std::string joined_nickname_;   ///< the nickname used for the current room session
    u64 game_id_ = 0;
    u64 start_ms_ = 0;
    u64 start_os_ms_ = 0;          ///< the console's clock (osGetTime) at EarlyInit: the trail's first line of the launch
    u32 process_id_ = 0;           ///< the game's process id, for the same line
    u8 language_ = 1;              ///< console language (CFG_Language), picks the game's title

    CtrKernelOps kernel_;
    std::unique_ptr<RoomClient> room_;
    std::unique_ptr<UdsEngine> engine_;
    std::unique_ptr<UdsHle> hle_;
    /// 1.1.3: the adapter of the real Download Play (azl/dlp_real_net.hpp), the network of the hub's lobby: only for the games in RealDlp mode,
    /// null for every other (Lobby games included). Made with the hub and never replaced; declared before it, so that the hub - which points
    /// to it - would go first (it never goes: the plugin is a leaked singleton).
    /// 1.1.4 (G1): the book of dlp:CLNT (azl/dlp_clnt_book.hpp), only for the system's Download Play application in the room; made with the adapter
    /// that feeds it and the hub that serves it, declared before them (they point to it), never replaced.
    /// 1.1.5: the feed of the child (azl/dlp_child_feed.hpp), only for a game that sends its child to an Azahar that asks for it (dlp_real::SendsChild:
    /// every RealDlp row); made with the hub, given to the adapter, declared before it (it points to it), never replaced; null for every other title.
    std::unique_ptr<dlp_real::ChildFeed> child_feed_;
    std::unique_ptr<DlpClntBook> dlp_book_;
    std::unique_ptr<RealDlpNet> dlp_real_;
    /// The fake Download Play lobby (azl/dlp_hub.hpp): only for the games in Lobby mode (the Download Play column of azl/title_rules.hpp), null for the others.
    /// Made once in EarlyInit before the room can start and the hooks are installed, and never replaced; stopped at the end of
    /// the plugin (Shutdown) and never destroyed - like the engine and the HLE, which the game's threads keep using. (The members
    /// would be destroyed in the reverse of this order, the hub before the HLE and the engine it points to, but the plugin
    /// is a leaked singleton.)
    std::unique_ptr<DlpHub> dlp_hub_;
    HookStats hook_stats_;

    std::unique_ptr<FileLayer> file_layer_;
    std::unique_ptr<LogFiles> log_files_; ///< the log's files and queue (see azl/log_files.hpp): nothing is opened at level 0
    u64 last_log_service_ms_ = 0;
    u64 last_stats_ms_ = 0;
    u64 last_mem_ms_ = 0;
    u64 last_clock_ms_ = 0;         ///< when the last "clock:" line was written (the writer thread)
    CaptureTotals capture_prev_{};  ///< the capture's totals at the end of the previous window (the writer thread)
    platform::Mutex members_mutex_; ///< guards room_members_ (the network thread, and whoever stops the client)
    std::vector<RoomMemberRow> room_members_; ///< the players the room listed at the last RoomInfo
    bool room_members_known_ = false; ///< room_members_ is the room as of the first RoomInfo of this join (no lines for it)
    platform::Thread log_thread_;   ///< runs the statistics window and writes the log out, at low priority, away from the game
    std::atomic<bool> log_stop_{false};
    bool clnt_local_ = false;  ///< 1.1.4 (G1): the Download Play application with no room to join by itself: the plugin stays out of it
    bool clnt_room_ = false;   ///< 1.1.4 (G1): dlp:CLNT is the hub's (written once before the hooks; read by NoteProcessEvent and LateInit)
    std::atomic<dlp_children::Table*> dlp_children_{nullptr};  ///< 1.1.4 (G1/G2.3): the table of the children, also published to dlp_real_
    u32 clnt_refusals_seen_ = 0;    ///< the book's refusals already noticed (the plugin's thread)
    u64 clnt_seam_armed_ = 0;       ///< the seam to G3 as NoteClntSeam last logged it (the plugin's thread)
    bool clnt_seam_pass_ = false;
    dlp_real::ContentNotices content_notices_;  ///< 1.1.4 (H3): the guests ejected for the content already named on the screen (the plugin's thread)
    ChildFile child_file_;          ///< 1.1.5: the child's file of the feed and the log's counts of the send under way (the plugin's thread)
    const char* child_notice_name_ = ""; ///< 1.1.5 (DPAPP-visible-4): NameOf(the child's game), a static text of title_rules.hpp ("" without a row of names)
    u8 child_home_logged_ = 0;      ///< 1.1.5: which numbers of the child's start signal the log already said (bit 0 first scan, 1 host heard, 2 connect, 3 verdict, 4 the room's outcome)
    bool prepared_child_ = false;   ///< 1.1.4 (G4): this title is the Download Play child the app prepared (its row is in the index); EarlyInit, once
    u64 rules_id_ = 0;              ///< the title whose row of azl/title_rules.hpp gives the rules and the name: game_id_, or a prepared child's game
    bool config_read_early_ = false; ///< the settings were read in EarlyInit (EarlyConnect asks it)
    bool identity_resolved_ = false; ///< ResolveIdentity ran (the prepared child's early join, then LateInit's call does nothing)
    std::unique_ptr<u32[]> loader_words_; ///< 1.1.4 (G4): the plugin loader's 32 words of this launch (the 16 bytes of the jump), never logged
    std::atomic<bool> log_flush_requested_{false}; ///< the HOME button: the writer flushes the main log on its next wake
    Handle log_wake_ = 0;           ///< the writer waits on it (1 s, or 250 ms with the log on): stop and shutdown signal it
    // The trail of a sleep: its own thread, its own event, its own file (nothing shared with the log writer, which can sit
    // in a long SD write or starve behind a spinning game thread).
    SleepCrumbs crumbs_;
    platform::Thread crumb_thread_;
    volatile Handle crumb_wake_ = 0; ///< signalled by NoteSleepEvent (set once, before the thread starts)
    std::atomic<bool> crumb_stop_{false};
    std::atomic<u32> crumb_written_{0}; ///< the trail's events that are on the card (SleepCrumbs::taken after the writes of a turn)

    // The numbers of the last statistics window, for the status page of the menu (written by the writer thread,
    // read by the menu).
    mutable platform::Mutex status_mutex_;
    StatusNumbers status_numbers_;
    gamemem::Reading mem_reading_;   ///< the last reading of the game's memory (under status_mutex_)
    gamemem::Watch mem_watch_;       ///< when the next one is due and what it says (the writer thread)
    // The game's UDS activity, for the text of "frames lost" (the writer thread).
    frameslost::Idle uds_idle_;      ///< how long ago a look at Stats::ipc_requests last found it changed

    // Process events of the framework (see NoteProcessEvent): counted by whoever signals, reported by the writer.
    static constexpr int kProcessEvents = 7;
    volatile u32 event_count_[kProcessEvents] = {};
    volatile u32 event_ms_[kProcessEvents] = {};
    std::atomic<u32> event_reported_[kProcessEvents] = {};
    // The link state in the shared page and the clocks: a console that slept keeps counting in osGetTime()
    // while the system tick does not.
    bool link_known_ = false;
    u8 link_strength_ = 0;
    u8 link_state_ = 0;
    u32 link_changes_ = 0;
    u64 next_link_sample_ms_ = 0;
    std::atomic<u32> link_strength_min_{0xFFu}; ///< (2m-rev) the lowest WiFi strength sampled in this statistics window (CheckLinkSilence)
    u64 clock_base_os_ms_ = 0;      ///< osGetTime() when the plugin started ...
    u64 clock_base_ms_ = 0;         ///< ... and the system tick then (ms)
    u64 joined_ms_ = 0;             ///< when the room was joined (0 = not joined)
    u64 joined_os_ms_ = 0;
    u64 warned_ms_[8] = {};         ///< when each kind of warning was last shown

    platform::Mutex notify_mutex_;
    std::vector<std::string> notifications_;

    std::string startup_issue_;
    u64 last_issue_ms_ = 0;
    bool startup_issue_once_ = false; ///< the start-up problem is shown once, not every minute (no connection to Luma3DS's plugin loader)
    bool swap_console_ = true;        ///< an Old 3DS, where Luma3DS swaps the plugin's block out at HOME (EarlyInit; until then: the safe side)
    bool luma_alias_ = false;           ///< Luma3DS's plugin word is read through its uncached alias (SetupLumaWordAlias)
    u32 luma_watch_last_ = 0xFFFFFFFFu; ///< the word at the last look of WatchLumaWord
    u32 luma_watch_lines_ = 0;          ///< its lines this launch (at most kLumaWatchLines)
    bool luma_lost_noted_ = false;      ///< the synchronous line of a word at 0 written
    bool rosalina_wait_raised_ = false; ///< Old 3DS: Rosalina's wait for the framework's answer raised from 10 to 15 s (RaiseRosalinaReplyWait)
    u64 last_hint_ms_ = 0;          ///< the last "no room address" reminder (only with the in-game menu off, see Tick)
    int last_notified_error_ = -1;  ///< last room error shown on screen: do not repeat the same one

    // The room link and the game's session (see azl/link_policy.hpp).
    RejoinPolicy rejoin_;           ///< when to join again, who to be, when to give up
    LossGuard guard_;               ///< a lost link ends the session, unless it was our own pause
    Announcer announcer_;           ///< the messages about it, at most one every 5 s
    bool want_connected_ = false;   ///< "Connect to room" as Tick saw it last (main thread)
    std::atomic<bool> session_dropped_{false}; ///< the game's session was ended by a lost link: say so when the room is back
    // The chat's switch and corner as the other threads read them: the defaults of Config until LoadConfig reads the file, then
    // what it read, then what the menu sets (SetChatOn, SetChatPos). Off until a file says chat=1 (DPAPP-2j: ini::kChatDefault, as Config::chat).
    std::atomic<bool> chat_on_{ini::kChatDefault};
    std::atomic<int> chat_pos_{ini::kChatPosDefault};
    std::atomic<ChatSink*> chat_sink_{nullptr}; ///< see chat_sink(): one new (std::nothrow) in WireChat, never deleted
    SleepWatch sleep_;              ///< where the console is in a sleep (see OnSleepEnter)
};

} // namespace ctr
} // namespace azl
