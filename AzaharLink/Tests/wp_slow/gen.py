#!/usr/bin/env python3
# Makes wp_slow_test.c from the original module's banco (TitleShare/share/tests/wp_test.c: writer_fn and parker_fn, the REAL code of the app's receiver.c, against a
# simulated AM and SD, in real time): the original scenarios stay as they are, and the Old 3DS (R2) is switched on with a third argument ("wp_slow_test 8 0 1").
# New scenarios: 20 (the queue at 80%: the valve) and 21 (an AM begin of 25 s: the 20 s clause).
# usage: gen.py <wp_test.c> <out>
import sys
src = open(sys.argv[1], encoding='utf8').read()

def rep(old, new):
    global src
    assert src.count(old) == 1, old
    src = src.replace(old, new)

rep('#include "region.inc"', '#include "wp_slow_stubs.h"\n#include "region.inc"')
rep('static writer_t g_wt;', 'static int g_slow; // R2: 1 = the console is a recognised Old 3DS\nstatic writer_t g_wt;')
rep('    g_pk.wd = 2;\n', '    g_pk.wd = 2;\n    g_wt.slowSd = g_slow;\n    g_pk.slowSd = g_slow;\n')
rep('    g_verbose = argc > 2 && atoi(argv[2]);\n', '    g_verbose = argc > 2 && atoi(argv[2]);\n    g_slow = argc > 3 && atoi(argv[3]);\n    printf("(Old 3DS rules %s)\\n", g_slow ? "ON" : "off");\n')
new_cases = r'''    case 20: { // R2: the queue is at 80% (the valve): a New console writes over AM, an Old one never
        g_queued = g_slots / 10 * 8;
        nr(5, 40, ST_SRC_WIN); nr(0, 0, 0); wr(600, 0);
        nr(5, 40, ST_SRC_WIN); nr(0, 0, 0); wr(600, 0);
        run_scenario("S20 valve (queue at 80%): the parker over AM on a New console, never on an Old one", 400, 0, 1);
        int inAm = 0;
        for(int i = 0; i < g_npst; i++) for(int k = 0; k < g_nact; k++) if(inside(&g_act[k], g_pst[i].t, 3000)) { inAm++; break; }
        printf("  parker steps inside AM: %d, valve steps %u, valve rounds held %u\n", inAm, (unsigned) g_pk.nValve, (unsigned) g_pk.nValveHeld);
        if(g_slow) {
            CHECK(inAm == 0 && g_pk.nValve == 0, "S20 Old: the parker wrote over AM (%d steps, %u by valve)", inAm, (unsigned) g_pk.nValve);
            CHECK(g_pk.nValveHeld > 10, "S20 Old: the valve was never held back (%u)", (unsigned) g_pk.nValveHeld);
        } else {
            CHECK(inAm > 10 && g_pk.nValve > 10 && g_pk.nValveHeld == 0, "S20 New: the valve does not work as before (%d steps, %u by valve, %u held)", inAm, (unsigned) g_pk.nValve, (unsigned) g_pk.nValveHeld);
        }
        break;
    }
    case 21: { // R2: an AM begin that takes 25 s (the old title is deleted first): the 20 s clause lets a New console's parker in, an Old one's waits 60 s
        g_begin = (amst_t) {25000, 0};
        nr(5, 40, ST_SRC_WIN); nr(0, 0, 0); wr(100, 0);
        run_scenario("S21 begin of 25 s: the clause at 20 s on a New console, 60 s on an Old one", 600, 0, 1);
        int inAm = 0;
        for(int i = 0; i < g_npst; i++) for(int k = 0; k < g_nact; k++) if(inside(&g_act[k], g_pst[i].t, 3000)) { inAm++; break; }
        printf("  parker steps inside AM: %d, by clause %u\n", inAm, (unsigned) g_pk.nClause);
        if(g_slow) {
            CHECK(inAm == 0 && g_pk.nClause == 0, "S21 Old: the parker wrote over a 25 s begin (%d steps, %u by clause)", inAm, (unsigned) g_pk.nClause);
        } else {
            CHECK(g_pk.nClause >= 10, "S21 New: the clause at 20 s does not work as before (%u)", (unsigned) g_pk.nClause);
        }
        break;
    }
'''
rep('    default:\n        printf("scenario sconosciuto\\n");', new_cases + '    default:\n        printf("scenario sconosciuto\\n");')
open(sys.argv[2], 'w', encoding='utf8').write(src)
