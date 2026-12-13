#!/usr/bin/env python3
"""Makes the containers Tests/certsdb_test.c reads: synthetic /dbs/certs.db files (DIFF containers) with made-up certificates (random bytes with
the right structure and names: no Nintendo data), in the layouts a console can leave, and broken ones.

  python3 -I Tests/certsdb_fixtures.py <folder>

Writes <folder>/<name>.db and <folder>/cases.txt (first line "good <sha256 of the chain most cases have>"), one line per case:  <name> ok <sha256 of the expected chain>   (the chain is in <name>.chain)
                                                                       <name> err <ERROR NAME> [nosha]
"nosha": the case is run with no SHA-256 expected (an ambiguity is only an error then). The independent oracle: the container is made here
from the logical content (the list of certificates), the reader in C has to give the chain back through the maps.
"""
import hashlib
import os
import random
import struct
import sys

SIGBLK = {0x10000: 0x240, 0x10003: 0x240, 0x10001: 0x140, 0x10004: 0x140, 0x10002: 0x80, 0x10005: 0x80}
BODY = {0: 0x2C0, 1: 0x1C0, 2: 0x100}


def cert(rng, issuer, name, sig, kt):
    s = struct.pack(">I", sig) + rng.randbytes(SIGBLK[sig] - 4)
    body = bytearray(rng.randbytes(BODY[kt]))
    body[0:0x40] = issuer.encode().ljust(0x40, b"\0")
    body[0x40:0x44] = struct.pack(">I", kt)
    body[0x44:0x84] = name.encode().ljust(0x40, b"\0")
    return s + bytes(body)


def sha(b):
    return hashlib.sha256(b).digest()


def al(x, a):
    return (x + a - 1) // a * a


def set_bits(nbytes, bits):
    w = [0] * (nbytes // 4)
    for i, b in enumerate(bits):
        if b:
            w[i >> 5] |= 1 << (31 - (i & 31))
    return struct.pack("<%dI" % len(w), *w)


def l4_of(entries, slack=0, used=None):
    body = b"".join(entries)
    return bytearray(b"CERT" + bytes(4) + struct.pack("<I", len(body) if used is None else used) + bytes(4) + body + bytes(slack))


def build(rng, l4, p, stale=None):
    """The container. p: log2/log3 of the DPFS, logiv (IVFC block), selector, active (descriptor in use), ext (level 4 outside), fill,
    layout, minl3 (level 3 at least that big, like the console's 0x2c00). stale: the data of an older state of the file, written in the copies that are NOT valid."""
    bsiv = 1 << p["logiv"]
    l4pad = bytes(l4)

    def hashes(level):
        return b"".join(sha(level[i:i + bsiv].ljust(bsiv, b"\0")) for i in range(0, len(level), bsiv))

    h3 = hashes(l4pad)
    h2 = hashes(h3)
    h1 = hashes(h2)
    master = hashes(h1)
    o1 = 0
    o2 = al(o1 + len(h1), 32)
    o3 = al(o2 + len(h2), 32)
    o4 = al(o3 + len(h3), bsiv)
    ext = p["ext"]
    vend = o4 + (0 if ext else len(l4pad))
    bs2, bs3 = 1 << p["log2"], 1 << p["log3"]
    l3size = al(max(vend, p.get("minl3", 0)), bs3)
    virt = bytearray(l3size)
    virt[o1:o1 + len(h1)] = h1
    virt[o2:o2 + len(h2)] = h2
    virt[o3:o3 + len(h3)] = h3
    if not ext:
        virt[o4:o4 + len(l4pad)] = l4pad
    svirt = None
    if stale is not None:
        svirt = bytearray(l3size)
        sl4 = bytes(stale)
        so4 = o4
        svirt[so4:so4 + min(len(sl4), l3size - so4)] = sl4[:max(0, l3size - so4)]
    nb3 = l3size // bs3
    l2size = al(al((nb3 + 7) // 8, 4), bs2)
    nb2 = l2size // bs2
    l1size = al((nb2 + 7) // 8, 4)

    def junk(n):
        if p["fill"] == "zero":
            return bytes(n)
        return rng.randbytes(n)

    mode = p["layout"]
    pick = {"c0": lambda i: 0, "c1": lambda i: 1, "alt": lambda i: i & 1, "rnd": lambda i: rng.getrandbits(1),
            "oldlike": lambda i: 1 if 3 <= i < 8 else 0}[mode]
    bits3 = [pick(i) for i in range(nb3)]
    bits2 = [pick(i) for i in range(nb2)]
    map2 = bytearray(set_bits(l2size, bits3))
    map1 = set_bits(l1size, bits2)
    lv3 = [bytearray(junk(l3size)), bytearray(junk(l3size))]
    if svirt is not None:
        lv3 = [bytearray(svirt), bytearray(svirt)]
    for i, c in enumerate(bits3):
        lv3[c][i * bs3:(i + 1) * bs3] = virt[i * bs3:(i + 1) * bs3]
    lv2 = [bytearray(junk(l2size)), bytearray(junk(l2size))]
    for i, c in enumerate(bits2):
        lv2[c][i * bs2:(i + 1) * bs2] = map2[i * bs2:(i + 1) * bs2]
    lv1 = [junk(l1size), junk(l1size)]
    lv1[p["selector"]] = map1
    p1 = 0
    p2 = al(p1 + 2 * l1size, 8)
    p3 = al(p2 + 2 * l2size, bs3)
    part = bytearray(p3 + 2 * l3size)
    part[p1:p1 + 2 * l1size] = bytes(lv1[0]) + bytes(lv1[1])
    part[p2:p2 + 2 * l2size] = bytes(lv2[0]) + bytes(lv2[1])
    part[p3:p3 + 2 * l3size] = bytes(lv3[0]) + bytes(lv3[1])
    extoff = 0
    if ext:
        extoff = al(len(part), bsiv)
        part += bytes(extoff - len(part)) + l4pad
    ivfc = b"IVFC\0\0\2\0" + struct.pack("<Q", len(master))
    for off, size in ((o1, len(h1)), (o2, len(h2)), (o3, len(h3)), (o4, len(l4pad))):
        ivfc += struct.pack("<QQII", off, size, p["logiv"], 0)
    ivfc += struct.pack("<Q", 0x78)
    dpfs = b"DPFS\0\0\1\0"
    for off, size, lg in ((p1, l1size, 0), (p2, l2size, p["log2"]), (p3, l3size, p["log3"])):
        dpfs += struct.pack("<QQII", off, size, lg, 0)
    assert len(ivfc) == 0x78 and len(dpfs) == 0x50
    difi = b"DIFI\0\0\1\0" + struct.pack("<6Q", 0x44, 0x78, 0xBC, 0x50, 0x10C, len(master))
    difi += struct.pack("<BBHQ", 1 if ext else 0, p["selector"], 0, extoff)
    assert len(difi) == 0x44
    table = difi + ivfc + dpfs + master
    tsize = len(table)
    t0 = 0x200
    t1 = al(t0 + tsize, 16)
    partoff = al(t1 + tsize, 0x200)
    hdr = bytearray(partoff)
    tabs = [junk(tsize), junk(tsize)]
    tabs[p["active"]] = table
    hdr[t0:t0 + tsize] = tabs[0]
    hdr[t1:t1 + tsize] = tabs[1]
    hdr[0x100:0x108] = b"DIFF\0\0\3\0"
    struct.pack_into("<5QI", hdr, 0x108, t1, t0, tsize, partoff, len(part), p["active"])
    hdr[0x134:0x154] = sha(table)
    return bytes(hdr) + bytes(part)


def chain_of(rng, cp="CP0000000b"):
    ca = cert(rng, "Root", "CA00000003", 0x10003, 1)
    xs = cert(rng, "Root-CA00000003", "XS0000000c", 0x10004, 1)
    cpc = cert(rng, "Root-CA00000003", cp, 0x10004, 1)
    return ca, xs, cpc


def noise(rng):
    return [cert(rng, "Root", "CA00000004", 0x10003, 1), cert(rng, "Root-CA00000004", "XS00000009", 0x10004, 1),
            cert(rng, "Root-CA00000004", "CP0000000a", 0x10004, 1), cert(rng, "Root-CA00000003", "CP0000000a", 0x10004, 1),
            cert(rng, "Root-CA00000003", "MS00000010", 0x10005, 2), cert(rng, "Root-CA00000004", "XS0000000c", 0x10004, 1),
            cert(rng, "Root", "CA00000099", 0x10000, 0), cert(rng, "Root-CA00000003-MS00000010", "CT9X", 0x10002, 2)]


BASE = {"log2": 7, "log3": 9, "logiv": 9, "selector": 0, "active": 1, "ext": 0, "fill": "rnd", "layout": "oldlike", "minl3": 0x2C00}


def main(out):
    os.makedirs(out, exist_ok=True)
    cases = []

    def add(name, blob, kind, expect_chain=None, err=None, nosha=False):
        open(os.path.join(out, name + ".db"), "wb").write(blob)
        if kind == "ok":
            open(os.path.join(out, name + ".chain"), "wb").write(expect_chain)
            cases.append("%s ok %s" % (name, sha(expect_chain).hex()))
        else:
            cases.append("%s err %s%s" % (name, err, " nosha" if nosha else ""))

    rng = random.Random(20261206)
    ca, xs, cp = chain_of(rng)
    good = ca + xs + cp
    n = noise(rng)

    # A New console's database: the three certificates after the development ones (as the shipped files have them), contiguous, one copy.
    new_entries = [n[0], n[1], n[2], ca, cp, xs]
    add("new_c1", build(rng, l4_of(new_entries, 0x300), dict(BASE, layout="c1", selector=1, active=0)), "ok", good)
    # An Old console's: only the three, the first one half in each copy (the bytes of the file are NOT the certificate), the other copies hold the previous state
    # of the file (older certificates, a CA00000004 among them).
    old_entries = [ca, cp, xs]
    stale = l4_of([n[0], n[1], n[2], cert(rng, "Root", "CA00000003", 0x10003, 1), cert(rng, "Root-CA00000003", "CP0000000b", 0x10004, 1),
                   cert(rng, "Root-CA00000003", "XS0000000c", 0x10004, 1)], 0x300)
    add("old_like", build(rng, l4_of(old_entries, 0x2000), dict(BASE), stale=stale), "ok", good)
    add("old_like_zero", build(rng, l4_of(old_entries, 0x2000), dict(BASE, fill="zero")), "ok", good)
    add("old_like_nozero_sel1", build(rng, l4_of(old_entries, 0x2000), dict(BASE, selector=1, active=0), stale=stale), "ok", good)
    for lay in ("c0", "c1", "alt", "rnd"):
        for fill in ("zero", "rnd"):
            add("lay_%s_%s" % (lay, fill), build(rng, l4_of(new_entries, 0x100), dict(BASE, layout=lay, fill=fill)), "ok", good)
    add("ext_l4", build(rng, l4_of(old_entries, 0x100), dict(BASE, ext=1)), "ok", good)

    # randomized (the geometry and the noise vary)
    for k in range(300):
        r = random.Random(1000 + k)
        a, x, c = chain_of(r)
        sel = [a, x, c] + r.sample(noise(r), r.randrange(0, 9))
        r.shuffle(sel)
        p = {"log2": r.choice([2, 3, 5, 7, 9]), "log3": r.choice([2, 4, 6, 9, 12]), "logiv": r.choice([6, 9, 12]), "selector": r.getrandbits(1),
             "active": r.getrandbits(1), "ext": r.getrandbits(1), "fill": r.choice(["zero", "rnd"]),
             "layout": r.choice(["c0", "c1", "alt", "rnd", "rnd", "rnd"])}
        add("rand_%03d" % k, build(r, l4_of(sel, r.choice([0, 0, 0x100, 0x1000, 0x2000])), p), "ok", a + x + c)

    # the other CP names a title can carry (the app accepts them without the retail SHA-256: not a case of the reader's contract here)

    def bad(name, blob, err, **kw):
        add(name, blob, "err", err=err, **kw)

    base_blob = bytearray(build(rng, l4_of(old_entries, 0x100), dict(BASE)))
    bad("short", bytes(base_blob[:0x100]), "NOT_DIFF")
    disa = bytearray(base_blob)
    disa[0x100:0x104] = b"DISA"
    bad("disa", bytes(disa), "NOT_DIFF")
    nomagic = bytearray(base_blob)
    nomagic[0x100:0x104] = b"XXXX"
    bad("no_magic", bytes(nomagic), "NOT_DIFF")
    bad("truncated_half", bytes(base_blob[:len(base_blob) // 2]), "HEADER")
    bad("truncated_one_byte", bytes(base_blob[:-1]), "HEADER")
    bad("zeros", bytes(0x6000), "NOT_DIFF")
    wrong_difi = bytearray(base_blob)
    t = struct.unpack_from("<Q", wrong_difi, 0x108)[0]
    wrong_difi[t:t + 4] = b"XXXX"
    bad("bad_difi", bytes(wrong_difi), "DIFI")
    # no certificate in the list that matches
    a2, x2, c2 = chain_of(rng)
    bad("missing_ca", build(rng, l4_of([xs, cp, n[0]], 0x100), dict(BASE)), "MISSING_CA")
    bad("missing_xs", build(rng, l4_of([ca, cp, n[3]], 0x100), dict(BASE)), "MISSING_XS")
    bad("missing_cp", build(rng, l4_of([ca, xs, n[3], n[2]], 0x100), dict(BASE)), "MISSING_CP")
    bad("only_dev_chain", build(rng, l4_of([n[0], n[1], n[2]], 0x100), dict(BASE)), "MISSING_CA")
    # a certificate of another size (an RSA-2048 CA where the 4096 one is)
    small_ca = cert(rng, "Root", "CA00000003", 0x10004, 1)
    bad("ca_wrong_size", build(rng, l4_of([small_ca, xs, cp], 0x100), dict(BASE)), "CERT_SIZE")
    # the same certificate twice: nothing changes; twice with other bytes: with a SHA-256 the first is judged, without one it is an error
    add("dup_same", build(rng, l4_of([ca, xs, cp, ca, cp], 0x100), dict(BASE)), "ok", good)
    ca_b = cert(rng, "Root", "CA00000003", 0x10003, 1)
    bad("dup_diff_nosha", build(rng, l4_of([ca, xs, cp, ca_b], 0x100), dict(BASE)), "AMBIGUOUS", nosha=True)
    add("dup_diff_first_right", build(rng, l4_of([ca, xs, cp, ca_b], 0x100), dict(BASE)), "ok", good)
    bad("dup_diff_first_wrong", build(rng, l4_of([ca_b, xs, cp, ca], 0x100), dict(BASE)), "CHAIN_HASH")
    # a chain that is not the one expected
    bad("other_chain", build(rng, l4_of([ca_b, xs, cp], 0x100), dict(BASE)), "CHAIN_HASH")
    # a bad entry after the three certificates: the scan stops, the chain stands
    garbage = l4_of([ca, xs, cp], 0)
    garbage += b"\xde\xad\xbe\xef" + bytes(0x40)
    struct.pack_into("<I", garbage, 8, len(garbage) - 0x10)
    add("garbage_after", build(rng, garbage, dict(BASE)), "ok", good)
    # a bad entry before them
    before = l4_of([ca], 0)
    before += b"\xde\xad\xbe\xef" + bytes(0x40)
    before += xs + cp
    struct.pack_into("<I", before, 8, len(before) - 0x10)
    bad("garbage_before", build(rng, before, dict(BASE)), "CERT_ENTRY")
    # a CERT header that is not one, or says more than the level holds
    nocert = l4_of(old_entries, 0x100)
    nocert[0:4] = b"XXXX"
    bad("no_cert_header", build(rng, nocert, dict(BASE)), "CERT_HDR")
    huge = l4_of(old_entries, 0x100, used=0x7FFFFFF0)
    bad("cert_used_too_big", build(rng, huge, dict(BASE)), "CERT_HDR")
    # unknown signature type / key type in the entry before the three
    weird = l4_of([ca, xs, cp], 0)
    weird_blob = bytearray(weird)
    weird_blob[0x10:0x14] = struct.pack(">I", 0x10009)
    bad("unknown_signature", build(rng, weird_blob, dict(BASE)), "CERT_ENTRY")
    # the selector or the maps out of the level (a bad level 1 size)
    badmap = bytearray(base_blob)
    t = struct.unpack_from("<Q", badmap, 0x110 if struct.unpack_from("<I", badmap, 0x130)[0] == 0 else 0x108)[0]
    dp = struct.unpack_from("<Q", badmap, t + 0x18)[0]
    struct.pack_into("<Q", badmap, t + dp + 8 + 8, 0x7FFFFFFFFFFFFFF0)  # DPFS level 1 size
    bad("dpfs_huge_level", bytes(badmap), "DPFS")
    ivbad = bytearray(base_blob)
    t = struct.unpack_from("<Q", ivbad, 0x110 if struct.unpack_from("<I", ivbad, 0x130)[0] == 0 else 0x108)[0]
    io = struct.unpack_from("<Q", ivbad, t + 8)[0]
    struct.pack_into("<Q", ivbad, t + io + 0x10 + 3 * 0x18 + 8, 0x7FFFFFFFFFFFFFF0)  # IVFC level 4 size
    bad("ivfc4_huge", bytes(ivbad), "IVFC4")

    open(os.path.join(out, "cases.txt"), "w").write("good %s\n" % sha(good).hex() + "\n".join(cases) + "\n")
    print("made %d cases in %s" % (len(cases), out))


if __name__ == "__main__":
    main(sys.argv[1])
