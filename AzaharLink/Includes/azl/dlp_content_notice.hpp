// The host of the real Download Play (azl/dlp_real_net.hpp) and the CONTENT of its child: what the plugin's thread puts on the host's screen, and
// the log's words for it.
//   H3 (1.1.4): a guest that asks for the content of the child - an Azahar, which has no child of its own - and that the host does not send it to
//      is ejected, as before (1.1.5: the feed did not offer it, or the plugin's thread could not open the child's file or had no memory for the
//      ring, D4: "cannot send"). The game itself still counts that guest and says nothing; the plugin's thread names it on the host's screen,
//      once per guest for the game's run (Plugin::NoteRealDlpHost).
//   1.1.5 (analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md, D9): the host SENDS its child to an Azahar that asks for it (azl/dlp_child_feed.hpp),
//      one at a time; the start, the end and the stop of each send are named on the host's screen (Plugin::ServeChildFeed). The end cannot say
//      that the game was installed - Azahar answers the same whatever its installation did (STUDIO 1.14) - so it says the condition (D1): Azahar
//      installs it only with its system files.
// A console never receives a game through the room: 3DS Link never runs a program that came from the room (D10). Nothing here is a console's.
// The name is the one the room gives the player (its nickname), NEVER a MAC (not on the screen, not in the log); a notice has one ':', the one
// after "3DS Link". Pure: the plugin keeps a ContentNotices and the room's last list of members; Tests/dlp_content_notice_test.cpp holds it.
#pragma once

#include <string>
#include <vector>

#include "azl/common.hpp"
#include "azl/dlp_child_feed.hpp"
#include "azl/room_members.hpp"

namespace azl {
namespace dlp_real {

/// The guests already named on the screen (the plugin's thread only).
class ContentNotices {
public:
    static constexpr u32 kGuests = 16;  // a host has at most 7 clients at a time; 16 different guests in one run is far more than a party
    /// True the first time `guest` is told of, and it is remembered; false for a guest already told of - and for every new one once kGuests
    /// are remembered (at most once per guest: never twice, rather not at all).
    bool First(const Mac& guest) {
        for (u32 i = 0; i < count_; ++i) {
            if (seen_[i] == guest) {
                return false;
            }
        }
        if (count_ >= kGuests) {
            return false;
        }
        seen_[count_++] = guest;
        return true;
    }
    u32 count() const {
        return count_;
    }

private:
    Mac seen_[kGuests] = {};
    u32 count_ = 0;
};

/// The name the room gives `guest` (the nickname of the member with that MAC in its last list), or "" if the room does not list it.
inline std::string GuestName(const std::vector<RoomMemberRow>& members, const Mac& guest) {
    for (const RoomMemberRow& m : members) {
        if (m.mac == guest) {
            return m.nickname;
        }
    }
    return std::string();
}

/// The player a notice names: the room's name, or "a player" when the room does not list it. Never a MAC.
inline std::string NoticeWho(const std::string& name) {
    return name.empty() ? std::string("a player") : name;
}

/// The text on the host's screen for a guest named `name` ("" = the room does not list it: "a player") that asked for the content of the child
/// and is not sent it (H3; the reason is in the log, CauseText). Never a MAC. 12/12: the screen says what the guest can do about it, not why - the
/// reasons are several, some are the host's and some pass (no memory for the ring, the child not found in the game's files, a size the announcement did not
/// carry, an announcement that went out before the title was read); the old words "(it needs its own copy to join)" were the consequence, but read as the reason.
inline std::string ContentNoticeText(const std::string& name) {
    return "3DS Link: cannot send the game to " + NoticeWho(name) + "; it can join with its own copy";
}

/// 1.1.5 (D9): the send of the child to `name` starts (one Azahar at a time: the lobby holds the others meanwhile).
inline std::string SendStartText(const std::string& name) {
    return "3DS Link: sending the game to " + NoticeWho(name) + " (it takes minutes, the others wait)";
}

/// ... it reached `name`: Azahar installs it only with its system files (D1; the host cannot know whether it did).
inline std::string SendEndText(const std::string& name) {
    return "3DS Link: the game reached " + NoticeWho(name) + " (Azahar installs it only with its system files)";
}

/// The words of a stop on the screen (the causes of ChildFeed::Stop).
inline const char* StopWords(ChildFeed::Cause why) {
    switch (why) {
    case ChildFeed::Cause::Lost:
        return "a piece was lost";
    case ChildFeed::Cause::Silence:
        return "no answer";
    case ChildFeed::Cause::Stall:
        return "the host paused";
    case ChildFeed::Cause::Read:
        return "the game's file could not be read";
    case ChildFeed::Cause::Gone:
        return "it left";
    case ChildFeed::Cause::Kicked:
        return "the game let it go";
    case ChildFeed::Cause::Closed:
        return "the lobby closed";
    default:
        return "it stopped";
    }
}

/// ... it did not reach `name` (`why`). The Azahar stays in its download until its player leaves it (it ignores the ejection: STUDIO 1.3), unless
/// it left already.
inline std::string SendStopText(const std::string& name, ChildFeed::Cause why) {
    return "3DS Link: the game did not reach " + NoticeWho(name) + " (" + StopWords(why) + ")" +
           (why == ChildFeed::Cause::Gone ? "" : ", its player must leave and search again");
}

/// A cause in the log's words (no name, no MAC: the log is shared).
inline const char* CauseText(ChildFeed::Cause why) {
    switch (why) {
    case ChildFeed::Cause::None:
        return "none";
    case ChildFeed::Cause::NoSource:
        return "no source (the child's package was not read at the start)";
    case ChildFeed::Cause::Game:
        return "this game does not send its child";
    case ChildFeed::Cause::Child:
        return "it asked for another child";
    case ChildFeed::Cause::Size:
        return "the announcement did not carry the child's size";
    case ChildFeed::Cause::Untitled:
        return "a group of the announcement went out without the title (its count could start from zero)";
    case ChildFeed::Cause::Open:
        return "the child's file did not open (or not within 5 s)";
    case ChildFeed::Cause::Short:
        return "the child's file is shorter than its CIA";
    case ChildFeed::Cause::Memory:
        return "no memory for the ring of 23 KB";
    case ChildFeed::Cause::Read:
        return "a read of the child's file failed";
    case ChildFeed::Cause::Lost:
        return "a fragment was lost (an answer that does not fit)";
    case ChildFeed::Cause::Silence:
        return "no answer for 30 s (90 s on the last probe)";
    case ChildFeed::Cause::Stall:
        return "nothing to send for 30 s (the plugin's thread read nothing: HOME?)";
    case ChildFeed::Cause::Gone:
        return "the client left the network";
    case ChildFeed::Cause::Kicked:
        return "the game's lobby let the client go";
    case ChildFeed::Cause::Closed:
        return "the host's network ended";
    }
    return "unknown";
}

}  // namespace dlp_real
}  // namespace azl
