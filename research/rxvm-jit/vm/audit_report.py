#!/usr/bin/env python3
"""LLM-oriented RXVM performance, algorithmic-redundancy, and JIT code-quality analyzer."""

import argparse
import json
from pathlib import Path
import re
import subprocess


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
    if name.startswith(("DADD", "DSUB", "DMUL", "DDIV", "DEQ", "DNE", "DGT", "DLT", "DTOS", "STOD", "NUM")):
        return "decimal_numeric_context"
    if "STEM" in name:
        return "stems"
    return "other_vm_ops"


def clean_name(name: str) -> str:
    return name[1:] if name.startswith("§") else name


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

    print(f"\n=== 3. OPCODE FAMILY BREAKDOWN ===")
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

    if root_filter and root_samp:
        print(f"\n=== 7. TOP {top} PROCEDURES INSIDE '{root_filter}' BY SUBTREE EXCLUSIVE CPU % ===")
        for p in sorted(procs.values(), key=lambda x: (-x["root_excl_samples"], -x["root_self_insns"]))[:top]:
            if not p["root_excl_samples"] and not p["root_self_insns"]:
                continue
            print(f"  root_excl={100*p['root_excl_samples']/root_samp:5.1f}% "
                  f"root_incl={100*p['root_incl_samples']/root_samp:5.1f}% | "
                  f"root_calls={p['root_calls']:9,} root_self_insns={p['root_self_insns']:10,} | "
                  f"{clean_name(p['name'])}")

    print(f"\n=== 8. TOP {top} HOT CALL EDGES (BY INCLUSIVE CPU %) ===")
    for e in sorted(data["edges"], key=lambda x: (-x["samples"], -x["calls"]))[:top]:
        caller = clean_name(procs[e["caller"]]["name"]) if e["caller"] in procs else "?"
        callee = clean_name(procs[e["callee"]]["name"]) if e["callee"] in procs else "?"
        print(f"  CPU={100*e['samples']/tot_samp:5.1f}% | calls={e['calls']:9,} | {caller} -> {callee}")

    if data["loops"]:
        print(f"\n=== 9. TOP {min(top, 15)} HOT LOOPS (BY BACKEDGES) ===")
        for l in sorted(data["loops"], key=lambda x: -x["backedges"])[:min(top, 15)]:
            pname = clean_name(procs[l["proc"]]["name"]) if l["proc"] in procs else "?"
            print(f"  backedges={l['backedges']:10,} (root {l['root_backedges']:10,}) | "
                  f"{pname} [{l['to_pc']}..{l['from_pc']}]")

    memo_cands = []
    for p in procs.values():
        if p["memo_probes"] >= 1000 and p["memo_same_res_hits"] > 0:
            avg_sub = p["subtree_insns"] / max(p["calls"], 1)
            est_saved = p["memo_same_res_hits"] * avg_sub
            memo_cands.append((est_saved, p))
    if memo_cands:
        print(f"\n=== 10. ALGORITHMIC REDUNDANCY / REPEATED-CALL CANDIDATES ===")
        for est_saved, p in sorted(memo_cands, key=lambda x: -x[0])[:min(top, 15)]:
            hit_pct = 100 * p["memo_arg_hits"] / p["memo_probes"]
            pure_pct = 100 * p["memo_same_res_hits"] / max(p["memo_arg_hits"], 1)
            impure = " IMPURE-DIFF!" if p["memo_diff_res_hits"] else ""
            print(f"  est_redundant_insns={est_saved:11,.0f} ({100*est_saved/max(tot_insns,1):4.1f}% of total) | "
                  f"calls={p['calls']:8,} repeat_args={hit_pct:5.1f}% same_res={pure_pct:5.1f}%{impure} | "
                  f"{clean_name(p['name'])}")

    if data["sample_enabled"] and elapsed_s > 0:
        print(f"\n=== 11. 2x WHOLE-COMMAND SPEEDUP & COMPILE-BUDGET MODEL (W={elapsed_s:.3f}s, target<={elapsed_s/2:.3f}s) ===")
        for thresh in (100000, 50000, 10000, 2000):
            sub = [p for p in procs.values() if not p["native"] and (p["calls"] + p["backedges"]) >= thresh]
            if not sub:
                continue
            cov_cpu = sum(p["excl_samples"] for p in sub) / tot_samp
            cov_ins = sum(p["self_insns"] for p in sub) / max(tot_insns, 1)
            words = sum(p["inst_span"] for p in sub)
            g_sec = cov_cpu * elapsed_s
            budgets = []
            for k in (2.5, 4.0, 6.0):
                c_max_ms = 1000.0 * (g_sec * (1.0 - 1.0 / k) - elapsed_s / 2.0)
                budgets.append(f"k={k:.1f}x->C<={c_max_ms:5.0f}ms")
            print(f"  T>={thresh:6d}: procs={len(sub):3d} words={words:6,} | CPU={100*cov_cpu:5.1f}% "
                  f"insns={100*cov_ins:5.1f}% | {' | '.join(budgets)}")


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
        tot_i += len(insns)
        tot_acq += acq
        tot_calls += calls
        tot_ld += lds
        tot_st += sts
        tot_br += brs
        rows.append((len(insns), name, acq, calls, lds, sts, brs))
    print(f"Total functions: {len(funcs)} | Native insns: {tot_i:,} | Acquire barriers (ldapr/ldar): {tot_acq:,} | "
          f"Calls (bl/blr): {tot_calls:,} | Loads: {tot_ld:,} | Stores: {tot_st:,} | Branches: {tot_br:,}")
    for n, name, acq, calls, lds, sts, brs in sorted(rows, reverse=True)[:15]:
        print(f"  {name:<26} insns={n:5,} acq={acq:4,} calls={calls:3,} ld={lds:4,} st={sts:4,} br={brs:4,}")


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


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("audit_json", nargs="?", type=Path, help="JSON output from CREXX_RXVM_AUDIT")
    ap.add_argument("--census", type=Path, help="Optional separate census JSON to merge with sample JSON")
    ap.add_argument("--top", type=int, default=25)
    ap.add_argument("--jit-object", type=Path, help="Emitted ORC .o file to inspect")
    ap.add_argument("--objdump", default="llvm-objdump")
    args = ap.parse_args()
    if args.audit_json:
        data = json.loads(args.audit_json.read_text(encoding="utf-8"))
        if args.census:
            data = merge_sample_and_census(data, json.loads(args.census.read_text(encoding="utf-8")))
        else:
            data = canonicalize_procs(data)
        report_audit(data, args.top)
    if args.jit_object:
        objdump = args.objdump
        if subprocess.call(["which", objdump], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
            objdump = subprocess.check_output(["xcrun", "-f", "llvm-objdump"], text=True).strip()
        report_jit_object(args.jit_object, objdump)


if __name__ == "__main__":
    main()
