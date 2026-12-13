#!/bin/bash
# R2 and S1 of the Old 3DS plan (2026-12-06), on the real files of ConfigApp/titleshare/common:
#   store_r2_test  (store.c)  the blocks of another title are dropped while AM works, only on a console that declared itself Old (store_set_slow_sd)
#   sched_s1_test  (sched.c, proto.c)  the READY class byte and the precedence to a slow console
# For each: the cases (green); the same cases with the rule forced off or with a mutant of the source (must be RED); and the "neutrality" proof: with no Old
# declared the answers of a long run are a checksum, pinned here and (when ../TitleShare, the original module, exists) compared with the one the ORIGINAL files give.
# usage (from AzaharLink): Tests/ts_old_rules.sh <out dir>
set -u
OUT=${1:?out dir}
ORIG=../TitleShare
C=ConfigApp/titleshare/common
W="$OUT/ts_old_rules"
rm -rf "$W"
mkdir -p "$W"
PIN_STORE=7a8f6849be3e90f1
PIN_SCHED=1549b40852aca1c7
GCCF="-std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined"
bad=0
fail() { echo "*** ts_old_rules: $*"; bad=1; }

# ---- R2: store.c
gcc $GCCF -I$C Tests/store_r2_test.c $C/store.c $C/win.c $C/proto.c -o "$W/store_r2" || fail "compilazione di store_r2_test"
"$W/store_r2" > "$W/store_r2.out" 2>&1 || { fail "store_r2_test"; tail -5 "$W/store_r2.out"; }
grep -q "RESULT: ok" "$W/store_r2.out" || fail "store_r2_test: manca RESULT: ok"
gcc $GCCF -DRED -I$C Tests/store_r2_test.c $C/store.c $C/win.c $C/proto.c -o "$W/store_r2_red" 2>/dev/null || fail "compilazione di store_r2_test -DRED"
if "$W/store_r2_red" > "$W/store_r2_red.out" 2>&1; then fail "store_r2_test -DRED: il test NON vede la regola spenta"; fi
t=$("$W/store_r2" --trace 2>&1 | tail -1)
[ "${t##* }" = "$PIN_STORE" ] || fail "store_r2_test --trace: '$t' (atteso $PIN_STORE)"
if [ -f "$ORIG/common/store.c" ]; then
    gcc $GCCF -DORIG_STORE -I$ORIG/common Tests/store_r2_test.c $ORIG/common/store.c $ORIG/common/win.c $ORIG/common/proto.c -o "$W/store_r2_orig" 2>/dev/null || fail "compilazione di store_r2_test con lo store ORIGINALE"
    to=$("$W/store_r2_orig" --trace 2>&1 | tail -1)
    [ "${to##* }" = "$PIN_STORE" ] || fail "store ORIGINALE: '$to' (atteso $PIN_STORE): con nessuna Old dichiarata il comportamento e' cambiato"
fi

# ---- S1: sched.c and proto.c
gcc $GCCF -I$C Tests/sched_s1_test.c $C/sched.c $C/proto.c -o "$W/sched_s1" || fail "compilazione di sched_s1_test"
"$W/sched_s1" > "$W/sched_s1.out" 2>&1 || { fail "sched_s1_test"; tail -5 "$W/sched_s1.out"; }
grep -q "RESULT: ok" "$W/sched_s1.out" || fail "sched_s1_test: manca RESULT: ok"
t=$("$W/sched_s1" --trace 2>&1 | tail -1)
[ "${t##* }" = "$PIN_SCHED" ] || fail "sched_s1_test --trace: '$t' (atteso $PIN_SCHED)"
if [ -f "$ORIG/common/sched.c" ]; then
    gcc $GCCF -DORIG_SCHED -I$ORIG/common Tests/sched_s1_test.c $ORIG/common/sched.c $ORIG/common/proto.c -o "$W/sched_s1_orig" 2>/dev/null || fail "compilazione di sched_s1_test con lo schedulatore ORIGINALE"
    to=$("$W/sched_s1_orig" --trace 2>&1 | tail -1)
    [ "${to##* }" = "$PIN_SCHED" ] || fail "schedulatore ORIGINALE: '$to' (atteso $PIN_SCHED): senza lenti dichiarati la sequenza e' cambiata"
fi
# four mutants of the source: each must be seen
mut() { # name file sed-expression extra-define-dir
    local n=$1 f=$2 expr=$3
    mkdir -p "$W/$n"
    cp $C/*.h $C/sched.c $C/proto.c "$W/$n/"
    sed -i "$expr" "$W/$n/$f"
    if cmp -s "$C/$f" "$W/$n/$f"; then fail "mutante $n non applicato"; return; fi
    gcc $GCCF -I"$W/$n" Tests/sched_s1_test.c "$W/$n/sched.c" "$W/$n/proto.c" -o "$W/$n/t" 2>/dev/null || { fail "mutante $n non compila"; return; }
    if "$W/$n/t" > "$W/$n/out" 2>&1; then fail "il mutante $n NON e' visto da sched_s1_test"; fi
}
mut m1 sched.c 's/^\( *\)S->st.slowPicks--;/\1;/'
mut m2 proto.c 's/size_t tail = cls != 0 ? 1 : 0;/size_t tail = 1;/'
mut m3 sched.h 's/#define TS_SLOW_RUN 15 /#define TS_SLOW_RUN 1500 /'
mut m4 proto.c 's/return n > at ? in\[at\] : 0;/return in[at];/'

[ $bad = 0 ] && echo "ts_old_rules: R2 (store) e S1 (sched, proto) superati; regola spenta e 4 mutanti visti; senza Old dichiarata il comportamento e' quello dell'originale (impronte $PIN_STORE, $PIN_SCHED)"
exit $bad
