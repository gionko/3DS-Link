#!/usr/bin/env python3
"""ctrtool_check.py -- step 4 of run_checks.sh: the second, independent opinion of ctrtool (tools_ctr/ctrtool) on a built CIA.
A CIA made at home has signatures that ctrtool cannot verify (ticket, TMD, NCCH header for the child, AccessDescriptor of the exheader):
those, and ONLY those, are accepted as FAIL/ERROR, each at most once and on stdout and stderr together. A signature that ctrtool finds
GOOD is no fault: the child built with DLP_AD=file and the hardware fixture carry the AccessDescriptor signed by Nintendo. Any other FAIL or ERROR, an unknown line on stderr, a non-zero exit of ctrtool,
or a missing GOOD line of the hashes it must have checked (content, exheader, ExeFS and its sections; for the child also RomFS and
the three IVFC levels) makes the check fail, so a ctrtool that stops reading the file, or that does not verify any more, is seen too.
stdout and stderr are read apart: in a merged stream ctrtool's lines get glued ("Plain region size: 0x000000[ctrtool::... ERROR] ...").
tools_ctr/ctrtool is a fixed binary (Project_CTR d52c2b0, tools_ctr/LEGGIMI.txt): if it is ever updated and its wording changes,
this check turns red on purpose; read the new output and update the lists below.
Usage: ctrtool_check.py CTRTOOL FILE.cia --kind app|child               (exit 0 = only the expected signature failures)
       ctrtool_check.py CTRTOOL FILE.cia --kind app|child --selftest    (broken copies of FILE.cia must all be refused)"""
import argparse, hashlib, os, re, struct, subprocess, sys, tempfile

SECTIONS = ("CiaHeader", "Certificate Chain", "Ticket", "TitleMetaData", "NCCH", "Extended header", "ExeFS", "IVFC", "RomFS")
# (section, stdout line) that may say (FAIL): the signatures a home-made CIA cannot have. Each at most once (0 = ctrtool found it GOOD).
ALLOWED_FAIL = {
    "app": [("Ticket", "DigitalSignature"), ("TitleMetaData", "DigitalSignature"), ("Extended header", "Signature")],
    "child": [("Ticket", "DigitalSignature"), ("TitleMetaData", "DigitalSignature"), ("NCCH", "Signature"), ("Extended header", "Signature")],
}
# the same signatures, in the same order, as ctrtool reports them on stderr (exact text): a FAIL on stdout goes with its ERROR on stderr
ALLOWED_ERR = {
    "app": ["[ctrtool::CiaProcess ERROR] Signature for Ticket was invalid.",
            "[ctrtool::CiaProcess ERROR] Signature for TitleMetaData was invalid.",
            "[ctrtool::ExHeaderProcess ERROR] Signature for AccessDescriptor was invalid."],
    "child": ["[ctrtool::CiaProcess ERROR] Signature for Ticket was invalid.",
              "[ctrtool::CiaProcess ERROR] Signature for TitleMetaData was invalid.",
              "[ctrtool::NcchProcess ERROR] Signature for NcchHeader was invalid.",
              "[ctrtool::ExHeaderProcess ERROR] Signature for AccessDescriptor was invalid."],
}
# (section, stdout line prefix up to "(GOOD)") that must be there: the hashes ctrtool really checked
REQUIRED_GOOD = {
    "app": [("TitleMetaData", "Hash"), ("NCCH", "Exheader hash"), ("NCCH", "ExeFS hash")],
    "child": [("TitleMetaData", "Hash"), ("NCCH", "Exheader hash"), ("NCCH", "ExeFS hash"), ("NCCH", "RomFS hash"),
              ("IVFC", "Level 0"), ("IVFC", "Level 1"), ("IVFC", "Level 2")],
}
LOG_LINE = re.compile(r"^\[ctrtool::\w+ LOG\] ")
STATUS = re.compile(r"^(.*?)\((GOOD|FAIL)\)")


def problems(ctrtool, cia, kind):
    """The list of reasons why ctrtool's opinion on `cia` is not the expected one (empty = ok)."""
    r = subprocess.run([ctrtool, "-v", "-y", cia], capture_output=True, text=True, errors="replace")
    bad = []
    if r.returncode != 0:
        bad.append(f"ctrtool exit {r.returncode}")
    section, fails, goods, ex_names, ex_goods = None, [], [], 0, 0
    for line in r.stdout.splitlines():
        if line.endswith(":") and line[:-1] in SECTIONS:
            section = line[:-1]
            continue
        m = STATUS.match(line)
        if m:
            label = re.sub(r"^[\s|\\-]+", "", m.group(1)).rstrip(" :")  # "      \- Hash: (GOOD) ..." -> "Hash"
            (goods if m.group(2) == "GOOD" else fails).append((section, label, line.strip()[:90]))
        elif "FAIL" in line or "ERROR" in line:
            bad.append(f"stdout: {line.strip()[:90]}")
        if section == "ExeFS":
            ex_names += line.startswith("Section name:")
            ex_goods += line.startswith("Section hash: (GOOD)")
    sig_fail = dict.fromkeys(ALLOWED_FAIL[kind], 0)
    for sec, label, text in fails:
        if sig_fail.get((sec, label)) == 0:
            sig_fail[(sec, label)] = 1
        else:
            bad.append(f"stdout [{sec}]: {text}")
    sig_err = dict.fromkeys(ALLOWED_ERR[kind], 0)
    for line in r.stderr.splitlines():
        line = line.strip()
        if not line or LOG_LINE.match(line):
            continue
        if sig_err.get(line) == 0:
            sig_err[line] = 1
        else:
            bad.append(f"stderr: {line[:90]}")
    for (sec, label), err in zip(ALLOWED_FAIL[kind], ALLOWED_ERR[kind]):
        if sig_fail[(sec, label)] != sig_err[err]:
            bad.append(f"signature on one stream only: {sec} {label} FAIL x{sig_fail[(sec, label)]}, error x{sig_err[err]}")
    good_keys = [(sec, label) for sec, label, _ in goods]
    for sec, label in REQUIRED_GOOD[kind]:
        if (sec, label) not in good_keys:
            bad.append(f"missing GOOD: {sec} {label}")
    if ex_names == 0 or ex_goods != ex_names:
        bad.append(f"ExeFS: {ex_goods} GOOD section hashes for {ex_names} sections")
    return bad


def broken_copies(cia):
    """Copies of `cia` with one fault each, the kind of fault ctrtool must see (the same as selftest_verify.py)."""
    good = bytearray(open(cia, "rb").read())
    al = lambda x, a=64: (x + a - 1) & ~(a - 1)
    hsz, _, _, cs, ts, ms, _ = struct.unpack_from("<IHHIIII", good, 0)
    om = al(hsz) + al(cs) + al(ts); oc = om + al(ms)
    hb = om + 4 + 0x100 + 0x3C

    def rehash_tmd(d):  # repairs ONLY the TMD chain, so the fault is left to the checks below it
        cr, info = hb + 0x9C4, hb + 0xC4
        size = struct.unpack_from(">Q", d, cr + 8)[0]
        d[cr + 0x10:cr + 0x30] = hashlib.sha256(bytes(d[oc:oc + size])).digest()
        for k in range(64):
            f, c = struct.unpack_from(">HH", d, info + 0x24 * k)
            if c:
                d[info + 0x24 * k + 4:info + 0x24 * k + 0x24] = hashlib.sha256(bytes(d[cr + 0x30 * f:cr + 0x30 * (f + c)])).digest()
        d[hb + 0xA4:hb + 0xC4] = hashlib.sha256(bytes(d[info:info + 0x24 * 64])).digest()

    fx_off = struct.unpack_from("<I", good, oc + 0x1A0)[0] * 0x200
    rf_off = struct.unpack_from("<I", good, oc + 0x1B0)[0] * 0x200
    out = []

    def add(name, fn):
        d = bytearray(good); fn(d); out.append((name, d))

    def flip(d, at, rehash):
        d[at] ^= 1
        if rehash:
            rehash_tmd(d)
    add("one byte of the ExeFS (TMD not repaired)", lambda d: flip(d, oc + fx_off + 0x300, False))
    add("one byte of the ExeFS, TMD repaired", lambda d: flip(d, oc + fx_off + 0x300, True))
    if rf_off:
        add("one byte of the RomFS data, TMD repaired (only IVFC can see it)", lambda d: flip(d, oc + rf_off + 0x1800, True))
    add("cut in half", lambda d: d.__delitem__(slice(len(d) // 2, None)))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ctrtool"); ap.add_argument("cia")
    ap.add_argument("--kind", required=True, choices=sorted(ALLOWED_FAIL))
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if not (os.path.isfile(a.ctrtool) and os.access(a.ctrtool, os.X_OK)):  # e.g. the public tree, which carries only tools_ctr/LEGGIMI.txt
        print(f"NO   ctrtool not found or not executable: {a.ctrtool} (see tools_ctr/LEGGIMI.txt)")
        return 1
    if not a.selftest:
        bad = problems(a.ctrtool, a.cia, a.kind)
        for b in bad:
            print("  FAIL " + b)
        print(("OK   " if not bad else "NO   ") + f"ctrtool on {os.path.basename(a.cia)} ({a.kind}): "
              + ("only the expected signature failures" if not bad else f"{len(bad)} unexpected"))
        return 1 if bad else 0
    missed = 0
    for name, d in broken_copies(a.cia):
        with tempfile.TemporaryDirectory() as t:
            p = os.path.join(t, "broken.cia")
            open(p, "wb").write(bytes(d))
            bad = problems(a.ctrtool, p, a.kind)
        print(("OK   " if bad else "MISSED ") + f"{a.kind} {name}: " + (bad[0] if bad else "accepted"))
        missed += not bad
    return 1 if missed else 0


if __name__ == "__main__":
    sys.exit(main())
