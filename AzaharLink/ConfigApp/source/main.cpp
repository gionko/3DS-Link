// 3DS Link - a homebrew app to switch 3DS Link on or off, choose the Azahar room, check that the console can reach it, enable titles for
// it, and store the settings the AzaharLink plugin reads when a title starts.
//
// This file only works out where the app is, loads the settings and runs the loop; the console services and the graphics are opened in
// session.cpp, the interface is in ui.cpp and the pages in pages_*.cpp.
#include <3ds.h>

#include <cstdio>
#include <string>

#include "../titleshare_host/delivery.h"
#include "copyworker.hpp"
#include "dlp_guest.hpp"
#include "dlp_join.hpp"
#include "heap_alloc.hpp"
#include "lobby_scan.hpp"
#include "pages.hpp"
#include "tour.hpp"
#include "paths.hpp"
#include "session.hpp"
#include "settings.hpp"
#include "system.hpp"
#include "titles.hpp"
#include "ui.hpp"
#include "update_worker.hpp"
#include "zombie_census.hpp"

using ui::g;

namespace {

// The copies of the plugin that are still being made are finished before the app ends: a copy cut in the middle would leave a half file.
// With the screens still up, a short message says so; when the system is closing the app there is no drawing, only the wait.
void FinishCopies() {
    setup::CopyWorker& worker = setup::CopyWorker::Get();
    const u64 start = ui::NowMs();
    while (worker.PendingCount() > 0 && ui::NowMs() - start < 20000) {
        if (!aptMainLoop()) {
            worker.WaitIdle(8000);
            break;
        }
        if (gfx::BeginFrame()) {
            gfx::BeginTop();
            ui::DrawTitleBarStatus(gfx::kTopW, "3DS Link");
            ui::DrawCard(10, 32, 380, 198);
            gfx::DrawText(200, 112, 0.6f, ui::col::kText, "Finishing the copies of the plugin", gfx::Align::Center);
            gfx::DrawText(200, 142, 0.5f, ui::col::kDim, ui::Fmt("%d left", worker.PendingCount()), gfx::Align::Center);
            ui::DrawFrameBorder(gfx::kTopW);
            gfx::BeginBottom();
            ui::DrawFrameBorder(gfx::kBottomW);
            gfx::EndFrame();
        } else {
            gspWaitForVBlank();
        }
    }
    worker.Stop();
}

} // namespace

int main(int argc, char** argv) {
    if (!session::Start()) {
        session::ShowFatal((std::string("The graphics could not be started: ") + gfx::InitError()).c_str());
        session::Stop();
        return 1;
    }
#ifdef AZL_TEST_DISABLE_LOADER
    setup::SetPluginLoader(false); // (a build made to try the question "enable the Plugin Loader?" on an emulator, which starts with it on)
#endif

    // Where the app is, and so where everything of ours is: the folder 3DSLink.3dsx was started from (argv[0] of the Homebrew Launcher).
    // An emulator gives no argv: the folder of the Homebrew Launcher then. A build made with -DAZL_TEST_ARGV0='"sdmc:/dir/3DSLink.3dsx"'
    // pretends the launcher said that, to try the app from another folder on an emulator.
    const char* argv0 = argc > 0 && argv && argv[0] ? argv[0] : nullptr;
#ifdef AZL_TEST_ARGV0
    argv0 = AZL_TEST_ARGV0;
#endif
    g.paths = setup::Paths::FromAppDir(setup::AppDirFromArgv0(argv0));
    setup::SetCurrentPaths(g.paths);
    if (argv0) {
        g.app_path = argv0;
    }

    // Until the app has been given leave to write (the first start's question) it only READS the card: the settings are loaded, and
    // nothing is made, completed or saved. A start that is not the first opens the data folder at once.
    g.settings_loaded = setup::LoadSettings(g.cfg);
    if (g.cfg.moved_from_old_place) {
        // (an app older than 2026-10-19 kept the file in sd:/luma/plugins: it now lives with the logs, and the user should know where)
        g.ShowToast("Settings moved to sd:/3ds/3DSLink/AzaharLink.ini (with the logs).", ui::col::kOn, 7000);
    }
    g.first_start = setup::IsFirstStart(g.paths);
    if (!g.first_start) {
        g.OpenDataFolder();
        heap_alloc::WriteStartLog(g.paths.datadir); // (what the memory at start was: heap_alloc.cpp)
        zombie_census::Run(g.paths.datadir);        // (a closed game still in memory: zombie_census.cpp)
    }
    if (session::CfguOk()) {
        u8 language = 1;
        if (R_SUCCEEDED(CFGU_GetSystemLanguage(&language))) {
            g.language = language; // the names of the titles are read in the console's language
        }
        g.console_name = setup::ReadConsoleName();
    } else {
        g.console_name = setup::FallbackConsoleName();
    }
    g.net = setup::ReadNetwork(g.ac_ready, g.soc_ok());
    setup::ReadConsoleStatus(g.status, true);

    // The start-up flow (the first start's question, scan and checks; the Plugin Loader question) runs on this page and hands over to the main page.
    ui::SetRootPage(pages::NewStartupPage());
    tour::Begin(); // (only a test build has it: see tour.hpp)

    int net_countdown = 60;
    int sd_countdown = 600;
    bool copy_hold = false;
    while (aptMainLoop() && !g.quit) {
        g.input.Poll();
        zombie_census::Tick(g.paths.datadir); // (cheap: only while a closed game was found, every 5 s)
        if (--net_countdown <= 0) {
            net_countdown = 60;
            g.net = setup::ReadNetwork(g.ac_ready, g.soc_ok());
            sd_countdown -= 60;
            setup::ReadConsoleStatus(g.status, sd_countdown <= 0); // the card's space moves slowly: every ten seconds
            if (sd_countdown <= 0) {
                sd_countdown = 600;
            }
        }
        // The key file appeared after the titles were read: they are read again as soon as the scan is idle (the names and the icons that
        // the system refused can be read with it).
        if (g.rescan_wanted && g.module_holds == 0 && titles::Scan().done()) {
            g.rescan_wanted = false;
            titles::Shutdown();
            gfx::ReleaseIcons(); // (the icons of the old scan are gone: a texture kept under the address of one would show the wrong picture)
            titles::Scan().Start(g.language);
            g.titles_health_applied = false;
        }
        // The end of a scan: the Installation check gets its row of the titles (what the scan found of no use), and the quiet look at the copies of the
        // plugin, which waits for the scan, is queued.
        if (!g.titles_health_applied && titles::Scan().done()) {
            g.titles_health_applied = true;
            g.RefreshInstall();
        }
        // The quiet looks at the copies are over: 3DSLink.cfg remembers which plugin file they were made for (the next start skips them) - only when
        // every look was made and none failed (2026-12-03: a full card or a Leave in the middle used to be remembered as done, and no start made the
        // pass again; the games kept the old plugin).
        if (!g.plugin_stamp_pending.empty() && setup::CopyWorker::Get().PendingCount() == 0) {
            if (setup::CopyWorker::Get().RefreshesWhole()) {
                g.app_cfg.plugin_stamp = g.plugin_stamp_pending;
                g.SaveAppConfig();
            }
            g.plugin_stamp_pending.clear();
        }
        // While the plugin is being copied into the folders of the titles HOME does nothing (a press in the middle of a copy on a slow card
        // would leave a half file), and the bar says so.
        if ((setup::CopyWorker::Get().PendingCount() > 0) != copy_hold) {
            copy_hold = !copy_hold;
            if (copy_hold) {
                g.HoldHome();
            } else {
                g.ReleaseHome();
            }
        }
        // Page changes are applied before the update so that a page is always updated at least
        // once before its first frame is drawn.
        ui::ApplyPageRequests();
        ui::CurrentPage().Update(g.input.in());
        if (g.quit) {
            break;
        }

        // With the backlights put out (SELECT) or the shell closed while a room of 3DS Link Delivery is up, there is nothing to look at: the frame is not drawn
        // (the module says so only while a room is up; at any other time this is false).
        if (!dl_skip_drawing() && gfx::BeginFrame()) {
            ui::Page& page = ui::CurrentPage();
            gfx::BeginTop();
            page.DrawTop();
            gfx::BeginBottom();
            page.DrawBottom();
            gfx::EndFrame();
            if (tour::AfterFrame()) {
                g.quit = true;
            }
            if (tour::HomeOff()) {
                g.home_blocked = true; // (the badge only, for the screenshots: see tour.hpp)
            }
            const std::string open = tour::TakeOpen(); // (a test build that walks the app: see tour.hpp)
            if (open == "servers") {
                ui::PushPage(pages::NewServersPage());
            } else if (open == "lobbies") {
                ui::PushPage(pages::NewLobbiesPage());
            } else if (open == "settings") {
                ui::PushPage(pages::NewConfigPage());
            }
        } else {
            gspWaitForVBlank(); // never spin: the frame could not start, wait for the next one
        }
    }

    // A failed save is retried once on the way out (never over a file that could not be read: what is in it is not known).
    if (!g.save_ok && g.settings_loaded != setup::LoadResult::Unreadable) {
        setup::SaveSettings(g.cfg);
    }
    dlpguest::Shutdown(); // (a run of the Download Play children stops where it is: it leaves nothing half done; before the copies, it may wait on one)
    FinishCopies();
    lobbies::Scanner::Get().Shutdown(3000); // (the asking of the public rooms: before the sockets go)
    update::Worker::Get().Shutdown(); // (before the sockets go; an install that has begun is finished, a request is stopped)
    g.home_holds = 0;
    g.ApplyHome();
    ui::ClearPages(); // leaves the room if a test is still running
    titles::Shutdown(); // waits (a few seconds at most) for the scan of the titles if it is still running
    session::Stop();
    // The update was installed: the system starts the title again when the app has ended (aptExit), from its new files. On a console the HOME Menu makes that jump. Without it (an
    // emulator that was given the title directly) libctru's way out needs Luma3DS and leaves a black screen: a plain exit then, and the words already said to open it by hand.
    // 1.1.4, route B (specifiche/8-INGRESSO-DA-3DSLINK.md D-B3): the Download Play page handed a game over - ns:s holds its 16 bytes - and the app
    // ends into the prepared child (listed in HOME as "[Child] <game>"), the same jump of libctru's way out as the relaunch below (aptExit: PrepareToDoApplicationJump +
    // DoApplicationJump, what dlplay does). Only a prepared title of ours on the SD card, only from the installed app and with the HOME Menu there.
    bool home_menu = false;
    if (azl::title_rules::IsPreparedId(g.child_jump) && g.child_jump != azl::title_rules::kAppTid && dlpguest::IsOwnedGuestTid(g.child_jump) &&
        dlpguest::Jumpable(dlpguest::FormOf(g.child_jump)) && !envIsHomebrew() && R_SUCCEEDED(APT_IsRegistered(aptGetMenuAppID(), &home_menu)) &&
        home_menu) {
        // (the build 2f) the id AM has the child by (AmTitleOf: the key itself in the application form made now - DPAPP-visible -, 000400010F8... for an
        // M3c1 child of the builds before): the registry only, no I/O. g.child_jump stays the key - the guards above. Never a child of the system form of
        // the build 2h (no console has it; Azahar falls on it). A child of the application form closes like any game; the closed game pm keeps of an M3c1
        // child is freed at the next start of 3DS Link (zombie_free.cpp), and the Join's gate refuses the jump while one is there
        aptSetChainloader(dlpguest::AmTitleOf(g.child_jump), MEDIATYPE_SD);  // (1.1.4, route B: the prepared Download Play child; ns:s holds its 16 bytes)
        dlpjoin::AppendLog(g.paths.datadir, ui::Fmt("dlp: from the room exit to the jump %lu ms (title %016llX on the SD card)",
                                                    static_cast<unsigned long>(g.child_jump_left_ms != 0 ? azl::platform::NowMs() - g.child_jump_left_ms : 0),
                                                    static_cast<unsigned long long>(dlpguest::AmTitleOf(g.child_jump))));
    } else if (g.relaunch && R_SUCCEEDED(APT_IsRegistered(aptGetMenuAppID(), &home_menu)) && home_menu) {
        aptSetChainloaderToSelf();
    }
    return 0;
}
