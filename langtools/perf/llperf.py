#!/usr/bin/env python3
"""Level L & RXVM Performance Toolkit (llperf).

Subcommands:
  scan     Static Level L / Level B performance & anti-pattern scanner
           (read-only non-expose composite args, loose string comparisons,
            word()/wordpos() hot BIFs & quadratic word loops, || composite keys,
            and recursive methods/procedures).
  profile  Run rxbvm_audit (sample + census) on an RXVM command and print report.
  report   Format existing rxbvm_audit JSON file(s) and optional JIT .o object.
  scale    Source-overlay-free asymptotic scaling probe (alpha = log2(W(2N)/W(N))).
"""

import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


SCALAR_TYPES = {
    ".int", ".float", ".decimal", ".string", ".boolean", ".binary",
}

MUTATING_METHOD_PREFIXES = (
    "set", "add", "append", "prepend", "push", "pop", "put", "insert",
    "remove", "delete", "clear", "reset", "write", "emit", "record",
    "mark", "inc", "dec", "grow", "reserve", "bind", "unlink", "retire",
    "finish", "seal", "solve", "update", "merge", "register", "consume",
    "advance", "enter", "leave", " note", "charge", "debit", " touch",
)

MUTATING_ARRAY_BIFS = {
    "intarrayappend", "intarrayinsert", "intarraydelete",
    "stringarrayappend", "stringarrayinsert", "stringarraydelete",
    "objectarrayappend", "objectarrayprepend", "objectarrayinsert", "objectarraydelete",
}


def opcode_family(name: str) -> str:
    if name.startswith(("CALL", "DCALL", "SWAPCALL", "SETTPCALL", "SETTPSWAPCALL", "RET", "SRCF")):
        return "calls_returns"
    if "ATTR" in name or name.startswith(("UNLINK", "PRIVATE_R1_RELINK", "PRIVATE_R2_COPYATTR", "LINKTO")):
        return "object_attributes_links"
    if "REF" in name or name in ("ENDLIFE_REG",):
        return "references_lifetimes"
    if name.startswith(("REQ_", "RNE_", "SEQ_", "SNE_", "SGT_", "SLT_", "CONCAT", "APPEND",
                        "STRLEN", "SUBSTR", "PARSE", "FNDBLNK", "FNDNBLNK", "STR", "TRIM", "ITOS", "STOI")):
        return "strings_parsing_loose_cmp"
    if name.startswith(("COPY_", "ICOPY_", "SCOPY_", "BCOPY_", "MOVE_", "NULL", "SWAP", "SETTP", "LOADSETTP")):
        return "copies_swaps_resets_flags"
    if name.startswith(("BR", "BEQ", "BNE", "BGT", "BGE", "BLT", "BLE", "BCT", "BCF", "IGTBR", "ILTBR", "JUMP")):
        return "branches_jumps"
    if name.startswith(("IADD", "ISUB", "IMUL", "IDIV", "IMOD", "IEQ", "INE", "IGT", "IGE", "ILT", "ILE",
                        "INC", "DEC", "LOAD_REG_INT", "BTOI", "ITOB", "AND", "OR", "XOR")):
        return "integer_scalar_alu"
    if name.startswith(("FADD", "FSUB", "FMUL", "FDIV", "FEQ", "FNE", "FGT", "FGTE", "FLT", "FLTE", "ITOF", "FTOI")):
        return "float_scalar_alu"
    if name.startswith(("DADD", "DSUB", "DMUL", "DDIV", "DEQ", "DNE", "DGT", "DLT", "DTOS", "STOD", "NUM")):
        return "decimal_numeric_context"
    if "STEM" in name:
        return "stems"
    return "other_vm_ops"


def clean_name(name: str) -> str:
    return name[1:] if name.startswith("§") else name


def canonicalize_procs(data: dict) -> dict:
    out = dict(data)
    by_k = {}
    old_to_new = {}
    next_id = 1
    for p in data["procedures"]:
        k = (p["native"], p["module_id"], p["start_pc"], p["name"])
        if k not in by_k:
            np = dict(p)
            np["id"] = next_id
            next_id += 1
            by_k[k] = np
        else:
            np = by_k[k]
            for fld in ("excl_samples", "incl_samples", "root_excl_samples", "root_incl_samples",
                        "calls", "returns", "root_calls", "recursive_calls", "self_insns",
                        "root_self_insns", "subtree_insns", "backedges", "ref_dirty_returns",
                        "ref_slots_scanned", "memo_probes", "memo_arg_hits", "memo_same_res_hits",
                        "memo_diff_res_hits"):
                np[fld] += p[fld]
            np["max_depth"] = max(np["max_depth"], p["max_depth"])
        old_to_new[p["id"]] = np["id"]
    out["procedures"] = list(by_k.values())
    edges = {}
    for e in data["edges"]:
        c = old_to_new.get(e["caller"], e["caller"])
        d = old_to_new.get(e["callee"], e["callee"])
        row = edges.setdefault((c, d), {"caller": c, "callee": d, "samples": 0, "root_samples": 0, "calls": 0})
        row["samples"] += e["samples"]
        row["root_samples"] += e["root_samples"]
        row["calls"] += e["calls"]
    out["edges"] = list(edges.values())
    loops = []
    for l in data["loops"]:
        nl = dict(l)
        nl["proc"] = old_to_new.get(l["proc"], l["proc"])
        loops.append(nl)
    out["loops"] = loops
    return out


def merge_sample_and_census(sample: dict, census: dict) -> dict:
    sample = canonicalize_procs(sample)
    out = canonicalize_procs(census)
    out["elapsed_ns"] = sample["elapsed_ns"]
    out["sample_enabled"] = 1
    out["total_samples"] = sample["total_samples"]
    out["root_samples"] = sample["root_samples"]
    sp_by_key = {(p["module_id"], p["start_pc"], p["name"]): p for p in sample["procedures"]}
    for p in out["procedures"]:
        sp = sp_by_key.get((p["module_id"], p["start_pc"], p["name"]))
        if sp:
            for k in ("excl_samples", "incl_samples", "root_excl_samples", "root_incl_samples"):
                p[k] = sp[k]
    so_by_op = {o["opcode"]: o for o in sample["opcodes"]}
    seen_ops = set()
    for o in out["opcodes"]:
        seen_ops.add(o["opcode"])
        so = so_by_op.get(o["opcode"])
        if so:
            o["samples"] = so["samples"]
            o["root_samples"] = so["root_samples"]
    for op, so in so_by_op.items():
        if op not in seen_ops:
            out["opcodes"].append(so)
    sp_id_to_key = {p["id"]: (p["module_id"], p["start_pc"], p["name"]) for p in sample["procedures"]}
    cp_key_to_id = {(p["module_id"], p["start_pc"], p["name"]): p["id"] for p in out["procedures"]}
    ce_by_pair = {(e["caller"], e["callee"]): e for e in out["edges"]}
    for se in sample["edges"]:
        ck = cp_key_to_id.get(sp_id_to_key.get(se["caller"]))
        dk = cp_key_to_id.get(sp_id_to_key.get(se["callee"]))
        if ck and dk:
            ce = ce_by_pair.get((ck, dk))
            if ce:
                ce["samples"] = se["samples"]
                ce["root_samples"] = se["root_samples"]
            else:
                out["edges"].append({"caller": ck, "callee": dk, "samples": se["samples"],
                                     "root_samples": se["root_samples"], "calls": 0})
    return out


def report_audit(data: dict, top: int) -> None:
    elapsed_s = data["elapsed_ns"] / 1e9
    tot_samp = data["total_samples"] or 1
    root_samp = data["root_samples"]
    tot_insns = data["total_insns"]
    root_insns = data["root_insns"]
    root_filter = data["root_filter"]

    procs = {p["id"]: p for p in data["procedures"]}
    tot_calls = sum(p["calls"] for p in procs.values() if not p["native"])
    tot_native_calls = sum(p["calls"] for p in procs.values() if p["native"])
    tot_backedges = sum(p["backedges"] for p in procs.values())

    print("=== 1. WHOLE-COMMAND & SUBTREE OVERVIEW ===")
    print(f"Elapsed: {elapsed_s:.3f}s | Samples: {data['total_samples']:,} | "
          f"Bytecode insns: {tot_insns:,} ({tot_insns / max(elapsed_s, 1e-9) / 1e6:.1f} MIPS)")
    print(f"Bytecode calls: {tot_calls:,} (avg {tot_insns / max(tot_calls, 1):.1f} insns/call) | "
          f"Native plugin calls: {tot_native_calls:,} | Loop backedges: {tot_backedges:,} "
          f"(1 backedge per {tot_insns / max(tot_backedges, 1):.1f} insns)")
    if root_filter:
        print(f"Subtree filter '{root_filter}': "
              f"CPU samples = {root_samp:,}/{data['total_samples']:,} ({100 * root_samp / tot_samp:.1f}%), "
              f"Insns = {root_insns:,}/{max(tot_insns, 1):,} ({100 * root_insns / max(tot_insns, 1):.1f}%)")

    vs = data.get("value_shapes", {})
    if vs.get("copy_total") or vs.get("loose_cmp_total") or vs.get("ret_reg_total"):
        print("\n=== 2. DYNAMIC VALUE & FAST-PATH SPECIALIZATION POTENTIAL ===")
        if vs.get("copy_total"):
            ct = vs["copy_total"]
            print(f"COPY_REG_REG ({ct:,}): scalar={100*vs['copy_scalar']/ct:.1f}%, "
                  f"string={100*vs['copy_string']/ct:.1f}%, object={100*vs['copy_object']/ct:.1f}%, "
                  f"ref={100*vs['copy_reference']/ct:.1f}%")
        if vs.get("ret_reg_total"):
            rt = vs["ret_reg_total"]
            print(f"RET_REG ({rt:,}): scalar={100*vs['ret_reg_scalar']/rt:.1f}%, "
                  f"string={100*vs['ret_reg_string']/rt:.1f}%, object={100*vs['ret_reg_object']/rt:.1f}%, "
                  f"ref={100*vs['ret_reg_reference']/rt:.1f}%")
        if vs.get("loose_cmp_total"):
            lt = vs["loose_cmp_total"]
            print(f"REQ/RNE const-string ({lt:,}): non-numeric-ASCII fast-path={100*vs['loose_cmp_fast_ascii']/lt:.1f}%")

    print("\n=== 3. OPCODE FAMILY BREAKDOWN ===")
    fam = {}
    for op in data["opcodes"]:
        f = opcode_family(op["name"])
        row = fam.setdefault(f, [0, 0, 0, 0])
        row[0] += op["samples"]
        row[1] += op["root_samples"]
        row[2] += op["count"]
        row[3] += op["root_count"]
    for f, (s, rs, c, rc) in sorted(fam.items(), key=lambda kv: (-kv[1][0], -kv[1][2])):
        print(f"  {f:<28} CPU={100*s/tot_samp:5.1f}% (root {100*rs/max(root_samp,1):5.1f}%) | "
              f"insns={c:11,} ({100*c/max(tot_insns,1):5.1f}%)")

    print(f"\n=== 4. TOP {top} INDIVIDUAL OPCODES (BY CPU SAMPLES / COUNT) ===")
    for op in sorted(data["opcodes"], key=lambda o: (-o["samples"], -o["count"]))[:top]:
        print(f"  {op['name']:<32} CPU={100*op['samples']/tot_samp:5.1f}% "
              f"(root {100*op['root_samples']/max(root_samp,1):5.1f}%) | count={op['count']:11,}")

    print(f"\n=== 5. TOP {top} PROCEDURES BY INCLUSIVE CPU % ===")
    for p in sorted(procs.values(), key=lambda x: (-x["incl_samples"], -x["subtree_insns"]))[:top]:
        flags = []
        if p["native"]:
            flags.append("NATIVE")
        if p["inst_span"] > 512:
            flags.append(f"span={p['inst_span']}>512")
        if p["locals"] > 40:
            flags.append(f"locals={p['locals']}>40")
        if p["recursive_calls"]:
            flags.append(f"rec(d={p['max_depth']})")
        tag = f" [{' '.join(flags)}]" if flags else ""
        avg_self = p["self_insns"] / max(p["calls"], 1)
        print(f"  incl={100*p['incl_samples']/tot_samp:5.1f}% excl={100*p['excl_samples']/tot_samp:5.1f}% | "
              f"calls={p['calls']:9,} self/call={avg_self:6.1f} backedges={p['backedges']:8,} | "
              f"{clean_name(p['name'])}{tag}")

    print(f"\n=== 6. TOP {top} PROCEDURES BY EXCLUSIVE (SELF) CPU % ===")
    for p in sorted(procs.values(), key=lambda x: (-x["excl_samples"], -x["self_insns"]))[:top]:
        avg_self = p["self_insns"] / max(p["calls"], 1)
        ref_note = f" ref_scan={p['ref_slots_scanned']:,}" if p["ref_slots_scanned"] else ""
        print(f"  excl={100*p['excl_samples']/tot_samp:5.1f}% incl={100*p['incl_samples']/tot_samp:5.1f}% | "
              f"calls={p['calls']:9,} self_insns={p['self_insns']:10,} ({avg_self:5.1f}/call) "
              f"backedges={p['backedges']:8,}{ref_note} | {clean_name(p['name'])}")

    print(f"\n=== 7. TOP {top} HOT CALL EDGES (BY INCLUSIVE CPU % / CALLS) ===")
    for e in sorted(data["edges"], key=lambda x: (-x["samples"], -x["calls"]))[:top]:
        caller = clean_name(procs[e["caller"]]["name"]) if e["caller"] in procs else "?"
        callee = clean_name(procs[e["callee"]]["name"]) if e["callee"] in procs else "?"
        print(f"  CPU={100*e['samples']/tot_samp:5.1f}% | calls={e['calls']:9,} | {caller} -> {callee}")

    memo_cands = []
    for p in procs.values():
        if p["memo_probes"] >= 500 and p["memo_same_res_hits"] > 0:
            avg_sub = p["subtree_insns"] / max(p["calls"], 1)
            est_saved = p["memo_same_res_hits"] * avg_sub
            memo_cands.append((est_saved, p))
    if memo_cands:
        print(f"\n=== 8. ALGORITHMIC REDUNDANCY / REPEATED-CALL CANDIDATES ===")
        for est_saved, p in sorted(memo_cands, key=lambda x: -x[0])[:min(top, 15)]:
            hit_pct = 100 * p["memo_arg_hits"] / p["memo_probes"]
            pure_pct = 100 * p["memo_same_res_hits"] / max(p["memo_arg_hits"], 1)
            impure = " IMPURE-DIFF!" if p["memo_diff_res_hits"] else ""
            print(f"  est_redundant_insns={est_saved:11,.0f} ({100*est_saved/max(tot_insns,1):4.1f}% of total) | "
                  f"calls={p['calls']:8,} repeat_args={hit_pct:5.1f}% same_res={pure_pct:5.1f}%{impure} | "
                  f"{clean_name(p['name'])}")


def report_jit_object(obj_path: Path, objdump: str) -> None:
    dis = subprocess.check_output([objdump, "-d", "--no-show-raw-insn", str(obj_path)], text=True)
    funcs = {}
    cur = None
    for line in dis.splitlines():
        m = re.match(r"^[0-9a-f]+\s+<([^>]+)>:", line)
        if m:
            cur = m.group(1)
            funcs[cur] = []
        elif cur and re.match(r"^\s+[0-9a-f]+:\s+\S+", line):
            funcs[cur].append(line.strip())
    print(f"\n=== JIT OBJECT CODE AMPLIFICATION ({obj_path.name}, {obj_path.stat().st_size:,} bytes) ===")
    tot_i = tot_acq = tot_calls = tot_ld = tot_st = tot_br = 0
    rows = []
    for name, insns in funcs.items():
        acq = sum(1 for x in insns if re.search(r"\t(ldar|ldapr|dmb)", x))
        calls = sum(1 for x in insns if re.search(r"\t(bl|blr)\t", x))
        lds = sum(1 for x in insns if re.search(r"\t(ldr|ldp|ldur|ldar|ldapr)", x))
        sts = sum(1 for x in insns if re.search(r"\t(str|stp|stur|stlr)", x))
        brs = sum(1 for x in insns if re.search(r"\t(b\.|cbz|cbnz|tbz|tbnz|b\t)", x))
        tot_i += len(insns); tot_acq += acq; tot_calls += calls
        tot_ld += lds; tot_st += sts; tot_br += brs
        rows.append((len(insns), name, acq, calls, lds, sts, brs))
    print(f"Total functions: {len(funcs)} | Native insns: {tot_i:,} | Acquire barriers: {tot_acq:,} | "
          f"Calls: {tot_calls:,} | Loads: {tot_ld:,} | Stores: {tot_st:,} | Branches: {tot_br:,}")
    for n, name, acq, calls, lds, sts, brs in sorted(rows, reverse=True)[:15]:
        print(f"  {name:<26} insns={n:5,} acq={acq:4,} calls={calls:3,} ld={lds:4,} st={sts:4,} br={brs:4,}")


def strip_comments_preserve_lines(text: str) -> list[str]:
    """Strip /* ... */ block comments and -- line comments while keeping line count."""
    out = []
    in_block = 0
    in_str = None
    lines = text.splitlines()
    for line in lines:
        s = line.lstrip()
        if in_block == 0 and s.startswith("*"):
            out.append("")
            continue
        buf = []
        i = 0
        n = len(line)
        while i < n:
            ch = line[i]
            nxt = line[i + 1] if i + 1 < n else ""
            if in_block > 0:
                if ch == "/" and nxt == "*":
                    in_block += 1
                    i += 2
                elif ch == "*" and nxt == "/":
                    in_block -= 1
                    i += 2
                else:
                    i += 1
                continue
            if in_str:
                buf.append(ch)
                if ch == in_str:
                    if nxt == in_str:
                        buf.append(nxt)
                        i += 2
                        continue
                    in_str = None
                i += 1
                continue
            if ch in ("'", '"'):
                in_str = ch
                buf.append(ch)
                i += 1
                continue
            if ch == "/" and nxt == "*":
                in_block += 1
                i += 2
                continue
            if ch == "-" and nxt == "-":
                break
            buf.append(ch)
            i += 1
        out.append("".join(buf))
    return out


def blank_strings(line: str) -> str:
    """Replace string literal interiors with spaces for identifier/assignment scanning."""
    out = []
    in_str = None
    i = 0
    n = len(line)
    while i < n:
        ch = line[i]
        nxt = line[i + 1] if i + 1 < n else ""
        if in_str:
            if ch == in_str:
                if nxt == in_str:
                    out.append("  ")
                    i += 2
                    continue
                in_str = None
                out.append(ch)
            else:
                out.append(" ")
            i += 1
        else:
            if ch in ("'", '"'):
                in_str = ch
            out.append(ch)
            i += 1
    return "".join(out)


RE_PROC_HDR = re.compile(r"^\s*([A-Za-z0-9_§]+)\s*:\s*(method|procedure|factory)\b", re.I)
RE_CLASS_HDR = re.compile(r"^\s*([A-Za-z0-9_§]+)\s*:\s*class\b", re.I)
RE_ARG_LINE = re.compile(r"^\s*arg\b(.*)$", re.I)
RE_LOOSE_STR = re.compile(r"""(?<![=!<>\\])(=|<>|\\=)(?!=)\s*(['"])([^'"]*)\2""")
RE_WORD_BIF = re.compile(r"\b(word|words|wordpos|subword|wordindex|wordlength)\s*\(", re.I)
RE_QUAD_WORDS = re.compile(r"\bdo\s+([A-Za-z0-9_]+)\s*=.*\bto\s+words\s*\(\s*([A-Za-z0-9_.]+)\s*\)", re.I)
RE_CONCAT_KEY = re.compile(r"""\|\|\s*(['"])[:|~/ ]\1\s*\|\|""")


def is_numeric_literal_str(val: str) -> bool:
    s = val.strip()
    if not s:
        return False
    try:
        float(s)
        return True
    except ValueError:
        return False


def check_param_readonly(pname: str, body_nolit: list[str]) -> bool:
    """Return True if composite parameter pname is provably never mutated in body_nolit."""
    esc = re.escape(pname)
    re_assign = re.compile(rf"(?<![A-Za-z0-9_.]){esc}\s*(?:\[[^\]]*\])?\s*=(?!=)")
    re_mut_method = re.compile(rf"(?<![A-Za-z0-9_.]){esc}\s*\.\s*([A-Za-z0-9_]+)\s*\(", re.I)
    re_mut_bif = re.compile(r"\b([A-Za-z0-9_]+)\s*\(\s*" + esc + r"\b", re.I)
    re_call_pass = re.compile(rf"\bcall\s+[A-Za-z0-9_.]+\s+[^;\n]*\b{esc}\b", re.I)
    for ln in body_nolit:
        if re_assign.search(ln):
            return False
        for mm in re_mut_method.finditer(ln):
            mname = mm.group(1).lower()
            if mname.startswith(MUTATING_METHOD_PREFIXES):
                return False
        for mb in re_mut_bif.finditer(ln):
            if mb.group(1).lower() in MUTATING_ARRAY_BIFS:
                return False
        if re_call_pass.search(ln):
            return False
    return True


def scan_file(path: Path, root: Path) -> dict:
    raw = path.read_text(encoding="utf-8", errors="replace")
    clean_lines = strip_comments_preserve_lines(raw)
    nolit_lines = [blank_strings(ln) for ln in clean_lines]

    findings = []
    cur_class = ""
    blocks = []
    cur_block = None

    for idx, ln in enumerate(clean_lines):
        cm = RE_CLASS_HDR.match(ln)
        if cm:
            cur_class = cm.group(1)
            continue
        pm = RE_PROC_HDR.match(ln)
        if pm:
            if cur_block is not None:
                cur_block["end"] = idx
                blocks.append(cur_block)
            cur_block = {
                "class": cur_class,
                "name": pm.group(1),
                "kind": pm.group(2).lower(),
                "start": idx,
                "end": len(clean_lines),
            }
    if cur_block is not None:
        blocks.append(cur_block)

    # Scan each procedure/method block
    for b in blocks:
        s, e = b["start"], b["end"]
        bname = f"{b['class']}.{b['name']}" if b["class"] else b["name"]
        body_clean = clean_lines[s + 1:e]
        body_nolit = nolit_lines[s + 1:e]

        # 1. Check arg declarations (handle multi-line continuation with trailing comma)
        i = 0
        arg_end_rel = 0
        while i < len(body_clean):
            am = RE_ARG_LINE.match(body_clean[i])
            if am:
                arg_text = am.group(1)
                arg_line_no = s + 2 + i
                while arg_text.rstrip().endswith(",") and i + 1 < len(body_clean):
                    i += 1
                    arg_text += " " + body_clean[i].strip()
                arg_end_rel = i + 1
                for part in arg_text.split(","):
                    p = part.strip()
                    if not p or "=" not in p:
                        continue
                    lhs, rhs = p.split("=", 1)
                    lhs_toks = lhs.strip().split()
                    rhs_type = rhs.strip().lower()
                    has_expose = any(t.lower() == "expose" for t in lhs_toks)
                    pname = lhs_toks[-1].lstrip("?") if lhs_toks else ""
                    is_array = "[" in rhs_type
                    is_reference = rhs_type == "reference" or rhs_type.startswith("reference ")
                    is_scalar_default = (not is_array) and (not is_reference) and (not rhs_type.startswith("."))
                    is_scalar = (not is_array) and (
                        any(rhs_type.startswith(sc) for sc in SCALAR_TYPES)
                        or is_scalar_default
                    )
                    if not has_expose and not is_scalar and not is_reference and pname:
                        ro = check_param_readonly(pname, body_nolit[arg_end_rel:])
                        findings.append({
                            "kind": "safe-expose-arg" if ro else "mutated-val-arg",
                            "line": arg_line_no,
                            "proc": bname,
                            "detail": f"arg {pname} = {rhs.strip()}",
                        })
            elif body_clean[i].strip():
                break
            i += 1

        # 2. Check self-recursion, loose string comparisons, word BIFs, quadratic word loops, || keys
        esc_self = re.escape(b["name"])
        re_self_call = re.compile(rf"(?<![A-Za-z0-9_]){esc_self}\s*\(", re.I)
        active_word_loop_var = None
        for rel_i, ln in enumerate(body_clean):
            lno = s + 2 + rel_i
            nln = body_nolit[rel_i]
            if rel_i >= arg_end_rel and re_self_call.search(nln):
                findings.append({
                    "kind": "self-recursion",
                    "line": lno,
                    "proc": bname,
                    "detail": ln.strip()[:90],
                })
            for lm in RE_LOOSE_STR.finditer(ln):
                op, _, lit = lm.groups()
                if not is_numeric_literal_str(lit):
                    findings.append({
                        "kind": "loose-str-cmp",
                        "line": lno,
                        "proc": bname,
                        "detail": f"{op} '{lit}'",
                    })
            qm = RE_QUAD_WORDS.search(nln)
            if qm:
                active_word_loop_var = (qm.group(1).lower(), qm.group(2).lower(), lno)
            for wm in RE_WORD_BIF.finditer(nln):
                wfn = wm.group(1).lower()
                is_quad = (
                    active_word_loop_var is not None
                    and wfn == "word"
                    and re.search(
                        rf"\bword\s*\(\s*{re.escape(active_word_loop_var[1])}\s*,\s*{re.escape(active_word_loop_var[0])}\b",
                        nln,
                        re.I,
                    )
                )
                findings.append({
                    "kind": "quad-word-loop" if is_quad else "word-bif",
                    "line": lno,
                    "proc": bname,
                    "detail": ln.strip()[:90],
                })
            if RE_CONCAT_KEY.search(ln):
                findings.append({
                    "kind": "composite-str-key",
                    "line": lno,
                    "proc": bname,
                    "detail": ln.strip()[:90],
                })

    rel_path = str(path.relative_to(root)) if path.is_relative_to(root) else str(path)
    counts = {}
    for f in findings:
        counts[f["kind"]] = counts.get(f["kind"], 0) + 1
    return {
        "file": rel_path,
        "loc": len(clean_lines),
        "counts": counts,
        "findings": findings,
    }


def resolve_audit_vm(explicit: str | None) -> str:
    if explicit:
        return explicit
    env_vm = os.environ.get("CREXX_AUDIT_VM")
    if env_vm and Path(env_vm).exists():
        return env_vm
    here = Path(__file__).resolve().parent
    for cand in (
        here / "rxbvm_audit",
        here / "rxbvm_audit.exe",
        here.parent.parent / "bin" / "rxbvm_audit",
    ):
        if cand.exists():
            return str(cand)
    found = shutil.which("rxbvm_audit")
    if found:
        return found
    raise SystemExit("error: could not locate rxbvm_audit; pass --audit-vm PATH")


RE_RXAS_COPY_FROM_A1 = re.compile(r"^copy\s+r\d+,a1$")
RE_RXAS_COPY_TO_A1 = re.compile(r"^copy\s+a1,r\d+$")
RE_RXAS_LINKATTR_A1 = re.compile(r"^linkattr1\s+(r\d+),a1,\d+$")


def scan_rxas_file(path: Path, root: Path) -> dict:
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    findings = []
    cur_proc = ""
    last_link_reg = ""
    for idx, raw in enumerate(lines, 1):
        s = raw.strip()
        if not s or s.startswith((".srcstep", ".traceevent", ".meta")):
            continue
        if ".locals=" in s and "()" in s:
            cur_proc = clean_name(s.split()[0])
            last_link_reg = ""
            continue
        if not cur_proc:
            continue
        if RE_RXAS_COPY_FROM_A1.match(s) or RE_RXAS_COPY_TO_A1.match(s):
            findings.append({
                "kind": "inlined-self-copy",
                "line": idx,
                "proc": cur_proc,
                "detail": s,
            })
            last_link_reg = ""
            continue
        if last_link_reg and re.match(rf"^copy\s+r\d+,{re.escape(last_link_reg)}$", s):
            findings.append({
                "kind": "inlined-member-copy",
                "line": idx,
                "proc": cur_proc,
                "detail": s,
            })
            last_link_reg = ""
            continue
        m = RE_RXAS_LINKATTR_A1.match(s)
        last_link_reg = m.group(1) if m else ""

    rel_path = str(path.relative_to(root)) if path.is_relative_to(root) else str(path)
    counts = {}
    for f in findings:
        counts[f["kind"]] = counts.get(f["kind"], 0) + 1
    return {
        "file": rel_path,
        "loc": len(lines),
        "counts": counts,
        "findings": findings,
    }


def cmd_scan(args: argparse.Namespace) -> int:
    root = Path.cwd().resolve()
    files = []
    exts = {".crexx", ".rexx"}
    if args.include_rxas:
        exts.add(".rxas")
    for raw_p in args.paths:
        p = Path(raw_p).resolve()
        if p.is_file():
            files.append(p)
        elif p.is_dir():
            for sub in sorted(p.rglob("*")):
                if sub.suffix.lower() in exts:
                    if not args.include_tests and ("tests" in sub.parts or "examples" in sub.parts):
                        continue
                    files.append(sub)
    results = [
        scan_rxas_file(f, root) if f.suffix.lower() == ".rxas" else scan_file(f, root)
        for f in files
    ]
    totals = {}
    tot_loc = 0
    for r in results:
        tot_loc += r["loc"]
        for k, v in r["counts"].items():
            totals[k] = totals.get(k, 0) + v

    print(f"=== LLPERF STATIC SCAN ({len(results)} files, {tot_loc:,} LOC) ===")
    for k in ("inlined-self-copy", "inlined-member-copy", "safe-expose-arg",
              "mutated-val-arg", "quad-word-loop", "word-bif",
              "composite-str-key", "loose-str-cmp", "self-recursion"):
        if k in totals:
            print(f"  {k:<20}: {totals[k]:6,}")

    def score(r: dict) -> int:
        c = r["counts"]
        return (
            c.get("inlined-self-copy", 0) * 10
            + c.get("inlined-member-copy", 0) * 10
            + c.get("safe-expose-arg", 0) * 6
            + c.get("quad-word-loop", 0) * 15
            + c.get("word-bif", 0) * 3
            + c.get("composite-str-key", 0) * 5
            + c.get("self-recursion", 0) * 4
            + c.get("loose-str-cmp", 0)
        )

    print(f"\n=== TOP {min(args.top, len(results))} FILES BY WEIGHTED HOTSPOT SCORE ===")
    for r in sorted(results, key=score, reverse=True)[:args.top]:
        c = r["counts"]
        if not c:
            continue
        rxas_part = ""
        if c.get("inlined-self-copy") or c.get("inlined-member-copy"):
            rxas_part = (
                f"self_cp={c.get('inlined-self-copy',0):3d} "
                f"mem_cp={c.get('inlined-member-copy',0):3d} "
            )
        print(
            f"  {r['file']:<58} LOC={r['loc']:5d} | {rxas_part}"
            f"safe_exp={c.get('safe-expose-arg',0):3d} "
            f"quad_w={c.get('quad-word-loop',0):2d} "
            f"word={c.get('word-bif',0):3d} "
            f"key={c.get('composite-str-key',0):2d} "
            f"rec={c.get('self-recursion',0):3d} "
            f"loose={c.get('loose-str-cmp',0):4d}"
        )

    if args.kind:
        wanted = {k.strip() for k in args.kind.split(",")}
        print(f"\n=== MATCHING SITES ({', '.join(sorted(wanted))}) ===")
        shown = 0
        for r in results:
            for f in r["findings"]:
                if f["kind"] in wanted:
                    print(f"  {r['file']}:{f['line']} [{f['kind']}] {f['proc']}: {f['detail']}")
                    shown += 1
                    if shown >= args.max_sites:
                        print(f"  ... truncated at --max-sites={args.max_sites}")
                        break
            if shown >= args.max_sites:
                break

    if args.json_out:
        Path(args.json_out).write_text(
            json.dumps({"totals": totals, "files": results}, indent=2), encoding="utf-8"
        )
    return 0


def cmd_report(args: argparse.Namespace) -> int:
    if args.audit_json:
        data = json.loads(Path(args.audit_json).read_text(encoding="utf-8"))
        if args.census:
            data = merge_sample_and_census(data, json.loads(Path(args.census).read_text(encoding="utf-8")))
        else:
            data = canonicalize_procs(data)
        report_audit(data, args.top)
    if args.jit_object:
        objdump = args.objdump
        if shutil.which(objdump) is None:
            objdump = subprocess.check_output(["xcrun", "-f", "llvm-objdump"], text=True).strip()
        report_jit_object(Path(args.jit_object), objdump)
    return 0


def cmd_profile(args: argparse.Namespace) -> int:
    vm_args = list(args.vm_cmd)
    if vm_args and vm_args[0] == "--":
        vm_args = vm_args[1:]
    if not vm_args:
        raise SystemExit("error: pass RXVM arguments after '--'")
    audit_vm = resolve_audit_vm(args.audit_vm)
    with tempfile.TemporaryDirectory(prefix="llperf-prof-") as td:
        tp = Path(td)
        sf = Path(f"{args.json_prefix}.sample.json") if args.json_prefix else (tp / "sample.json")
        cf = Path(f"{args.json_prefix}.census.json") if args.json_prefix else (tp / "census.json")

        env_s = dict(os.environ, CREXX_RXVM_AUDIT=str(sf), CREXX_RXVM_AUDIT_MODE="sample",
                     CREXX_RXVM_AUDIT_HZ=str(args.hz))
        env_c = dict(os.environ, CREXX_RXVM_AUDIT=str(cf), CREXX_RXVM_AUDIT_MODE="census")
        if args.root:
            env_s["CREXX_RXVM_AUDIT_ROOT"] = args.root
            env_c["CREXX_RXVM_AUDIT_ROOT"] = args.root

        rs = subprocess.run([audit_vm, *vm_args], env=env_s, capture_output=True, text=True)
        if rs.returncode != 0:
            sys.stderr.write(rs.stderr)
            raise SystemExit(f"rxbvm_audit sample run failed with rc={rs.returncode}")
        rc = subprocess.run([audit_vm, *vm_args], env=env_c, capture_output=True, text=True)
        if rc.returncode != 0:
            sys.stderr.write(rc.stderr)
            raise SystemExit(f"rxbvm_audit census run failed with rc={rc.returncode}")

        merged = merge_sample_and_census(
            json.loads(sf.read_text(encoding="utf-8")),
            json.loads(cf.read_text(encoding="utf-8")),
        )
        report_audit(merged, args.top)
    return 0


def cmd_scale(args: argparse.Namespace) -> int:
    tmpl = list(args.cmd_template)
    if tmpl and tmpl[0] == "--":
        tmpl = tmpl[1:]
    if not tmpl or not any("{N}" in tok for tok in tmpl):
        raise SystemExit("error: command template after '--' must contain '{N}'")
    audit_vm = resolve_audit_vm(args.audit_vm)
    sizes = [int(x.strip()) for x in args.sizes.split(",") if x.strip()]
    rows = []
    with tempfile.TemporaryDirectory(prefix="llperf-scale-") as td:
        tp = Path(td)
        for n in sizes:
            cf = tp / f"census-{n}.json"
            concrete = [tok.replace("{N}", str(n)) for tok in tmpl]
            env_c = dict(os.environ, CREXX_RXVM_AUDIT=str(cf), CREXX_RXVM_AUDIT_MODE="census")
            if args.root:
                env_c["CREXX_RXVM_AUDIT_ROOT"] = args.root
            t0 = time.perf_counter()
            try:
                r = subprocess.run([audit_vm, *concrete], env=env_c, capture_output=True,
                                   text=True, timeout=args.cap_seconds)
            except subprocess.TimeoutExpired:
                rows.append((n, None, None, None, "CUTOFF"))
                break
            dt = time.perf_counter() - t0
            if r.returncode != 0 or not cf.exists():
                rows.append((n, None, None, dt, f"ERR({r.returncode})"))
                break
            cd = json.loads(cf.read_text(encoding="utf-8"))
            ins = cd["root_insns"] if args.root else cd["total_insns"]
            calls = sum((p["root_calls"] if args.root else p["calls"]) for p in cd["procedures"] if not p["native"])
            rows.append((n, ins, calls, dt, "OK"))

    print("N|Instructions|Calls|CensusWall_s|InsnsAlpha|Status")
    alphas = []
    for idx, (n, ins, calls, dt, st) in enumerate(rows):
        alpha_s = "-"
        if idx > 0 and ins is not None and rows[idx - 1][1] and ins > 0 and rows[idx - 1][1] > 0:
            n_prev = rows[idx - 1][0]
            i_prev = rows[idx - 1][1]
            al = math.log(ins / i_prev) / math.log(n / n_prev)
            alphas.append(al)
            alpha_s = f"{al:.3f}"
        ins_s = str(ins) if ins is not None else "UNRESOLVED"
        cal_s = str(calls) if calls is not None else "UNRESOLVED"
        dt_s = f"{dt:.4f}" if dt is not None else "UNRESOLVED"
        print(f"{n}|{ins_s}|{cal_s}|{dt_s}|{alpha_s}|{st}")
    if alphas:
        print(f"MAX_INSNS_ALPHA={max(alphas):.3f}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(prog="llperf", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="subcmd")

    p_scan = sub.add_parser("scan", help="Scan Level L / Level B sources for performance anti-patterns")
    p_scan.add_argument("paths", nargs="+", help="Files or directories to scan")
    p_scan.add_argument("--top", type=int, default=20)
    p_scan.add_argument("--kind", help="Comma-separated finding kinds to list line-by-line")
    p_scan.add_argument("--max-sites", type=int, default=150)
    p_scan.add_argument("--include-tests", action="store_true")
    p_scan.add_argument("--include-rxas", action="store_true",
                        help="Also scan .rxas files in directories for inlined receiver/member deep-copies")
    p_scan.add_argument("--json-out", help="Write full JSON findings to path")
    p_scan.set_defaults(func=cmd_scan)

    p_prof = sub.add_parser("profile", help="Run rxbvm_audit (sample + census) and print merged report")
    p_prof.add_argument("--audit-vm", help="Path to rxbvm_audit executable")
    p_prof.add_argument("--root", help="Optional procedure substring filter for subtree attribution")
    p_prof.add_argument("--hz", type=int, default=2500)
    p_prof.add_argument("--top", type=int, default=20)
    p_prof.add_argument("--json-prefix", help="Keep raw <prefix>.sample.json and <prefix>.census.json")
    p_prof.add_argument("vm_cmd", nargs=argparse.REMAINDER, help="Arguments passed to rxbvm_audit after '--'")
    p_prof.set_defaults(func=cmd_profile)

    p_rep = sub.add_parser("report", help="Format existing rxbvm_audit JSON(s) and optional JIT .o")
    p_rep.add_argument("audit_json", nargs="?")
    p_rep.add_argument("--census", help="Optional separate census JSON to merge with sample JSON")
    p_rep.add_argument("--top", type=int, default=25)
    p_rep.add_argument("--jit-object", help="Optional emitted native .o file to inspect")
    p_rep.add_argument("--objdump", default="llvm-objdump")
    p_rep.set_defaults(func=cmd_report)

    p_scl = sub.add_parser("scale", help="Measure exact instruction scaling exponent alpha across N")
    p_scl.add_argument("--audit-vm", help="Path to rxbvm_audit executable")
    p_scl.add_argument("--sizes", default="64,128,256,512")
    p_scl.add_argument("--root", help="Optional procedure substring filter for subtree instructions")
    p_scl.add_argument("--cap-seconds", type=float, default=10.0)
    p_scl.add_argument("cmd_template", nargs=argparse.REMAINDER, help="RXVM args containing '{N}' after '--'")
    p_scl.set_defaults(func=cmd_scale)

    # Backwards compatibility if invoked directly as audit_report.py <json>
    if len(sys.argv) > 1 and sys.argv[1] not in {"scan", "profile", "report", "scale", "-h", "--help"}:
        return cmd_report(p_rep.parse_args(sys.argv[1:]))

    args = ap.parse_args()
    if not hasattr(args, "func"):
        ap.print_help()
        return 1
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
