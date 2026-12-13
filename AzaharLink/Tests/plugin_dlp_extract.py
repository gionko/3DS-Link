#!/usr/bin/env python3
# plugin_dlp_extract.py <plugin.cpp> <out.inc>: the Download Play wiring of plugin.cpp (from DlpModeOf - the plugin's names for the Download Play
# column of azl/title_rules.hpp, which the test includes before the slice: 1.1.4, L4 - to the placeholder that closes MakeClntHub, which comes
# right after MakeRealDlpHub, which comes right after MakeDlpHub: 1.1.4, G1), as it is. 1.1.3: also, beside <out.inc>, plugin_dlp_wiring.inc: the block of Plugin::EarlyInit that decides
# by the table which hub a game gets (from the line of the Lobby games to the end of the RealDlp branch), as it is. 1.1.5, the review of 2026-12-08 (R2):
# also plugin_dlp_feed.inc, kChildProgressFragments and Plugin::ServeChildFeed as they are (Tests/plugin_dlp_test.cpp, ChildFeedLogTest). 1.1.5 (issue 14):
# also plugin_dlp_yield.inc, the lines of Plugin::EarlyInit that give UdsHle the rule of the HLE of the title's row, as they are (StatusYieldTest).
import os
import sys

text = open(sys.argv[1], 'rb').read().decode().replace('\r\n', '\n')
start = text.index('DlpGameMode DlpModeOf(u64 title_id) {')
marker = '// <<< end of the Download Play wiring (Tests/plugin_dlp_extract.py)\n'
end = text.index(marker, start) + len(marker)
open(sys.argv[2], 'w').write(text[start:end])
# the decision of EarlyInit: from the line of the Lobby games (pinned) to the first line that closes the chain at its indent
wiring_start = text.index('    if (DlpModeOf(game_id_) == DlpGameMode::Lobby && active_) {\n')
wiring_end = text.index('\n    }\n', wiring_start) + len('\n    }\n')
wiring = text[wiring_start:wiring_end]
if '    } else if (DlpModeOf(game_id_) == DlpGameMode::RealDlp && active_) {\n' not in wiring:
    sys.exit('plugin_dlp_extract.py: the RealDlp branch is not part of the block of the Lobby games in EarlyInit')
if '    } else if (DlpModeOf(game_id_) == DlpGameMode::SystemClient && active_) {\n' not in wiring:
    sys.exit('plugin_dlp_extract.py: the SystemClient branch (1.1.4, G1) is not part of the block of the Lobby games in EarlyInit')
open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[2])), 'plugin_dlp_wiring.inc'), 'w').write(wiring)
# 1.1.5, the review of 2026-12-08 (R2): the line of the log's step of progress and the plugin's thread's side of the child's feed, from its first line
# to the first line that closes it at the column 0, as they are
progress_start = text.index('constexpr u32 kChildProgressFragments = ')
progress_end = text.index('\n', progress_start) + 1
feed_start = text.index('void Plugin::ServeChildFeed() {\n')
feed_end = text.index('\n}\n', feed_start) + len('\n}\n')
open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[2])), 'plugin_dlp_feed.inc'), 'w').write(text[progress_start:progress_end] + text[feed_start:feed_end])
# 1.1.5 (issue 14): the rule of the HLE in EarlyInit, from the line that reads it to the first line that closes a block at the indent of EarlyInit's
# statements (the end of the line of the log), as it is
yield_start = text.index('    const u32 status_yield_ns = title_rules::RulesFor(rules_id_).status_yield_ns;\n')
yield_end = text.index('\n    }\n', yield_start) + len('\n    }\n')
open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[2])), 'plugin_dlp_yield.inc'), 'w').write(text[yield_start:yield_end])
