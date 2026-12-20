#!/usr/bin/env python3
"""Check prepared-reader references in built SDK RXAS, without running tools.

The functional fixture supplies recognition/lifetime oracles. This check keeps
the large owner fields out of borrowed factories and follows each wrapper's
reference back to its receiver attribute. Registers and attribute IDs come from
the actual assembly/metadata rather than snapshots.
"""
from pathlib import Path
import re
import sys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def routines(text):
    result = {}
    current = None
    for line in text.splitlines():
        match = re.match(r"^\S+\(.*\s\.expose=(\S+)\s*$", line)
        if match:
            current = match[1] if ".locals=" in line else None
            if current:
                result[current] = []
        elif current:
            result[current].append(line)
    return result


def instructions(body):
    result = []
    for line in body:
        match = re.match(r"\s*([a-z][a-z0-9]*)\s+(.+)$", line)
        if match:
            result.append((match[1], tuple(x.strip() for x in match[2].split(","))))
    return result


def callnames(body):
    return {arg.lstrip("§")[:-2] for op, args in instructions(body)
            if re.fullmatch(r"(?:setflags)?(?:swap)?call[1-4]?", op)
            for arg in args if arg.endswith("()")}


def binds_owner(ops, owner, index):
    """Trace the reference argument into the new wrapper's _owner slot."""
    instance = None
    handles = {"a1"}
    for i, (op, args) in enumerate(ops):
        if op == "objtype" and args[1:] == (f'"{owner}"',):
            instance = args[0]
        if op == "attrlink" and args[1:] == (instance, index):
            return i + 1 < len(ops) and any(
                ops[i + 1] == ("copy", (args[0], source)) for source in handles)
        # The native producer stores a1 directly. The promoted producer
        # materialises the formal and can copy its handle before the link.
        if op == "copy" and len(args) == 2 and args[1] in handles:
            handles.add(args[0])
        else:
            handles.discard(args[0])
    return False


def owner_binding_controls():
    setup = [("objtype", ("r0", '"wrapper"'))]
    store = [("attrlink", ("r2", "r0", "7")), ("copy", ("r2", "a1"))]
    require(binds_owner(setup + store, "wrapper", "7"), "direct owner reference")
    copied = [*setup, ("copy", ("r1", "a1")), ("copy", ("r3", "r1")),
              store[0], ("copy", ("r2", "r3"))]
    require(binds_owner(copied, "wrapper", "7"), "copied reference handle")
    for op in (("copy", ("r3", "a2")), ("reflink", ("r3", "r1")), ("null", ("r3",))):
        require(not binds_owner([*copied[:2], op, *copied[3:]], "wrapper", "7"),
                "foreign, dereferenced and cleared handles must fail")
    require(not binds_owner(copied, "other", "7") and not binds_owner(copied, "wrapper", "8"),
            "borrowed owner must reach the correct wrapper and field")


def copies_receiver(ops):
    # Follow the operation-local REFMAKE/REFLINK receiver window as well as a1.
    # References themselves may be copied; copying the dereferenced owner may not.
    receivers = {"a1"}
    references = set()
    for op, args in ops:
        if op == "copy" and len(args) == 2:
            if args[1] in receivers:
                return True
            if args[1] in references:
                references.add(args[0])
            else:
                references.discard(args[0])
        if op in {"unlink", "unlinkbr"} and args:
            receivers.discard(args[0]); references.discard(args[0])
        elif op == "refmake" and len(args) == 2:
            references.discard(args[0])
            if args[1] in receivers:
                references.add(args[0])
        elif op == "reflink" and len(args) == 2:
            receivers.discard(args[0])
            if args[1] in references:
                receivers.add(args[0])
    return False


def receiver_copy_controls():
    # A packed scalar bound reads an anchored field, not a value-copy of the
    # complete definition. This is the former inlined self-count regression.
    window = [("attrlink", ("r2", "a1", "7")),
              ("load", ("r3", "8")), ("bgetu32", ("r4", "r2", "r3")),
              ("unlink", ("r2",))]
    require(not copies_receiver(window), "packed scalar bound control")
    bad = [("copy", ("r5", "a1")), *window]
    require(copies_receiver(bad), "packed scalar bound receiver-copy negative")
    alias = [("refmake", ("r8", "a1")), ("reflink", ("r9", "r8"))]
    require(not copies_receiver([*alias, ("copy", ("r10", "r8"))]),
            "receiver reference may be copied without copying its owner")
    require(copies_receiver([*alias, ("copy", ("r10", "r9"))]),
            "scoped receiver alias-copy negative")
    materialised = [alias[0], ("copy", ("r5", "r8")), ("reflink", ("r9", "r5"))]
    require(not copies_receiver(materialised)
            and copies_receiver([*materialised, ("copy", ("r10", "r9"))]),
            "a copied reference still points to the receiver")
    require(not copies_receiver([("refmake", ("r8", "a2")),
                                 ("reflink", ("r9", "r8")),
                                 ("copy", ("r10", "r9"))])
            and not copies_receiver([*alias, ("unlink", ("r9",)),
                                     ("copy", ("r10", "r9"))]),
            "foreign and released alias controls")


def copies_anchored_store(ops, field):
    """Follow only the module's actual anchored store/reference alias window."""
    stores, references = set(), set()
    for op, args in ops:
        if op == "copy" and len(args) == 2:
            if args[1] in stores:
                return True
            is_reference = args[1] in references
            stores.discard(args[0]); references.discard(args[0])
            if is_reference:
                references.add(args[0])
        elif op in {"unlink", "unlinkbr"} and args:
            stores.discard(args[0]); references.discard(args[0])
        elif op == "attrlink" and len(args) == 3:
            stores.discard(args[0]); references.discard(args[0])
            if args[1:] == ("a1", field):
                stores.add(args[0])
        elif op == "refmake" and len(args) == 2:
            is_store = args[1] in stores
            stores.discard(args[0]); references.discard(args[0])
            if is_store:
                references.add(args[0])
        elif op == "reflink" and len(args) == 2:
            is_reference = args[1] in references
            stores.discard(args[0]); references.discard(args[0])
            if is_reference:
                stores.add(args[0])
    return False


def anchored_store_controls():
    direct = [("attrlink", ("r2", "a1", "7"))]
    alias = [*direct, ("refmake", ("r3", "r2")), ("unlink", ("r2",)),
             ("reflink", ("r4", "r3"))]
    require(not copies_anchored_store(alias, "7"), "anchored store borrow control")
    require(copies_anchored_store([*direct, ("copy", ("r8", "r2"))], "7")
            and copies_anchored_store([*alias, ("copy", ("r8", "r4"))], "7"),
            "direct and dereferenced store-copy negatives")
    copied_reference = [*direct, ("refmake", ("r3", "r2")),
                        ("copy", ("r6", "r3")), ("reflink", ("r4", "r6"))]
    require(not copies_anchored_store(copied_reference, "7")
            and copies_anchored_store([*copied_reference, ("copy", ("r8", "r4"))], "7"),
            "reference copies are permitted but preserve store ownership tracking")
    require(not copies_anchored_store([*alias, ("unlink", ("r4",)),
                                       ("copy", ("r8", "r4"))], "7")
            and not copies_anchored_store([*direct, ("copy", ("r8", "r2"))], "8")
            and not copies_anchored_store([("attrlink", ("r2", "a2", "7")),
                                          ("copy", ("r8", "r2"))], "7"),
            "released aliases and unrelated owner/field controls")


def flag_regions(body, field, skip_when_set=False):
    """Fall-through bodies guarded by a scalar receiver field."""
    result = []
    for i, line in enumerate(body):
        match = re.fullmatch(r"\s*attrlink\s+(r[0-9]+),a1," + re.escape(field), line)
        if not match:
            match = re.fullmatch(r"\s*attrgeti\s+(r[0-9]+)," + re.escape(field) + ",a1", line)
        if not match:
            continue
        field_reg = predicate = match[1]
        zero = "0"
        compared = False
        for j in range(i + 1, len(body)):
            ops = instructions([body[j]])
            if not ops:
                continue
            op, args = ops[0]
            if skip_when_set and not compared:
                # The noopt producer materialises the zero comparison.
                if (op == "load" and args[1:] == ("0",) and zero == "0"
                        and args[0] != field_reg):
                    zero = args[0]
                    continue
                if op == "ieq" and args[1:] == (field_reg, zero):
                    predicate = args[0]
                    compared = True
                    continue
                if op != "bne" or args[1:] != (field_reg, zero):
                    break
            else:
                # Follow only boolean conversion, scalar snapshots and
                # release of the field after an independent comparison.
                if op == "itob" and args == (predicate,):
                    continue
                if op == "icopy" and args[1:] == (predicate,):
                    predicate = args[0]
                    continue
                if compared and predicate != field_reg and op == "unlink" and args == (field_reg,):
                    continue
                if op != "brf" or args[1:] != (predicate,):
                    break
            end = next((k for k in range(j + 1, len(body))
                        if body[k] == args[0] + ":"), None)
            if end is not None:
                result.append(body[j + 1:end])
            break
    return result


def sealed_read_safe(body):
    scans = {"llir.schema_data.arity", "llir.schema_data.fieldid",
             "llir.schema_data.fieldname", "llir.schema_data.fieldtype",
             "llir.schema_data.manifest"}
    return not copies_receiver(instructions(body)) and not scans.intersection(callnames(body))


def sealed_read_controls():
    body = ["   attrlink r2,a1,7", "   brf mutable,r2",
            "   bgetu32 r4,r3,r5", "   ret r4", "mutable:",
            "   copy r8,a1", "   call2 r9,§llir.schema_data.fieldid(),r8,r6"]
    regions = flag_regions(body, "7")
    require(len(regions) == 1 and sealed_read_safe(regions[0]),
            "sealed scalar control permits mutable fallback")
    direct = ["   attrgeti r2,7,a1", *body[1:]]
    require(flag_regions(direct, "7") == regions, "typed ready-flag read guards the same sealed path")
    typed = ["attrgeti r2,7,a1", "itob r2", "brf mutable,r2", *body[2:]]
    require(flag_regions(typed, "7") == regions, "integer flag normalised before its branch")
    snapshot = [typed[0], "icopy r3,r2", "itob r3", "icopy r4,r3", "brf mutable,r4", *body[2:]]
    require(flag_regions(snapshot, "7") == regions, "noopt snapshots preserve the flag")
    cold = [typed[0], "load r3,0", "ieq r4,r2,r3", "icopy r5,r4", "brf mutable,r5", *body[2:]]
    require(flag_regions(cold, "7", True) == regions, "noopt snapshots preserve the cold predicate")
    for n, change in ((1, "load r3,1"), (1, "load r2,0"), (2, "ieq r4,r2,r5"),
                      (3, "icopy r5,r2"), (4, "brf mutable,r2")):
        bad = cold.copy()
        bad[n] = change
        require(not flag_regions(bad, "7", True), "wrong zero, flag, comparison or branch")
    for instruction in ("itob r3", "load r2,1", "copy r4,a1"):
        require(not flag_regions([typed[0], instruction, *typed[2:]], "7"),
                "unexpected work between the flag and branch")
    for guard in (["   bne mutable,r2,0"], ["   ieq r3,r2,0", "   brf mutable,r3"]):
        require(flag_regions([direct[0], *guard, *direct[2:]], "7", True) == regions,
                "cold demand is skipped when the ready flag is set")
    require(flag_regions([body[0], "   ieq r3,r2,0", "   unlink r2",
                          "   brf mutable,r3", *body[2:]], "7", True) == regions,
            "released field alias retains its independent cold predicate")
    require(not flag_regions([direct[0], "   beq mutable,r2,0", *direct[2:]], "7", True),
            "cold demand must not be skipped for an unset ready flag")
    for op in ("   attrgeti r2,7,a2", "   attrgeti r2,8,a1", "   attrgeti r3,7,a1"):
        require(not flag_regions([op, *body[1:]], "7"), "wrong typed guard owner, field or branch register")
    for inserted in ("   copy r6,a1", "   call2 r9,§llir.schema_data.fieldid(),a1,r6"):
        bad = [*regions[0][:-1], inserted, regions[0][-1]]
        require(not sealed_read_safe(bad), "sealed read snapshot/scan negative")


def bucket_field_safe(body, index):
    ops = instructions(body)
    heads = {args[0] for op, args in ops if op == "attrlink" and len(args) == 3
             and args[1:] == ("a1", index)}
    return (not copies_receiver(ops) and "llir.table.size" not in callnames(body)
            and any(op == "bgetu32" and len(args) == 3 and args[1] in heads
                    for op, args in ops)
            and any(op == "bsetu32" and len(args) == 3 and args[0] in heads
                    for op, args in ops))


def bucket_field_controls():
    body = ["   attrlink r2,a1,7", "   bgetu32 r3,r2,r4",
            "   call3 r5,§llir.table.get(),r6,r3,r8", "   bsetu32 r2,r4,r9"]
    require(bucket_field_safe(body, "7"), "anchored mutable bucket control")
    for inserted in ("   copy r6,a1", "   call1 r5,§llir.table.size(),r6"):
        require(not bucket_field_safe([inserted, *body], "7"),
                "mutable bucket receiver-copy/full-table-count negative")
    require(not bucket_field_safe(body, "8")
            and not bucket_field_safe(body[:-1], "7"),
            "mutable bucket foreign-field/missing-publication negative")


def linked_cfg_query(window, cfg, query):
    """Exact scalar call ABI after linking the retained tables._cfg field."""
    if len(window) >= 2 and window[0][0] == "call2":
        call, cleanup_cfg = window[:2]
        if len(call[1]) != 4:
            return False
        _, target, recv_arg, _ = call[1]
        return (target.lstrip("§") == f"llcfg.productions.{query}()"
                and recv_arg == cfg
                and cleanup_cfg == ("unlink", (cfg,)))
    if len(window) >= 3 and window[0] == ("setflags", (cfg, "256")) and window[1][0] == "call2":
        _, call, cleanup_cfg = window[:3]
        if len(call[1]) != 4:
            return False
        _, target, recv_arg, _ = call[1]
        return (target.lstrip("§") == f"llcfg.productions.{query}()"
                and recv_arg == cfg
                and cleanup_cfg == ("unlink", (cfg,)))
    if len(window) >= 6 and window[0][0] == "icopy":
        arg, load, bind, call, cleanup_recv, cleanup_cfg = window[:6]
        if load[0] != "load" or len(load[1]) != 2:
            return False
        base, count = load[1]
        if count != "2" or not re.fullmatch(r"r[0-9]+", base):
            return False
        receiver = f"r{int(base[1:]) + 1}"
        operand = f"r{int(base[1:]) + 2}"
        return (len(arg[1]) == 2 and arg[1][0] == operand
                and bind == ("link", (receiver, cfg))
                and call[0] == "call" and len(call[1]) == 3
                and call[1][1].lstrip("§") == f"llcfg.productions.{query}()"
                and call[1][2] == base
                and cleanup_recv == ("unlink", (receiver,))
                and cleanup_cfg == ("unlink", (cfg,)))
    if len(window) < 6:
        return False
    load, bind, flags = window[:3]
    if load[0] != "load" or len(load[1]) != 2 or load[1][1] != "2":
        return False
    count = load[1][0]
    if not re.fullmatch(r"r[0-9]+", count):
        return False
    receiver = f"r{int(count[1:]) + 1}"
    if bind != ("link", (receiver, cfg)) or flags != ("setflags", (receiver, "256")):
        return False
    if window[3][0] == "call" and len(window[3][1]) == 3:
        call, restore, unlink = window[3:6]
        _, target, actual_count = call[1]
        return (target.lstrip("§") == f"llcfg.productions.{query}()"
                and actual_count == count
                and restore == ("unlink", (receiver,))
                and unlink == ("unlink", (cfg,)))
    if len(window) < 8 or window[3][0] != "link" or len(window[3][1]) != 2:
        return False
    arg_link, call, restore, arg_restore, unlink = window[3:8]
    if call[0] != "call" or len(call[1]) != 3:
        return False
    saved, _ = arg_link[1]
    _, target, actual_count = call[1]
    return (target.lstrip("§") == f"llcfg.productions.{query}()"
            and actual_count == count
            and saved == f"r{int(count[1:]) + 2}"
            and restore == ("unlink", (receiver,))
            and arg_restore == ("unlink", (saved,))
            and unlink == ("unlink", (cfg,)))


def query_window_controls():
    fixed = [("setflags", ("r2", "256")),
             ("call2", ("r0", "§llcfg.productions.length()", "r2", "r8")),
             ("unlink", ("r2",))]
    require(linked_cfg_query(fixed, "r2", "length"), "fixed call2 linked CFG scalar control")
    bad_fixed = fixed.copy()
    bad_fixed[2] = ("unlink", ("r7",))
    require(not linked_cfg_query(bad_fixed, "r2", "length"), "fixed call2 linked CFG scalar negative")

    direct = [("icopy", ("r6", "r8")), ("load", ("r4", "2")), ("link", ("r5", "r2")),
              ("call", ("r0", "§llcfg.productions.length()", "r4")),
              ("unlink", ("r5",)), ("unlink", ("r2",))]
    require(linked_cfg_query(direct, "r2", "length"), "direct linked CFG scalar control")
    for i, change in ((0, ("icopy", ("r5", "r8"))), (2, ("copy", ("r5", "r2"))),
                      (3, ("call", ("r0", "§llcfg.productions.lhs()", "r4"))),
                      (5, ("unlink", ("r7",)))):
        bad = direct.copy()
        bad[i] = change
        require(not linked_cfg_query(bad, "r2", "length"), f"direct linked CFG scalar negative {i}")

    window = [("load", ("r4", "2")), ("link", ("r5", "r2")),
              ("setflags", ("r5", "256")), ("link", ("r6", "r7")),
              ("call", ("r0", "§llcfg.productions.length()", "r4")),
              ("unlink", ("r5",)), ("unlink", ("r6",)),
              ("unlink", ("r2",))]
    require(linked_cfg_query(window, "r2", "length"), "linked CFG scalar control")
    counted = [*window[:3], ("call", ("r0", "§llcfg.productions.length()", "r4")),
               ("unlink", ("r5",)), ("unlink", ("r2",))]
    require(linked_cfg_query(counted, "r2", "length")
            and linked_cfg_query([*counted, ("icopy", ("r9", "r0"))], "r2", "length"),
            "counted CFG query retains its linked receiver when the scalar is already in place")
    for position, replacement in (
        (0, ("load", ("r4", "1"))),
        (1, ("copy", ("r5", "r2"))),
        (1, ("link", ("r5", "r3"))),
        (2, ("setflags", ("r5", "0"))),
        (3, ("call", ("r0", "§foreign.length()", "r4"))),
        (3, ("call", ("r0", "§llcfg.productions.length()", "r7"))),
        (4, ("unlink", ("r3",))),
        (5, ("unlink", ("r3",))),
    ):
        bad = counted.copy(); bad[position] = replacement
        require(not linked_cfg_query(bad, "r2", "length"),
                f"counted CFG scalar negative {position}")
    require(not linked_cfg_query(counted[:-1], "r2", "length"),
            "counted CFG scalar must release its linked owner")
    for position, replacement in (
        (0, ("load", ("r4", "1"))),
        (1, ("link", ("r5", "r3"))),
        (2, ("setflags", ("r5", "0"))),
        (4, ("call", ("r0", "§foreign.length()", "r4"))),
        (5, ("unlink", ("r3",))),
        (6, ("unlink", ("r9",))),
        (7, ("unlink", ("r3",))),
    ):
        bad = window.copy(); bad[position] = replacement
        require(not linked_cfg_query(bad, "r2", "length"),
                f"linked CFG scalar negative {position}")
    bad = window.copy()
    bad[3] = ("link", ("r9", "r7"))
    bad[6] = ("unlink", ("r9",))
    require(not linked_cfg_query(bad, "r2", "length"),
            "linked CFG scalar negative argument window")


def check(directory):
    owner_binding_controls()
    query_window_controls()
    receiver_copy_controls()
    anchored_store_controls()
    sealed_read_controls()
    bucket_field_controls()
    texts = {name: (directory / f"{name}.rxas").read_text(encoding="utf-8")
             for name in ("lllanguage", "llmunch", "lllr", "llcfg", "llcheck",
                          "llcore", "llcomments", "llstage", "llproject", "llast", "llir")}
    code = {}
    for text in texts.values():
        code.update(routines(text))

    def body(name):
        require(name in code, f"missing built routine {name}")
        return code[name]

    def attribute(module, owner, field):
        match = re.search(rf'\.meta "{re.escape(owner)}\.{field}"="b" "[^"]+" \.attr (\d+)\b', texts[module])
        require(match, f"missing owner field metadata {owner}.{field}")
        return match[1]

    require(bucket_field_safe(body("llir.schema_data.field"),
                              attribute("llir", "llir.schema_data", "_fieldindex")),
            "mutable field admission must use anchored bucket heads without owner copies or a full-table bound")
    for method in ("addfamily", "addtype", "addop", "effect", "service"):
        name = "llir.schema_data." + method
        require(not copies_receiver(instructions(body(name))),
                f"{name} copies its schema receiver through a scoped alias")
    store = attribute("llir", "llir.module", "_store")
    for method in ("error", "identity", "operations", "operation"):
        name = "llir.module." + method
        ops = instructions(body(name))
        require(any(op == "attrlink" and len(args) == 3
                    and args[1:] == ("a1", store) for op, args in ops),
                f"{name} must borrow its anchored store")
        require(not copies_receiver(ops) and not copies_anchored_store(ops, store),
                f"{name} copies its module or anchored arena")
    indexed = attribute("llir", "llir.schema_data", "_indexready")
    for query in ("arity", "fieldid"):
        name = "llir.schema_data." + query
        regions = flag_regions(body(name), indexed)
        require(len(regions) == 1 and sealed_read_safe(regions[0])
                and not callnames(regions[0])
                and any(op == "bgetu32" for op, _ in instructions(regions[0])),
                f"{name} must read its sealed index without snapshots or scans")
    for query in ("fieldname", "fieldtype"):
        name = "llir.schema_data." + query
        require(not copies_receiver(instructions(body(name))),
                f"{name} snapshots its schema for a field read")
    name = "llir.schema_data.manifest"
    cached = flag_regions(body(name), attribute("llir", "llir.schema_data", "_manifestready"))
    require(len(cached) == 1 and sealed_read_safe(cached[0])
            and not callnames(cached[0])
            and any(op == "ret" for op, _ in instructions(cached[0])),
            "sealed manifest must return its complete cache without rebuilding")
    rendered = flag_regions(body(name), indexed)
    require(len(rendered) >= 2 and all(sealed_read_safe(region) for region in rendered),
            "sealed manifest rendering must read global indexed fields without receiver snapshots")

    for method in ("tokenname", "tokenid", "stageat", "messagetext", "messagemask", "explain"):
        name = "lllanguage.definition." + method
        ops = instructions(body(name))
        require(not copies_receiver(ops), f"{name} copies its complete metadata owner")
        require(any(op == "bgetu32" for op, _ in ops),
                f"{name} must read its packed scalar bound directly")
        require(not {"lllanguage.definition.tokencount", "lllanguage.definition.stagecount",
                     "lllanguage.definition.messagecount"}.intersection(callnames(body(name))),
                f"{name} dispatches a self-count query")

    def inline_production_query(name, field):
        """Prove a scalar call/read is linked through retained tables/CFG."""
        match = re.search(rf'\.meta "{re.escape(name)}\.tables"="b" "[^"]+" ([ra]\d+)\b',
                          "\n".join(body(name)))
        if not match:
            return False
        table_reg = match[1]
        cfg_id = attribute("lllr", "lllr.tables", "_cfg")
        array_id = attribute("llcfg", "llcfg.productions", field)
        ops = instructions(body(name))
        for i, (op, args) in enumerate(ops):
            if op != "attrlink" or len(args) != 3 or args[1:] != (table_reg, cfg_id):
                continue
            cfg_reg = args[0]
            query = {"_length": "length", "_lhs": "lhs"}[field]
            if linked_cfg_query(ops[i + 1:i + 9], cfg_reg, query):
                return True
            for j in range(i + 1, len(ops)):
                next_op, next_args = ops[j]
                if next_op in {"unlink", "unlinkn"} and cfg_reg in next_args:
                    break
                if next_op != "attrlink" or len(next_args) != 3 or next_args[1:] != (cfg_reg, array_id):
                    continue
                array_reg = next_args[0]
                for read_op, read_args in ops[j + 1:]:
                    if read_op in {"unlink", "unlinkn"} and array_reg in read_args:
                        break
                    if read_op == "minlinkattr1" and len(read_args) == 4 and read_args[1] == array_reg:
                        return True
        return False

    # Trusted generated factories may copy fixed sections/header scalars only.
    # Checked external loaders keep the semantic validators below.
    forbidden = ("llcheck.analysis.", "llprepared.reader.", "llprepared.writer.",
                 "llprepared.budget.", "lllr.imagecheck.")
    for name in ("lllanguage.compiled", "lllanguage.definition.§factory.compiled",
                 "llcore.grammar.§factory.compiled", "llcfg.productions.§factory.compiled",
                 "lllr.tables.§factory.compiled", "llmunch.automaton.§factory.compiled",
                 "llcomments.rules.§factory.compiled", "llstage.rules.§factory.compiled",
                 "llproject.schema.§factory.compiled", "llast.schema.§factory.compiled"):
        calls = callnames(body(name))
        require(not any(target.startswith(forbidden)
                        or target.endswith((".image", ".frozenimage", ".prepared", ".loaded", ".build", ".preparefacts"))
                        for target in calls), f"{name} hydrates or validates compiled data")
        require(not any(op == "minlinkattr1" for op, _ in instructions(body(name))),
                f"{name} constructs row arrays")

    # Packed LR load needs the checked production representation; nullable/FIRST
    # consumers retain one explicit, cached demand for complete graph facts.
    require("llcheck.analysis.structure" in callnames(body("llcfg.productions.build"))
            and "llcheck.analysis.run" not in callnames(body("llcfg.productions.build")),
            "production layout must reuse structural admission without full analysis")
    require("llcheck.analysis.structure" in callnames(body("llcheck.analysis.run")),
            "full analysis must share the owning structural validator")
    require("llcheck.analysis.run" in callnames(body("llcfg.productions.preparefacts")),
            "CFG fact demand must retain the complete analysis")
    ready_id = attribute("llcfg", "llcfg.productions", "_factsready")
    for query in ("nullable", "first"):
        name = "llcfg.productions." + query
        lines = body(name)
        cold_regions = flag_regions(lines, ready_id, skip_when_set=True)
        require(any("llcfg.productions.preparefacts" in callnames(region) for region in cold_regions),
                f"{query} must guard fact preparation with its retained readiness field")
        require("llcheck.analysis.run" not in callnames(lines),
                f"{query} must not dispatch full analysis on every query")

    for module, cls, field, wrapper, factory in (
        ("lllanguage", "definition", "_dfa", "borrowedscanner", "llmunch.scanner.§factory.borrowed"),
        ("lllanguage", "definition", "_parser", "borrowedparser", "lllr.parser.§factory.borrowed"),
    ):
        owner = f"{module}.{cls}"
        match = re.search(rf'\.meta "{re.escape(owner)}\.{field}"="b" "[^"]+" \.attr (\d+)\b', texts[module])
        require(match, f"missing owner field metadata {owner}.{field}")
        ops = instructions(body(f"{owner}.{wrapper}"))
        targets = {args[0] for op, args in ops if op == "attrlink" and len(args) == 3
                   and args[1] == "a1" and args[2] == match[1]}
        require(targets, f"{wrapper} must address its anchored receiver field")
        refs = {args[0] for op, args in ops if op == "refmake" and len(args) == 2 and args[1] in targets}
        require(refs, f"{wrapper} must reference the field directly")
        require(not any(op in {"copy", "bcopy"} and len(args) >= 2 and args[1] in targets
                        for op, args in ops), f"{wrapper} snapshots its table field")
        require(factory in callnames(body(f"{owner}.{wrapper}")), f"{wrapper} must call borrowed factory")

    for name in ("lllanguage.request.§factory.borrowed", "llmunch.scanner.§factory.borrowed",
                 "lllr.parser.§factory.borrowed"):
        # RXAS quoted metadata may encode the section sign as UTF-8 bytes.
        text = "\n".join(body(name)).replace(r"\xC2\xA7", "§")
        signature = re.search(rf'^\s*\.meta "{re.escape(name)}"="b" "[^"]+" \S+ "([^"]+)"', text, re.M)
        require(signature and re.match(r"\w+=reference \.", signature[1]),
                f"{name} needs an explicit reference as its first formal")
        owner = name.split(".§factory.")[0]
        field = attribute(owner.split(".")[0], owner, "_owner")
        ops = instructions(body(name))
        if f'.meta "{name}.' in text:
            first = signature[1].split("=", 1)[0]
            binding = re.search(rf'\.meta "{re.escape(name)}\.{re.escape(first)}"="b" "reference \.[^"]+" ([ar]\d+)\b', text)
            require(binding and (binding[1] == "a1" or any(
                    op in {"copy", "link", "move"} and args == (binding[1], "a1") for op, args in ops)),
                    f"{name} local metadata must identify the incoming handle")
        require(binds_owner(ops, owner, field),
                f"{name} must bind the incoming reference handle")
        require("LL_BORROW_OWNER:" in text, f"{name} lacks checked-owner refusal")
        forbidden = {"lllanguage.definition.automaton", "lllanguage.definition.tables",
                     "lllr.tables.grammar", "llcfg.productions.source"}
        require(not forbidden.intersection(callnames(body(name)))
                and not any(target.endswith(".§factory.loaded") for target in callnames(body(name))),
                f"{name} reloads or snapshots prepared data")

    require("lllr.parser.runbody" in callnames(body("lllr.parser.run"))
            and not copies_receiver(instructions(body("lllr.parser.run"))),
            "parser.run must delegate with its live receiver")
    for name in ("llmunch.scanner.run", "llmunch.scanner.prepare", "lllr.parser.runbody", "lllr.parser.accepts",
                 "lllanguage.request.lex", "lllanguage.request.classify_tokens", "lllanguage.request.parse_tokens",
                 "lllanguage.request.ast", "lllanguage.request.projection"):
        ops = instructions(body(name))
        require(any(op == "reflink" for op, _ in ops), f"{name} needs a scoped live alias")
        require("LL_BORROW_OWNER:" in "\n".join(body(name)), f"{name} lacks owner-expiry handling")

    for name in ("lllr.parser.runbody", "lllr.parser.accepts"):
        calls = callnames(body(name))
        require("lllr.tables.grammar" not in calls and "llcfg.productions.source" not in calls,
                f"{name} copies production/grammar metadata")
        # The seed may inline the outer query or the entire scalar accessor.
        # Both alternatives must follow the retained tables -> CFG link.
        require(all(f"lllr.tables.{query}" in calls or inline_production_query(name, field)
                    for query, field in (("productionlength", "_length"), ("productionlhs", "_lhs"))),
                f"{name} must query retained production metadata")
    for name in ("lllr.tables.productionlength", "lllr.tables.productionlhs", "lllr.tables.symbolkind",
                 "lllr.tables.symbollabel", "lllr.tables.terminalname", "llcfg.productions.symbolkind",
                 "llcfg.productions.terminalname"):
        require(not any(target.endswith((".grammar", ".source")) for target in callnames(body(name))),
                f"{name} copies its metadata owner")

    # Owning readers choose scoped aliases at operation time, never persistent
    # self-references which would expire after returning/copying the wrapper.
    for name in ("llmunch.scanner.§factory", "lllr.parser.§factory", "lllanguage.request.§factory"):
        require(not any(op == "refmake" for op, _ in instructions(body(name))),
                f"{name} stores a self-reference into an owning wrapper")


if __name__ == "__main__":
    try:
        require(len(sys.argv) == 2, "usage: check-borrowed-rxas.py <built lib/rxfnsl/rexx directory>")
        check(Path(sys.argv[1]))
    except (OSError, ValueError) as error:
        print(f"BORROWED_RXAS|FAIL|{error}")
        sys.exit(1)
    print("BORROWED_RXAS|PASS")
