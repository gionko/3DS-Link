#!/bin/bash
# wp_slow (2026-12-06): R2 of the receiver (the parker never writes over AM on an Old 3DS) against writer_fn and parker_fn, the REAL code of ConfigApp/titleshare/source/receiver.c,
# in a simulated AM and SD (the original module's banco, TitleShare/share/tests/wp_test.c, made into wp_slow_test.c by gen.py).
#   - scenarios 1, 8 and 14 of the original with the Old rules off (8 and 14 are the valve and the 20 s clause of a New console), scenario 1 also with them on;
#   - scenario 20 (the queue at 80%: the valve) and 21 (an AM begin of 25 s: the clause) on a New console (as before) and on an Old one (never over AM);
#   - two mutants of receiver.c that must fail: the valve not held back on an Old, the clause of 20 s kept on an Old.
# usage (from AzaharLink): Tests/wp_slow_check.sh <out dir>; needs ../TitleShare (the original module): without it the test says so and passes.
set -u
OUT=${1:?out dir}
ORIG=../TitleShare
D=Tests/wp_slow
REC=ConfigApp/titleshare/source/receiver.c
COM=ConfigApp/titleshare/common
if [ ! -f "$ORIG/share/tests/wp_test.c" ]; then
    echo "wp_slow: ../TitleShare non c'e': prova saltata (c'e' nel contenitore di Tests/run.sh)"
    exit 0
fi
W="$OUT/wp_slow"
rm -rf "$W"
mkdir -p "$W/ok" "$W/m1" "$W/m2"

build() { # dir receiver.c
    local dir=$1 rec=$2
    awk '/^\/\/ ---/ && index($0, "installazione in AM (thread)") {on = 1} /^\/\/ ---/ && /ricezione$/ {on = 0} on' "$rec" > "$dir/region.inc"
    [ -s "$dir/region.inc" ] || { echo "*** wp_slow: regione di receiver.c non trovata"; return 1; }
    python3 -I "$D/gen.py" "$ORIG/share/tests/wp_test.c" "$dir/wp_slow_test.c" || return 1
    cp "$D/stubs.h" "$dir/wp_slow_stubs.h"
    gcc -O1 -Wall -pthread -iquote "$ORIG/share/tests/shim" -iquote "$dir" -iquote "$COM" -o "$dir/wp_slow_test" "$dir/wp_slow_test.c"
}

build "$W/ok" "$REC" || exit 1
# mutant 1: on an Old the valve is not mapped to "held back"
sed 's/if(pk->slowSd \&\& gate == TS_GATE_VALVE)/if(0 \&\& pk->slowSd \&\& gate == TS_GATE_VALVE)/' "$REC" > "$W/m1/receiver_m1.c"
cmp -s "$REC" "$W/m1/receiver_m1.c" && { echo "*** wp_slow: mutante 1 non applicato"; exit 1; }
# mutant 2: the limit of an AM operation on an Old stays 20 s
sed 's/return (wt->slowSd || firstWrite) ? TS_AM_STUCK_FIRST_MS : TS_AM_STUCK_MS;/return firstWrite ? TS_AM_STUCK_FIRST_MS : TS_AM_STUCK_MS;/' "$REC" > "$W/m2/receiver_m2.c"
cmp -s "$REC" "$W/m2/receiver_m2.c" && { echo "*** wp_slow: mutante 2 non applicato"; exit 1; }
build "$W/m1" "$W/m1/receiver_m1.c" || exit 1
build "$W/m2" "$W/m2/receiver_m2.c" || exit 1

run() { # dir scenario slow -> exit code in file
    local dir=$1 s=$2 sl=$3
    ( cd "$dir" && timeout 300 ./wp_slow_test "$s" 0 "$sl" > "out_${s}_${sl}.txt" 2>&1; echo $? > "rc_${s}_${sl}") &
}
CASES="1:0 8:0 14:0 1:1 20:0 20:1 21:0 21:1"
for c in $CASES; do run "$W/ok" "${c%:*}" "${c#*:}"; done
run "$W/m1" 20 1
run "$W/m2" 21 1
wait
bad=0
for c in $CASES; do
    s=${c%:*}; sl=${c#*:}
    rc=$(cat "$W/ok/rc_${s}_${sl}")
    if [ "$rc" != "0" ]; then echo "*** wp_slow: scenario $s con regole Old=$sl FALLITO"; tail -5 "$W/ok/out_${s}_${sl}.txt"; bad=1; fi
done
for m in "m1 20" "m2 21"; do
    set -- $m
    rc=$(cat "$W/$1/rc_$2_1")
    if [ "$rc" = "0" ]; then echo "*** wp_slow: il mutante $1 NON e' stato visto dal test (scenario $2)"; bad=1; fi
done
[ $bad = 0 ] && echo "wp_slow: 8 prove superate (scenari 1 8 14 20 21; regole Old spente e accese dove hanno senso) e 2 mutanti visti"
exit $bad
