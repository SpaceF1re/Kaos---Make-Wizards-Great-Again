#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""A virtual FM-1 processor: the machine code of a built firmware, as C this computer can run.
  { objdump -t X.elf; objdump -d -mcpu=r3 X.elf; } | unit/pi32v2.py ROOTS STOPS > cpu.c
Reads JieLi's disassembly (pi32v2, single-precision FPU) of every function that ROOTS (a regular expression) reach by calls
and jumps; calls to names that match STOPS go to the harness (unit/unit.c: hook). Each instruction becomes a line of C on
sixteen registers and one 32-bit memory whose every access is checked. One it does not know stops the translation: nothing
is guessed over. An instruction marked # runs together with the next one, which sees the registers from before both (the
compiler fills arrays with b[r3+14] = r1, r3 = r2 + 36 # b[r3+15] = r1)."""
import re, sys
roots, stops = re.compile(sys.argv[1]), re.compile(sys.argv[2])
F, order, fn, size, base = {}, [], None, {}, 0
for l in sys.stdin:
    l = l.rstrip("\n")
    m = re.match(r"^([0-9a-f]{8}) .{7} (\S+)\s+([0-9a-f]{8}) (\S+)$", l)
    if m:
        if m[2] in (".text", ".ram_text") and int(m[3], 16): size[m[4]] = int(m[1], 16), int(m[1], 16) + int(m[3], 16)
        continue
    m = re.match(r"^([A-Za-z_.$][\w.$]*):\s*$", l)
    if m:
        if m[1].startswith(".GJT"): continue    # a switch's table, inside its function
        fn = m[1]; F[fn] = []; order.append(fn); continue
    if fn is None or not l.strip() or l.startswith("Disassembly of section"): continue
    m = re.match(r"^ *([0-9a-f]{1,8}):\s+((?:[0-9a-f]{2} )+)\s*(.*)$", l)
    if m:
        here = int(m[1], 16)
        if fn in size and not size[fn][0] <= here < size[fn][1]: fn = None; continue    # past its end: constants, or code without a name
        F[fn].append((here, len(m[2].split()), m[3].strip()))
    elif re.match(r"^\s*\}( else \{)?\s*(<.*>)?\s*$", l): F[fn].append((None, 0, l.split("<")[0].strip()))
    else: sys.exit("a line this cannot read: " + repr(l))
# tbb / tbh [r]: a jump by a table of bytes / halfwords after it, r the offset in it, each entry the halfwords from its start
for f in order:
    o, i, new = F[f], 0, []
    while i < len(o):
        a, n, t = o[i]; i += 1
        m = re.fullmatch(r"(tbb|tbh) \[(r\d+)\]", t)
        if not m: new.append((a, n, t)); continue
        w, base, e = 1 if m[1] == "tbb" else 2, a + n, []
        while i < len(o) and o[i][2].startswith("<"):
            assert o[i][1] == w and o[i][0] == base + w * len(e), (f, hex(a))
            e.append(int(re.match(r"< (\d+)", o[i][2])[1])); i += 1
        while e and not e[-1]: e.pop()             # (what fills the last halfword)
        assert e and 2 * min(e) >= w * len(e), (f, hex(a), e)
        new.append((a, n, "table %s %d %s" % (m[2], w, " ".join(str(base + 2 * x) for x in e))))
    F[f] = new
where = {a: f for f in order for a, n, t in F[f] if a is not None}
starts = {F[f][0][0]: f for f in order if F[f] and F[f][0][0] is not None}
TGT = re.compile(r"<[^<>]*? : ([0-9a-f]+) >")
R = r"(r\d+|sp|rets)"; N = r"(-?0x[0-9A-Fa-f]+|-?\d+)"; RN = r"(r\d+|sp|-?0x[0-9A-Fa-f]+|-?\d+)"
def v(x):
    x = x.strip()
    if x == "sp": return "SP"
    if x == "rets": return "RETS"
    if x[0] == "r": return "r[%s]" % x[1:]
    return "0x%Xu" % (int(x, 0) & 0xFFFFFFFF)
def pair(x):
    m = re.fullmatch(r"r(\d+)_r(\d+)", x); assert int(m[1]) == int(m[2]) + 1, x
    return int(m[2])
CMP = {"<": "LT", "<=": "LE", ">": "GT", ">=": "GE", "==": "EQ", "!=": "NE"}
def cond(kind, c):
    m = re.fullmatch(r"\(" + R + " & " + RN + r"\) (==|!=) " + N, c)
    if m: return "(%s & %s) %s %s" % (v(m[1]), v(m[2]), m[3], v(m[4]))
    m = re.fullmatch(r"--" + R + r" != 0", c)
    if m: return "--%s != 0u" % v(m[1])
    m = re.fullmatch(RN + r" (u?)(<=|>=|==|!=|<|>) " + RN, c)
    if not m: raise ValueError(c)
    a, b = v(m[1]), v(m[4])
    if kind == "iff":
        # u: true as well when one of them is no number
        inv = {"<": ">=", "<=": ">", ">": "<=", ">=": "<", "==": "!=", "!=": "=="}[m[3]]
        if m[3] == "!=" and not m[2]: return "FO(%s, %s) && F(%s) != F(%s)" % (a, b, a, b)
        if m[2] and m[3] == "==": return "!FO(%s, %s) || F(%s) == F(%s)" % (a, b, a, b)
        return "!(F(%s) %s F(%s))" % (a, inv, b) if m[2] else "F(%s) %s F(%s)" % (a, m[3], b)
    assert not m[2], c
    return "(int32_t)%s %s (int32_t)%s" % (a, m[3], b) if kind == "ifs" else "%s %s %s" % (a, m[3], b)
def addr(a):
    m = re.fullmatch(R + r"\+" + R + r"<<(\d)", a)
    if m: return "%s + (%s << %s)" % (v(m[1]), v(m[2]), m[3])
    m = re.fullmatch(R + r"\+" + RN, a)
    if m: return "%s + %s" % (v(m[1]), v(m[2]))
    m = re.fullmatch(R, a)
    if m: return v(a)
def regs(s):
    o = []
    for x in s.split(","):
        x = x.strip(); m = re.fullmatch(r"r(\d+)-r(\d+)", x)
        o += ["r%d" % i for i in range(int(m[1]), int(m[2]) - 1, -1)] if m else [x]
    return o
LD = {("", ""): "L32(%s)", ("b", "u"): "L8(%s)", ("b", "s"): "(uint32_t)(int32_t)(int8_t)L8(%s)", ("h", "u"): "L16(%s)", ("h", "s"): "(uint32_t)(int32_t)(int16_t)L16(%s)"}
ST = {"": "S32", "b": "S8", "h": "S16"}
def one(t, a, n, f):
    """(C, targets in this function, the function that goes on elsewhere)"""
    if t in ("}", "} else {"): return t, []
    m = re.fullmatch(r"(ssync|csync|wfe|btbclr|nop|sti|cli)", t)
    if m: return ("cpu_irq(%d);" % (t == "sti") if t in ("sti", "cli") else ";"), []
    if t == "rts": return "return;", []
    if t.startswith("table "):
        q = t.split(); to = [int(x) for x in q[3:]]
        return "n_jump++; switch (%s) { %s default: cpu_bad(\"a switch past its table\", 0x%xu); }" % (v(q[1]), " ".join("case %d: goto L%x;" % (i * int(q[2]), x) for i, x in enumerate(to)), a), to
    m = re.fullmatch(R + " = icfg", t)
    if m: return "%s = ICFG;" % v(m[1]), []
    m = re.fullmatch("icfg = " + R, t)
    if m: return "ICFG = %s; cpu_irq((ICFG & 0x300) != 0);" % v(m[1]), []
    m = re.fullmatch(r"(if|ifs|iff) \((.*)\) \{", t)
    if m: return "if (%s) {" % cond(m[1], m[2]), []
    m = re.fullmatch(r"(?:(if|ifs|iff) \((.*)\) )?goto " + N, t)
    if m:
        to = a + n + int(m[3], 0); assert to == n_target[0], (t, hex(to), hex(n_target[0]))
        g = "{ n_jump++; goto L%x; }" % to if where.get(to) == f else "{ n_jump++; %s(); return; }" % need(to)
        return ("if (%s) %s" % (cond(m[1], m[2]), g) if m[1] else g), [to]
    m = re.fullmatch(r"call " + N, t)
    if m: return "n_jump += 2; CALL(%s, 0x%xu);" % (need(a + n + int(m[1], 0)), a), []
    m = re.fullmatch(r"call " + R, t)
    if m: return "n_jump += 2; cpu_call(%s);" % v(m[1]), []
    m = re.fullmatch(r"\[--sp\] = (?:\{(.*)\}|(\w+))", t)
    if m: return " ".join("SP -= 4; S32(SP, %s);" % v(x) for x in regs(m[1] or m[2])) + " STK;", []
    m = re.fullmatch(r"(?:\{(.*)\}|(\w+)) = \[sp\+\+\]", t)
    if m:
        q = regs(m[1] or m[2])[::-1]
        return " ".join("SP += 4;" if x == "pc" else "%s = L32(SP); SP += 4;" % v(x) for x in q) + (" return;" if "pc" in q else ""), []
    A = r"\[([^\]\+=]+(?:\+[^\]\+=]+)?)\]"
    m = re.fullmatch(R + r" = ([bh]?)" + A + r"(?: \((u|s)\))?", t)
    if m and addr(m[3]): return "%s = %s;" % (v(m[1]), LD[m[2], m[4] or ""] % addr(m[3])), []
    m = re.fullmatch(r"([bh]?)" + A + " = " + RN, t)
    if m and addr(m[2]): return "%s(%s, %s);" % (ST[m[1]], addr(m[2]), v(m[3])), []
    m = re.fullmatch(R + r" = ([bh]?)\[(\+\+)?" + R + r"(\+\+)?=" + RN + r"\](?: \((u|s)\))?", t)
    if m:
        q = LD[m[2], m[7] or ""]; b = v(m[4])
        if m[3]: return "{ uint32_t q_ = %s + %s; uint32_t w_ = %s; %s = q_; %s = w_; }" % (b, v(m[6]), q % "q_", b, v(m[1])), []
        return "{ uint32_t w_ = %s; %s += %s; %s = w_; }" % (q % b, b, v(m[6]), v(m[1])), []
    m = re.fullmatch(r"([bh]?)\[(\+\+)?" + R + r"(\+\+)?=" + RN + r"\] = " + RN, t)
    if m:
        b, s = v(m[3]), ST[m[1]]
        if m[2]: return "{ uint32_t w_ = %s; %s += %s; %s(%s, w_); }" % (v(m[6]), b, v(m[5]), s, b), []
        return "%s(%s, %s); %s += %s;" % (s, b, v(m[6]), b, v(m[5])), []
    m = re.fullmatch(r"(r\d+_r\d+) = d" + A, t)
    if m: k = pair(m[1]); return "{ uint32_t q_ = %s; uint32_t a_ = L32(q_), b_ = L32(q_ + 4); r[%d] = a_; r[%d] = b_; }" % (addr(m[2]), k, k + 1), []
    m = re.fullmatch(r"d" + A + r" = (r\d+_r\d+)", t)
    if m: k = pair(m[2]); return "{ uint32_t q_ = %s; S32(q_, r[%d]); S32(q_ + 4, r[%d]); }" % (addr(m[1]), k, k + 1), []
    m = re.fullmatch(r"d\[(\+\+)?" + R + r"(\+\+)?=" + RN + r"\] = (r\d+_r\d+)", t)
    if m:
        k = pair(m[5]); b = v(m[2]); i = "%s += %s;" % (b, v(m[4]))
        return "%s S32(%s, r[%d]); S32(%s + 4, r[%d]); %s" % (i if m[1] else "", b, k, b, k + 1, "" if m[1] else i), []
    m = re.fullmatch(r"(r\d+_r\d+) = d\[(\+\+)?" + R + r"(\+\+)?=" + N + r"\]", t)
    if m:
        k = pair(m[1]); b = v(m[3]); i = "%s += %s;" % (b, v(m[5]))
        assert int(m[3][1:]) not in (k, k + 1)
        return "%s r[%d] = L32(%s); r[%d] = L32(%s + 4); %s" % (i if m[2] else "", k, b, k + 1, b, "" if m[2] else i), []
    m = re.fullmatch(r"([bh]?)" + A + r" (\+|-|\||&|\^)= " + RN, t)
    if m: return "{ uint32_t q_ = %s; %s(q_, %s %s %s); }" % (addr(m[2]), ST[m[1]], LD[m[1], "u" if m[1] else ""] % "q_", m[3], v(m[4])), []
    m = re.fullmatch(r"(r\d+_r\d+) = " + N, t)
    if m: k = pair(m[1]); x = int(m[2], 0); return "r[%d] = 0x%Xu; r[%d] = 0x%Xu;" % (k, x & 0xFFFFFFFF, k + 1, x >> 32 & 0xFFFFFFFF), []
    m = re.fullmatch(r"(r\d+_r\d+) = (r\d+_r\d+)", t)
    if m: k, j = pair(m[1]), pair(m[2]); return "{ uint32_t a_ = r[%d], b_ = r[%d]; r[%d] = a_; r[%d] = b_; }" % (j, j + 1, k, k + 1), []
    m = re.fullmatch(r"(r\d+_r\d+) = " + R + r" \* " + RN + r"(?: \((u|s)\))?", t)
    if m:
        k = pair(m[1]); c = "(uint64_t)(int64_t)(int32_t)" if m[4] == "s" else "(uint64_t)"
        return "{ uint64_t q_ = %s%s * %s%s; r[%d] = (uint32_t)q_; r[%d] = (uint32_t)(q_ >> 32); }" % (c, v(m[2]), c, v(m[3]), k, k + 1), []
    m = re.fullmatch(R + " = " + RN, t)
    if m: return "%s = %s;" % (v(m[1]), v(m[2])), []
    m = re.fullmatch(R + r" (\+|-|\*|\||&|\^|<<|>>|>>>)= " + RN, t)
    if m: t = "%s = %s %s %s" % (m[1], m[1], m[2], m[3])
    m = re.fullmatch(R + " = " + RN + r" (\+|-|\*|/|%) " + RN + r" \(f\)", t)
    if m and m[3] != "%": return "n_fpu++; %s = U(F(%s) %s F(%s));" % (v(m[1]), v(m[2]), m[3], v(m[4])), []
    m = re.fullmatch(R + " = " + RN + r" (/|%) " + RN + r" \((u|s)\)", t)
    if m: return "%s = DIV%s%s(%s, %s);" % (v(m[1]), "" if m[3] == "/" else "R", m[5], v(m[2]), v(m[4])), []
    m = re.fullmatch(R + " = " + RN + r" (\+|-|\*|\||&|\^) " + RN, t)
    if m: return "%s = %s %s %s;%s" % (v(m[1]), v(m[2]), m[3], v(m[4]), " STK;" if m[1] == "sp" else ""), []
    m = re.fullmatch(R + " = " + R + r" & \(1 << " + R + r"\)", t)
    if m: return "%s = %s & SHL(1u, %s);" % (v(m[1]), v(m[2]), v(m[3])), []
    m = re.fullmatch(R + " = " + R + r" \| \(1 << " + R + r"\)", t)
    if m: return "%s = %s | SHL(1u, %s);" % (v(m[1]), v(m[2]), v(m[3])), []
    m = re.fullmatch(R + " = " + R + r" & ~" + R, t)
    if m: return "%s = %s & ~%s;" % (v(m[1]), v(m[2]), v(m[3])), []
    m = re.fullmatch(r"([bh]?)" + A + r" &= ~" + RN, t)
    if m: return "{ uint32_t q_ = %s; %s(q_, %s & ~%s); }" % (addr(m[2]), ST[m[1]], LD[m[1], "u" if m[1] else ""] % "q_", v(m[3])), []
    m = re.fullmatch(R + " = " + R + r" (<<|>>|>>>) " + RN, t)
    if m: return "%s = %s(%s, %s);" % (v(m[1]), {"<<": "SHL", ">>": "SHR", ">>>": "SAR"}[m[3]], v(m[2]), v(m[4])), []
    m = re.fullmatch(R + r" = " + R + r"\.(b0|l|h) \((u|s)\)", t)
    if m:
        w = {"b0": "8", "l": "16", "h": "16"}[m[3]]; x = v(m[2]) + (" >> 16" if m[3] == "h" else "")
        return ("%s = (uint%s_t)(%s);" % (v(m[1]), w, x) if m[4] == "u" else "%s = (uint32_t)(int32_t)(int%s_t)(%s);" % (v(m[1]), w, x)), []
    m = re.fullmatch(R + r" = ~" + R, t)
    if m: return "%s = ~%s;" % (v(m[1]), v(m[2])), []
    m = re.fullmatch(R + r" = (utof|itof)\(" + R + r"\)", t)
    if m: return "%s = U((float)%s%s);" % (v(m[1]), "(int32_t)" if m[2] == "itof" else "", v(m[3])), []
    m = re.fullmatch(R + r" = (ftoi|ftou)\(" + R + r"\) \(trunc\)", t)
    if m: return "%s = %s(%s);" % (v(m[1]), m[2].upper(), v(m[3])), []
    m = re.fullmatch(R + r" = (fmax|fmin)\(" + R + ", " + R + r"\)", t)
    if m: return "%s = %s(%s, %s);" % (v(m[1]), m[2].upper(), v(m[3]), v(m[4])), []
    m = re.fullmatch(r"\[" + R + r"\+\] = \{(.*)\}", t)      # the last named lowest, the base unchanged (boot_rc_bit shows both)
    if m: return "{ uint32_t q_ = %s; %s }" % (v(m[1]), " ".join("S32(q_ + %d, %s);" % (4 * i, v(x)) for i, x in enumerate(regs(m[2])[::-1]))), []
    m = re.fullmatch(r"\{(.*)\} = \[" + R + r"\+\]", t)
    if m: return "{ uint32_t q_ = %s; %s }" % (v(m[2]), " ".join("%s = L32(q_ + %d);" % (v(x), 4 * i) for i, x in enumerate(regs(m[1])[::-1]))), []
    m = re.fullmatch(R + r" = (smax|smin|umax|umin)\(" + R + ", " + RN + r"\)", t)
    if m: return "%s = %s(%s, %s);" % (v(m[1]), m[2].upper(), v(m[3]), v(m[4])), []
    m = re.fullmatch(R + r" = (uextra|sextra)\(" + R + r", p:(\d+), l:(\d+)\)", t)
    if m: return "%s = %s(%s, %s, %s);" % (v(m[1]), m[2].upper(), v(m[3]), m[4], m[5]), []
    m = re.fullmatch(R + r" <= insert\(" + R + r", p:(\d+), l:(\d+)\)", t)
    if m: return "%s = INSERT(%s, %s, %s, %s);" % (v(m[1]), v(m[1]), v(m[2]), m[3], m[4]), []
    m = re.fullmatch(R + r" = (clz|rev8|abs)\(" + R + r"\)", t)
    if m: return "%s = %s(%s);" % (v(m[1]), m[2].upper(), v(m[3])), []
    m = re.fullmatch(R + r" \+= " + R + r" \* " + RN, t)
    if m: return "%s += %s * %s;" % (v(m[1]), v(m[2]), v(m[3])), []
    raise ValueError(t)
todo, done, body, hooks, bad = [f for f in order if roots.fullmatch(f)], set(), {}, set(), {}
def need(to):
    f = starts.get(to)
    if f is None: raise ValueError("a jump into the middle of %s, %x" % (where.get(to), to))
    if stops.fullmatch(f): hooks.add(f); return "h_" + re.sub(r"\W", "_", f)
    if f not in done: todo.append(f)
    return "v_" + re.sub(r"\W", "_", f)
n_target, count, hazards = [0], 0, []
def written(c): return set(re.findall(r"(r\[\d+\]|SP)\s*(?:[-+]?=)(?!=)", c))
while todo:
    f = todo.pop()
    if f in done: continue
    done.add(f); out, targets, prev = [], set(), None
    for a, n, t in F[f]:
        g = TGT.search(t); n_target[0] = int(g[1], 16) if g else 0
        t = re.sub(r"\s+", " ", TGT.sub("", t)).strip(); par = t.endswith("#"); t = t.rstrip("# ")
        try: c, to = one(t, a, n, f)
        except (ValueError, KeyError, TypeError, AssertionError) as e:
            bad.setdefault(t, (f, a, repr(e)[:90])); c, to = ";", []
        targets |= {x for x in to if where.get(x) == f}
        if prev and a is not None:
            rhs = re.sub(r"^(r\[\d+\]|SP) = ", "", c)
            clash = {x for x in prev if x in rhs}
            if len(clash) > 1 or clash & written(c): hazards.append((f, a, t))
            for x in clash:
                out[-1] = (out[-1][0], "o_ = %s; %s" % (x, out[-1][1]), True); c = c.replace(x, "o_")
        prev = (written(c) if par else None) if a is not None else prev
        out.append((a, c, par)); count += a is not None
    body[f] = (out, targets)
if bad:
    for t, w in bad.items(): print("unknown: %-50s %s %x %s" % (t, *w), file=sys.stderr)
    sys.exit("%d instructions this does not know" % len(bad))
if hazards:
    for h in hazards[:20]: print("together with one it needs: %s %x %s" % h, file=sys.stderr)
    sys.exit("%d pairs need care" % len(hazards))
hooks |= {f for f in order if stops.fullmatch(f) and F[f] and F[f][0][0] is not None and f in size}     # (they may be called through a pointer)
print('#include "cpu.h"')
for f in sorted(done): print("void v_%s(void);" % re.sub(r"\W", "_", f))
for h in sorted(hooks): print("static void h_%s(void) { hook(\"%s\"); }" % (re.sub(r"\W", "_", h), h))
for f in sorted(done):
    out, targets = body[f]; end = max(a for a, c, p in out if a is not None)
    print("void v_%s(void)\n{\n    uint32_t o_; (void)o_;" % re.sub(r"\W", "_", f)); par = False
    for a, c, p in out:
        if a is None: print("    " + c); continue
        print("%s    %s(0x%x); %s" % ("L%x:\n" % a if a in targets else "", "T2" if par else "T", a, c)); par = p
    print("    CPU_END(\"%s\");\n}" % f)
print("const cpu_fn CPU_FN[] = {")
for k, q in (("v_", done), ("h_", hooks)):
    for f in sorted(q): print("    {0x%xu, %s%s}," % (F[f][0][0], k, re.sub(r"\W", "_", f)))
print("    {0, 0}};")
print("%d functions, %d instructions, %d calls out" % (len(done), count, len(hooks)), file=sys.stderr)
