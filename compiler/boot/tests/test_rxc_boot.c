/*
 * cREXX License (MIT)
 *
 * Permanent focused regressions for rxc-boot (CC-AC-02):
 *  1. ITERATE inside DO ... ON SIGNAL ... END unwinds sigpush via sigpop
 *     (verifying the fix for legacy C rxc rxcp_emit_flow.c missing ITERATE sigpop).
 *  2. Short-circuit OP_AND (&) / OP_OR (|) with expose-mutating calls isolates
 *     call return registers from linked expose arguments
 *     (verifying the fix for legacy C rxc rxcp_emit_reg.c register aliasing).
 *  3. Atomic output refusal: malformed input returns non-zero and preserves
 *     any pre-existing -o destination file untouched.
 *  4. 7-bit ASCII grammar + raw >= 0x80 UTF-8 pass-through in comments and
 *     string literals ('§factory', "€£¥"), plus classes, interfaces, 1-D arrays,
 *     references, binary/packed intrinsics, and DO ... FOR.
 */

#include "rxc_boot.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_text_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    size_t len = strlen(text);
    if (!fp) return 0;
    if (len > 0 && fwrite(text, 1u, len, fp) != len) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

static char *read_text_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    size_t len = 0;
    char *buf;
    if (!fp) return NULL;
    buf = file2buf(fp, &len);
    fclose(fp);
    return buf;
}

static int run_cmd_capture(const char *cmd, char *out_buf, size_t out_cap) {
    if (out_cap > 0) out_buf[0] = '\0';
#if defined(_WIN32)
    /* cmd /c removes the outer quotes when a command has quoted arguments. */
    char quoted[4098];
    int n = snprintf(quoted, sizeof(quoted), "\"%s\"", cmd);
    FILE *pipe;
    if (n < 0 || (size_t)n >= sizeof(quoted)) return -1;
    pipe = _popen(quoted, "r");
#else
    FILE *pipe = popen(cmd, "r");
#endif
    size_t used = 0;
    int ch;
    int status;
    if (!pipe) return -1;
    while ((ch = fgetc(pipe)) != EOF) {
        if (used + 1u < out_cap) out_buf[used++] = (char)ch;
    }
    if (out_cap > 0) out_buf[used] = '\0';
#if defined(_WIN32)
    status = _pclose(pipe);
#else
    status = pclose(pipe);
#endif
    return status;
}

static int check_address(const char *rxas_boot, const char *rxbvm, const char *lib_rxbin) {
    char cmd[4096], out[4096];
    int result = 1;
    char *bin_dir = file_dir(lib_rxbin);
    const char *addr_prog =
        "options levelb\n"
        "import rxfnsb\n"
        "main: procedure = .int\n"
        "  arg cli = .string[]\n"
        "  argv = .string[]\n"
        "  out_str = ''\n"
        "  err_str = ''\n"
        "  argv[1] = cli[1]\n"
        "  argv[2] = '-v'\n"
        "  if cli[0] >= 1 then address crexx 'run :argv[]' output out_str error err_str\n"
        "  if rc = 0 & pos('crexx', lower(out_str)) > 0 then say 'ADDR_ARGV_OK'\n"
        "  else say 'ADDR_ARGV_FAIL:' || rc || ':' || err_str\n"
        "  return 0\n";
    RxcConfig cfg;
    if (!write_text_file("rxc_boot_addr.crexx", addr_prog)) {
        fprintf(stderr, "FAIL: cannot write rxc_boot_addr.crexx\n");
        goto done;
    }
    memset(&cfg, 0, sizeof(cfg));
    cfg.source_path = "rxc_boot_addr.crexx";
    cfg.output_spec = "rxc_boot_addr.rxas";
    cfg.import_roots = bin_dir ? bin_dir : ".";
    cfg.no_exe_import = 1;
    if (rxc_boot_compile_file(&cfg) != 0) {
        fprintf(stderr, "FAIL: rxc-boot failed on ADDRESS :argv[] fixture\n");
        goto done;
    }
    snprintf(cmd, sizeof(cmd), "\"%s\" -o rxc_boot_addr rxc_boot_addr.rxas", rxas_boot);
    if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
        fprintf(stderr, "FAIL: rxas-boot failed on rxc_boot_addr.rxas: %s\n", out);
        goto done;
    }
    snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload rxc_boot_addr.rxbin \"%s\" -a \"%s\"",
             rxbvm, lib_rxbin, rxbvm);
    if (run_cmd_capture(cmd, out, sizeof(out)) != 0 || strstr(out, "ADDR_ARGV_OK") == NULL) {
        fprintf(stderr, "FAIL: ADDRESS :argv[] execution failed: %s\n", out);
        goto done;
    }
    result = 0;
done:
    free(bin_dir);
    remove("rxc_boot_addr.crexx");
    remove("rxc_boot_addr.rxas");
    remove("rxc_boot_addr.rxbin");
    if (result == 0) printf("RXC_BOOT_ADDRESS|PASS\n");
    return result;
}

int main(int argc, char *argv[]) {
    const char *rxc_boot, *rxas_boot, *rxbvm;
    char cmd[4096];
    char out[4096];
    int rc;

    if (argc == 5 && strcmp(argv[1], "--address") == 0)
        return check_address(argv[2], argv[3], argv[4]);
    if (argc != 4) {
        fprintf(stderr, "Usage: test_rxc_boot <rxc-boot> <rxas-boot> <rxbvm>\n"
                        "       test_rxc_boot --address <rxas-boot> <rxbvm> <library.rxbin>\n");
        return 2;
    }
    rxc_boot = argv[1];
    rxas_boot = argv[2];
    rxbvm = argv[3];

    /* 0. CLI driver version check */
    snprintf(cmd, sizeof(cmd), "\"%s\" -v", rxc_boot);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    if (rc != 0 || strstr(out, "crexx") == NULL) {
        fprintf(stderr, "FAIL: rxc-boot -v failed (%d): %s\n", rc, out);
        return 1;
    }

    /* 1. Malformed input preserves prior output file */
    if (!write_text_file("rxc_boot_bad.crexx", "options levelb\nmain: procedure = .int\n  parse pull y\n") ||
        !write_text_file("rxc_boot_keep.rxas", "sentinel_keep\n")) {
        fprintf(stderr, "FAIL: cannot stage bad input fixture\n");
        return 1;
    }
    {
        RxcConfig cfg;
        char *kept;
        memset(&cfg, 0, sizeof(cfg));
        cfg.source_path = "rxc_boot_bad.crexx";
        cfg.output_spec = "rxc_boot_keep.rxas";
        cfg.no_exe_import = 1;
        rc = rxc_boot_compile_file(&cfg);
        if (rc == 0) {
            fprintf(stderr, "FAIL: rxc-boot accepted PARSE PULL in Level B\n");
            return 1;
        }
        kept = read_text_file("rxc_boot_keep.rxas");
        if (!kept || strcmp(kept, "sentinel_keep\n") != 0) {
            fprintf(stderr, "FAIL: rxc-boot clobbered prior output on error\n");
            free(kept);
            return 1;
        }
        free(kept);
        if (!write_text_file(cfg.source_path,
                "options levelb\nmain: procedure = .int\n  s = ''\n  assembler load s,'0'x\n  return 0\n") ||
            rxc_boot_compile_file(&cfg) == 0) {
            fprintf(stderr, "FAIL: rxc-boot must reject an incomplete ASSEMBLER byte\n");
            return 1;
        }
        /* Reject non-ASCII source operator U+00AC (rxc-boot stays 7-bit ASCII) */
        if (!write_text_file(cfg.source_path,
                "options levelb\nmain: procedure = .int\n  say \xc2\xac" "0\n  return 0\n") ||
            rxc_boot_compile_file(&cfg) == 0) {
            fprintf(stderr, "FAIL: rxc-boot must reject non-ASCII U+00AC operator\n");
            return 1;
        }
        /* Reject unmaskable signal BREAKPOINT (31) and class loop header */
        if (!write_text_file(cfg.source_path,
                "options levelb\nmain: procedure = .int\n  do\n    nop\n  on signal breakpoint\n    nop\n  end\n  return 0\n") ||
            rxc_boot_compile_file(&cfg) == 0) {
            fprintf(stderr, "FAIL: rxc-boot must reject masking BREAKPOINT\n");
            return 1;
        }
        if (!write_text_file(cfg.source_path,
                "options levelb\nc: class\n  v = .int\n  *: factory\n    return\nmain: procedure = .int\n  do x = .c() to 2\n    nop\n  end\n  return 0\n") ||
            rxc_boot_compile_file(&cfg) == 0) {
            fprintf(stderr, "FAIL: rxc-boot must reject class counted-DO header\n");
            return 1;
        }
    }

    /* 1b. Raw NUL byte in source file is rejected cleanly */
    {
        FILE *fp = fopen("rxc_boot_nul.crexx", "wb");
        RxcConfig cfg;
        const char raw_nul[] = "options levelb\nmain: procedure = .int\n\0say 1\n";
        if (!fp || fwrite(raw_nul, 1u, sizeof(raw_nul) - 1u, fp) != sizeof(raw_nul) - 1u) {
            if (fp) fclose(fp);
            fprintf(stderr, "FAIL: cannot write rxc_boot_nul.crexx\n");
            return 1;
        }
        fclose(fp);
        memset(&cfg, 0, sizeof(cfg));
        cfg.source_path = "rxc_boot_nul.crexx";
        cfg.parse_only = 1;
        cfg.no_exe_import = 1;
        if (rxc_boot_compile_file(&cfg) == 0) {
            fprintf(stderr, "FAIL: rxc-boot accepted raw NUL byte in source\n");
            return 1;
        }
        remove("rxc_boot_nul.crexx");
    }

    /* 2. ITERATE sigpop unwind + OP_AND/OP_OR expose call isolation + UTF-8 + OOP + DO FOR */
    {
        const char *prog =
            "/* Copyright René Jansen — UTF-8 comment pass-through */\n"
            "options levelb\n"
            "namespace bootreg\n"
            /* A CRLF is one separator for literal lookahead and ARG continuation. */
            "tables: procedure expose letters\r\n"
            "  constant letters = '4f'\r\n"
            "                     '4b'x as .binary\r\n"
            "  return\r\n"
            "pick: procedure = .int\r\n"
            "  arg x = .int, ,\r\n"
            "      ?y = .int\r\n"
            "  if ?y then return y\r\n"
            "  return x\r\n"
            "shape: interface\n"
            "  area: method = .int\n"
            "box: class implements .shape\n"
            "  _w = .int\n"
            "  *: factory\n"
            "    arg w = .int\n"
            "    _w = w\n"
            "    return\n"
            "  area: method = .int\n"
            "    return _w * _w\n"
            "bump_false: procedure = .boolean\n"
            "  arg expose v = .int\n"
            "  v = v + 10\n"
            "  return 0\n"
            "bump_true: procedure = .boolean\n"
            "  arg expose v = .int\n"
            "  v = v + 5\n"
            "  return 1\n"
            "check_iterate_unwind: procedure = .int\n"
            "  total = 0\n"
            "  do i = 1 to 4\n"
            "    do\n"
            "      if i = 2 then iterate\n"
            "      total = total + i\n"
            "    on signal division_by_zero\n"
            "      total = -999\n"
            "    end\n"
            "  end\n"
            "  /* After loop with ITERATE inside ON SIGNAL, handler MUST have been popped! */\n"
            "  caught_outer = 0\n"
            "  do\n"
            "    z = 0\n"
            "    bad = 10 <idiv> z\n"
            "    say bad\n"
            "  on signal division_by_zero\n"
            "    caught_outer = 1\n"
            "  end\n"
            "  return total * 10 + caught_outer\n"
            "check_inplace_binary_reads: procedure = .int\n"
            "  buf = .binary\n"
            "  sz = 4\n"
            "  assembler bresize buf,sz\n"
            "  <at..u8>(0) buf = 65\n"
            "  do i = 1 to 3\n"
            "    <at..u8>(i) buf = (<at..u8>(i - 1) buf) + 1\n"
            "  end\n"
            "  sl = <at..binary>(1, 2) buf\n"
            "  return <blen>(buf) * 100 + (<at..u8>(0) sl) * 10 + (<at..u8>(1) sl)\n"
            "flagbox: class\n"
            "  iv = .int with register.0.int\n"
            "  lf = .int with register.0.flags.library\n"
            "  uf = .int with register.0.flags.user\n"
            "  *: factory\n"
            "    arg n = .int, l = .int, u = .int\n"
            "    iv = n; lf = l; uf = u\n"
            "    return\n"
            "  read_sum: method = .int\n"
            "    return iv + lf + uf\n"
            "opt_flag_peek: procedure = .int\n"
            "  arg expose ?fb = .flagbox\n"
            "  if ?fb then return fb.read_sum()\n"
            "  return -7\n"
            "str_bool_check: procedure = .int\n"
            "  arg s = .string\n"
            "  do\n"
            "    if s then return 1\n"
            "    return 0\n"
            "  on signal conversion_error\n"
            "    return -1\n"
            "  end\n"
            "main: procedure = .int\n"
            "  say check_iterate_unwind()\n"
            "  say check_inplace_binary_reads()\n"
            "  x = 1\n"
            "  r1 = (x = 1) & bump_false(x)\n"
            "  say x r1\n"
            "  r2 = bump_false(x) | bump_true(x)\n"
            "  say x r2\n"
            "  s = .box(6) as .shape\n"
            "  say s.area()\n"
            "  cnt = 0\n"
            "  do k = 10 by 2 for 3\n"
            "    cnt = cnt + k\n"
            "  end\n"
            "  say cnt\n"
            "  tag = '" RXC_SEC "factory'\n"
            "  bin = tag as .binary\n"
            "  say <blen>(bin) (<at..u8>(0) bin) (<at..u8>(1) bin)\n"
            "  nul_str = \"00\"x\n"
            "  nul_bin = nul_str as .binary\n"
            "  say <blen>(nul_bin) (<at..u8>(0) nul_bin)\n"
            "  binding_index = 7\n"
            "  b = .int[]\n"
            "  b[1] = 9\n"
            "  say 'b_'binding_index'='b.1\n"
            "  fb = .flagbox(5, 65536, 16777216)\n"
            "  say fb.read_sum() opt_flag_peek(fb) opt_flag_peek() fb.read_sum()\n"
            "  say str_bool_check('1') str_bool_check('0') str_bool_check('abc')\n"
            "  say <blen>(letters) (<at..u8>(0) letters) (<at..u8>(1) letters) pick(1,42) pick(7)\r\n"
            "  parts = .string[]\n"
            "  source = 'first second third'\n"
            "  assembler parseplan parts,source,'50010800060003000300010000000000000001010600010106000101'x\n"
            "  marker = ''\n"
            "  assembler load marker,'01001111 01001011'B\n"
            "  say parts[1] parts[2] parts[3] marker\n"
            "  return 0\n";

        char *rxas_text;
        if (!write_text_file("rxc_boot_ok.crexx", prog)) {
            fprintf(stderr, "FAIL: cannot write rxc_boot_ok.crexx\n");
            return 1;
        }
        /* Exercise the actual Stage-0 driver, including an empty import root. */
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" --no-exe-import -o rxc_boot_ok rxc_boot_ok.crexx",
                 rxc_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed (%d): %s\n", rc, out);
            return 1;
        }
        rxas_text = read_text_file("rxc_boot_ok.rxas");
        if (!rxas_text || strstr(rxas_text, "sigpop \"DIVISION_BY_ZERO\"") == NULL) {
            fprintf(stderr, "FAIL: emitted RXAS missing sigpop unwind\n");
            free(rxas_text);
            return 1;
        }
        {
            const char *sf = rxas_text;
            while ((sf = strstr(sf, "   setflags ")) != NULL) {
                const char *nl_pos = strchr(sf, '\n');
                size_t len = nl_pos ? (size_t)(nl_pos - sf) : strlen(sf);
                if (len >= 2u && sf[len - 2u] == ',' && sf[len - 1u] == '0') {
                    fprintf(stderr, "FAIL: emitted destructive setflags ...,0: %.*s\n", (int)len, sf);
                    free(rxas_text);
                    return 1;
                }
                sf += len;
            }
        }
        {
            const char *fn_start = strstr(rxas_text, "\ncheck_inplace_binary_reads()");
            const char *fn_end = fn_start ? strstr(fn_start + 1, "\nmain()") : NULL;
            const char *scan = fn_start;
            int bcopy_count = 0;
            while (scan && fn_end && (scan = strstr(scan, "   bcopy ")) != NULL && scan < fn_end) {
                bcopy_count++;
                scan += 9;
            }
            /* Only the two `.binary` variable definitions (`buf = .binary` and `sl = ...`) may emit bcopy (2 total, 0 on reads). */
            if (!fn_start || !fn_end || bcopy_count != 2) {
                fprintf(stderr, "FAIL: check_inplace_binary_reads emitted %d bcopy (expected 2)\n", bcopy_count);
                free(rxas_text);
                return 1;
            }
        }
        free(rxas_text);

        snprintf(cmd, sizeof(cmd), "\"%s\" -o rxc_boot_ok rxc_boot_ok.rxas", rxas_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxas-boot failed (%d): %s\n", rc, out);
            return 1;
        }

        snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload rxc_boot_ok.rxbin", rxbvm);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxbvm execution failed (%d): %s\n", rc, out);
            return 1;
        }

        {
            /* Expected:
             * check_iterate_unwind: (1 + 3 + 4) * 10 + 1 = 81
             * check_inplace_binary_reads: 4 * 100 + 66 * 10 + 67 = 1127
             * x=1 -> bump_false(x=11), r1=0 -> "11 0"
             * bump_false(x=21) | bump_true(x=26), r2=1 -> "26 1"
             * s.area() = 36
             * 10 + 12 + 14 = 36
             * blen('§factory') = 9 bytes (0xC2=194, 0xA7=167 + 7 ASCII) -> "9 194 167"
             */
            const char *expected = "81\n1127\n11 0\n26 1\n36\n36\n9 194 167\n1 0\nb_7=9\n16842757 16842757 -7 16842757\n1 0 -1\n"
                                   "2 79 75 42 7\nfirst second third OK\n";
            /* Normalize CRLF on Windows if present */
            char norm[4096];
            size_t ni = 0, oi;
            for (oi = 0; out[oi] && ni + 1u < sizeof(norm); oi++) {
                if (out[oi] != '\r') norm[ni++] = out[oi];
            }
            norm[ni] = '\0';
            if (strcmp(norm, expected) != 0) {
                fprintf(stderr, "FAIL: unexpected VM output:\n--- got ---\n%s\n--- expected ---\n%s\n",
                        norm, expected);
                return 1;
            }
        }
    }

    /* 6. Reject retired multi-domain register.0 overlays */
    {
        const char *bad_reg0 =
            "options levelb\n"
            "multi: class\n"
            "  iv = .int with register.0.int\n"
            "  sv = .string with register.0.string\n";
        if (!write_text_file("rxc_boot_multi_reg0.crexx", bad_reg0)) {
            fprintf(stderr, "FAIL: cannot write rxc_boot_multi_reg0.crexx\n");
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" --no-exe-import -o rxc_boot_multi_reg0 rxc_boot_multi_reg0.crexx",
                 rxc_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        remove("rxc_boot_multi_reg0.crexx");
        remove("rxc_boot_multi_reg0.rxas");
        if (rc == 0 || strstr(out, "register.0") == NULL) {
            fprintf(stderr, "FAIL: multi-domain register.0 was not rejected (rc=%d): %s\n", rc, out);
            return 1;
        }
    }

    /* 7. Release 1 Level B Lockdown negative diagnostics (CC-AC-11) */
    {
        static const struct {
            const char *label;
            const char *src;
            const char *needle;
        } neg_cases[] = {
            { "select_case_id",
              "options levelb\nmain: procedure = .int\n  x = 1\n  select case x\n    when 1 then nop\n    otherwise nop\n  end\n  return 0\n",
              "SELECT expr (without CASE)" },
            { "select_case_paren",
              "options levelb\nmain: procedure = .int\n  x = 1\n  select case (x + 1)\n    when 2 then nop\n    otherwise nop\n  end\n  return 0\n",
              "SELECT expr (without CASE)" },
            { "clear_non_array",
              "options levelb\nmain: procedure = .int\n  x = 42\n  clear x\n  return 0\n",
              "#NOT_AN_ARRAY" },
            { "clear_subscripted",
              "options levelb\nmain: procedure = .int\n  a = .string[]\n  clear a[1]\n  return 0\n",
              "#INVALID_LHS_ARRAY" },
            { "clear_fixed_array",
              "options levelb\nmain: procedure = .int\n  a = .int[4]\n  clear a\n  return 0\n",
              "#ARRAY_DIMS_MISMATCH" },
            { "clear_trailing_tok",
              "options levelb\nmain: procedure = .int\n  a = .string[]\n  clear a extra\n  return 0\n",
              "unexpected token" },
            { "append_rejected",
              "options levelb\nmain: procedure = .int\n  a = .string[]\n  append a with 'x'\n  return 0\n",
              "outside Level B" },
            { "insert_rejected",
              "options levelb\nmain: procedure = .int\n  a = .string[]\n  insert a with 'x' at 1\n  return 0\n",
              "outside Level B" },
            { "remove_rejected",
              "options levelb\nmain: procedure = .int\n  a = .string[]\n  remove a at 1\n  return 0\n",
              "outside Level B" },
            { "colon_label_do_rejected",
              "options levelb\nmain: procedure = .int\n  outer: do\n    nop\n  end\n  return 0\n",
              "unsupported Level B" },
            { "do_end_mismatch",
              "options levelb\nmain: procedure = .int\n  do label outer for 2\n    nop\n  end wrong\n  return 0\n",
              "does not match" },
            { "do_duplicate_label",
              "options levelb\nmain: procedure = .int\n  do label a for 2 label b\n    nop\n  end\n  return 0\n",
              "duplicate LABEL" },
            { "do_nonrep_iterate",
              "options levelb\nmain: procedure = .int\n  do label blk\n    iterate blk\n  end blk\n  return 0\n",
              "cannot ITERATE" },
            { "parse_arg_rejected",
              "options levelb\nmain: procedure = .int\n  parse arg a b\n  return 0\n",
              "outside Level B" },
            { "parse_pull_rejected",
              "options levelb\nmain: procedure = .int\n  parse pull a\n  return 0\n",
              "outside Level B" },
            { "parse_source_rejected",
              "options levelb\nmain: procedure = .int\n  parse source a\n  return 0\n",
              "outside Level B" },
            { "parse_version_rejected",
              "options levelb\nmain: procedure = .int\n  parse version a\n  return 0\n",
              "outside Level B" },
            { "parse_caseless_rejected",
              "options levelb\nmain: procedure = .int\n  s = 'Abc'\n  parse caseless var s a\n  return 0\n",
              "outside Level B" },
            { "parse_trim_rejected",
              "options levelb\nmain: procedure = .int\n  s = ' Abc '\n  parse var s a trim\n  return 0\n",
              "outside Level B" },
            { "parse_into_rejected",
              "options levelb\nmain: procedure = .int\n  s = 'a b'\n  parse var s a into arr\n  return 0\n",
              "outside Level B" },
            { "parse_dynamic_delim_rejected",
              "options levelb\nmain: procedure = .int\n  s = 'a:b'; d = ':'\n  parse var s a (d) b\n  return 0\n",
              "outside Level B" },
            { "parse_dynamic_pos_rejected",
              "options levelb\nmain: procedure = .int\n  s = 'abcd'; p = 2\n  parse var s a +(p) b\n  return 0\n",
              "outside Level B" },
            { "parse_value_missing_with",
              "options levelb\nmain: procedure = .int\n  parse value 'a b' a b\n  return 0\n",
              "requires WITH" },
            { "parse_shorthand_rejected",
              "options levelb\nmain: procedure = .int\n  parse 'a b' a b\n  return 0\n",
              "outside Level B" },
            { "parse_undeclared_var",
              "options levelb\nmain: procedure = .int\n  parse var missing_src a b\n  return 0\n",
              "unknown variable missing_src" },
            { "mid_numeric_inherited_rejected",
              "options levelb\nmain: procedure = .int\n  x = 1\n  numeric digits inherited\n  return x\n",
              "inherited is only valid in leading" },
            { "options_conflicting_floats",
              "options levelb floats_decimal floats_binary\nmain: procedure = .int\n  return 0\n",
              "conflicting float options" },
            { "options_conflicting_numeric",
              "options levelb numeric_common numeric_classic\nmain: procedure = .int\n  return 0\n",
              "conflicting numeric options" }
        };
        size_t ni;
        for (ni = 0; ni < sizeof(neg_cases) / sizeof(neg_cases[0]); ni++) {
            if (!write_text_file("rxc_boot_neg.crexx", neg_cases[ni].src)) {
                fprintf(stderr, "FAIL: cannot write rxc_boot_neg.crexx\n");
                return 1;
            }
            snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" --no-exe-import -dp rxc_boot_neg.crexx", rxc_boot);
            rc = run_cmd_capture(cmd, out, sizeof(out));
            if (rc == 0 || strstr(out, neg_cases[ni].needle) == NULL) {
                fprintf(stderr, "FAIL [%s]: expected '%s' rejection (rc=%d): %s\n",
                        neg_cases[ni].label, neg_cases[ni].needle, rc, out);
                remove("rxc_boot_neg.crexx");
                return 1;
            }
        }
        remove("rxc_boot_neg.crexx");
    }

    /* 8. Core Lockdown execution: <has>, <ushr>, SELECT (case var), 1-D CLEAR, DO LABEL,
     *    static PARSEPLAN v1, mid-body NUMERIC, compound CONSTANT + pre-pass, factory/script
     *    RETURN, inner-scope ON SIGNAL dereference unlink, and .get/.set property sugar */
    {
        const char *lockdown_prog =
            "options levelb srcmap comments_classic comments_nested comments_nonested\n"
            "namespace lockdown\n"
            /* Forward consumer BEFORE declaring routine (8c: file-wide shared CONSTANT pre-pass) */
            "early_const_reader: procedure = .int expose SHARED_MASK SHARED_TAG\n"
            "  reg_v = 0\n"
            "  assembler load reg_v,SHARED_MASK\n"
            "  if SHARED_TAG == 'LOCK' then return reg_v + SHARED_MASK\n"
            "  return -1\n"
            "const_defs: procedure expose SHARED_MASK SHARED_TAG\n"
            "  constant SHARED_MASK = ((1 <shl> 5) <or> (3 <shl> 1)) + (-1 <ushr> 62)\n"
            "  constant SHARED_TAG = 'LOCK'\n"
            "  return\n"
            /* Holder class for CLEAR on self attribute & obj.attr + factory RETURN expr (4, 8d) */
            "bag: class\n"
            "  items = .string[]\n"
            "  *: factory\n"
            "    arg first = .string\n"
            "    items = .string[]\n"
            "    items[1] = first\n"
            "    return\n"
            "  clone_preset: factory\n"
            "    other = .bag('from_factory_expr')\n"
            "    return other\n"
            "  push2: method = .int\n"
            "    items[2] = 'two'\n"
            "    return items[0]\n"
            "  wipe_self: method = .int\n"
            "    clear items\n"
            "    return items[0]\n"
            "  count: method = .int\n"
            "    return items[0]\n"
            /* Property sugar class (.get / .set) including default stem-like assignment (8j) */
            "kvmap: class\n"
            "  _keys = .string[]\n"
            "  _vals = .string[]\n"
            "  _def = .string\n"
            "  *: factory\n"
            "    _keys = .string[]; _vals = .string[]; _def = 'NONE'\n"
            "    return\n"
            "  set: method = .void\n"
            "    arg ?k = .string, v = .string\n"
            "    if \\?k then do\n"
            "      _def = v\n"
            "      clear _keys\n"
            "      clear _vals\n"
            "      return\n"
            "    end\n"
            "    do i = 1 to _keys[0]\n"
            "      if _keys[i] == k then do; _vals[i] = v; return; end\n"
            "    end\n"
            "    n = _keys[0] + 1\n"
            "    _keys[n] = k\n"
            "    _vals[n] = v\n"
            "    return\n"
            "  get: method = .string\n"
            "    arg k = .string\n"
            "    do i = 1 to _keys[0]\n"
            "      if _keys[i] == k then return _vals[i]\n"
            "    end\n"
            "    return _def\n"
            "clear_exposed: procedure = .void\n"
            "  arg expose a = .int[]\n"
            "  clear a\n"
            "  return\n"
            "check_inner_deref_signal: procedure = .int\n"
            "  target = 50\n"
            "  r = reference target\n"
            "  caught = 0\n"
            "  do\n"
            "    do k = 1 to 2\n"
            "      d = dereference r\n"
            "      d = d + 7\n"
            "      z = 0\n"
            "      bad = 1 <idiv> z\n"
            "      say bad\n"
            "    end\n"
            "  on signal division_by_zero\n"
            "    caught = 1\n"
            "  end\n"
            "  return target * 10 + caught\n"
            "check_do_labels: procedure = .int\n"
            "  target = 100\n"
            "  r = reference target\n"
            "  acc = 0\n"
            "  r_outer = 0\n"
            "  do label outer while r_outer < 4\n"
            "    r_outer = r_outer + 1\n"
            "    j = 0\n"
            "    do forever label inner\n"
            "      j = j + 1\n"
            "      do\n"
            "        d = dereference r\n"
            "        d = d + 1\n"
            "        if r_outer = 2 & j = 1 then iterate outer\n"
            "        if r_outer = 4 & j = 2 then leave outer\n"
            "      on signal division_by_zero\n"
            "        acc = -999\n"
            "      end\n"
            "      acc = acc + r_outer * 10 + j\n"
            "      if j = 2 then leave inner\n"
            "    end inner\n"
            "  end outer\n"
            "  /* Simple non-repetitive DO LABEL + counted DO LABEL + 'label' as var */\n"
            "  blk_v = 0\n"
            "  do label once_blk\n"
            "    blk_v = 5\n"
            "    if blk_v = 5 then leave once_blk\n"
            "    blk_v = 99\n"
            "  end once_blk\n"
            "  csum = 0\n"
            "  do label cloop idx = 1 to 3\n"
            "    if idx = 2 then iterate cloop\n"
            "    csum = csum + idx\n"
            "  end cloop\n"
            "  lsum = 0\n"
            "  do label = 1 to 2\n"
            "    lsum = lsum + label\n"
            "  end label\n"
            "  return target * 1000 + acc + blk_v * 10 + csum + lsum\n"
            "check_parse_and_props: procedure = .string\n"
            "  s = 'alpha;beta;gamma'\n"
            "  joined = ''\n"
            "  do while s \\== ''\n"
            "    parse var s head ';' s\n"
            "    if joined == '' then joined = head\n"
            "    else joined = joined || '|' || head\n"
            "  end\n"
            "  parse upper var joined u1 '|' . '|' u3\n"
            "  num = 0; tail = ''\n"
            "  parse lower value '  42:" RXC_SEC "Hi' with num ':' 1 all_low\n"
            "  parse value 'abcdef' with 2 c1 +2 c2 =5 c3\n"
            "  m = .kvmap()\n"
            "  m. = 'DEF'\n"
            "  m['k1'] = u1\n"
            "  m.MixCase = u3\n"
            "  sub = 'dyn'\n"
            "  parse value 'val99' with m.sub.leaf\n"
            "  return m['k1'] || ',' || m.MixCase || ',' || num || ',' || c1 || ',' || c2 || ',' || c3 || ',' || m['dyn.leaf'] || ',' || m.missing\n"
            "main: procedure = .int\n"
            "  /* 1 & 2: <has> and <ushr> + compound local constant + ASSEMBLER immediate */\n"
            "  constant LOCAL_C = ((0xff <clear> 0x0f) <ushr> 2) + (<not> 0) + (17 <mod> 5) + (17 <idiv> 5)\n"
            "  asm_c = 0\n"
            "  assembler load asm_c,LOCAL_C\n"
            "  say (6 <has> 2) (4 <has> 6) (5 <has> 0) (0 <has> 0)\n"
            "  say (-1 <ushr> 60) (0x8000000000000000 <ushr> 63) asm_c early_const_reader()\n"
            "  /* 3: SELECT with declared local named 'case' works */\n"
            "  case = 'ok'\n"
            "  sel_res = 0\n"
            "  select case || '!'\n"
            "    when 'ok!' then sel_res = 77\n"
            "    otherwise sel_res = -1\n"
            "  end\n"
            "  /* 4 & 8d: CLEAR on local, exposed formal, self attr, obj.attr + factory return expr */\n"
            "  ia = .int[]; ia[1] = 10; ia[2] = 20\n"
            "  n_before = ia[0]\n"
            "  call clear_exposed ia\n"
            "  b1 = .bag('one')\n"
            "  b1_two = b1.push2()\n"
            "  b1_after_self = b1.wipe_self()\n"
            "  b2 = .bag.clone_preset()\n"
            "  b2_init = b2.count()\n"
            "  clear b2.items\n"
            "  b2_after_ext = b2.count()\n"
            "  say sel_res n_before ia[0] b1_two b1_after_self b2_init b2_after_ext\n"
            "  /* 8a: Mid-body NUMERIC */\n"
            "  d1 = (1d / 3d) || ''\n"
            "  numeric digits 6\n"
            "  d2 = (1d / 3d) || ''\n"
            "  say d1 d2\n"
            "  /* 5, 6, 8i, 8j */\n"
            "  say check_inner_deref_signal()\n"
            "  say check_do_labels()\n"
            "  say check_parse_and_props()\n"
            "  return 0\n";

        char *rxas_text;
        if (!write_text_file("rxc_boot_lock.crexx", lockdown_prog)) {
            fprintf(stderr, "FAIL: cannot write rxc_boot_lock.crexx\n");
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" --no-exe-import -o rxc_boot_lock rxc_boot_lock.crexx",
                 rxc_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed on lockdown fixture (%d): %s\n", rc, out);
            return 1;
        }
        rxas_text = read_text_file("rxc_boot_lock.rxas");
        if (!rxas_text ||
            strstr(rxas_text, ".globals=0\n") == NULL ||
            strstr(rxas_text, "   iushr ") == NULL ||
            strstr(rxas_text, "   parseplan ") == NULL ||
            strstr(rxas_text, "   attrgets ") == NULL ||
            strstr(rxas_text, "   setnumdgts 6\n") == NULL) {
            fprintf(stderr, "FAIL: lockdown RXAS missing expected shapes (.globals=0 / iushr / parseplan / attrgets / setnumdgts)\n");
            free(rxas_text);
            return 1;
        }
        free(rxas_text);

        snprintf(cmd, sizeof(cmd), "\"%s\" -o rxc_boot_lock rxc_boot_lock.rxas", rxas_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxas-boot failed on rxc_boot_lock.rxas (%d): %s\n", rc, out);
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload rxc_boot_lock.rxbin", rxbvm);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxbvm failed on rxc_boot_lock.rxbin (%d): %s\n", rc, out);
            return 1;
        }
        {
            /* Verify exact computed values:
             * SHARED_MASK = (32 | 6) + 3 = 41 -> early_const_reader = 82
             * LOCAL_C = (0xf0 >> 2)=60 + (-1) + 2 + 3 = 64
             * check_inner_deref_signal: target=57 -> 57*10 + 1 = 571
             * check_do_labels:
             *   r_outer=1: j=1 (d=101, acc=11), j=2 (d=102, acc=23, leave inner)
             *   r_outer=2: j=1 (d=103, iterate outer)
             *   r_outer=3: j=1 (d=104, acc=54), j=2 (d=105, acc=86, leave inner)
             *   r_outer=4: j=1 (d=106, acc=127), j=2 (d=107, leave outer)
             *   target=107, acc=127, blk_v=5 (*10=50), csum=1+3=4, lsum=1+2=3
             *   107*1000 + 127 + 50 + 4 + 3 = 107184
             */
            const char *expected_lock =
                "1 1 0 0\n"
                "15 1 64 82\n"
                "77 2 0 2 0 1 0\n"
                "0.333333333333333333 0.333333\n"
                "571\n"
                "107184\n"
                "ALPHA,GAMMA,42,bc,d,ef,val99,DEF\n";
            char norm[4096];
            size_t ni = 0, oi;
            for (oi = 0; out[oi] && ni + 1u < sizeof(norm); oi++) {
                if (out[oi] != '\r') norm[ni++] = out[oi];
            }
            norm[ni] = '\0';
            if (strcmp(norm, expected_lock) != 0) {
                fprintf(stderr, "FAIL: unexpected lockdown VM output:\n--- got ---\n%s\n--- expected ---\n%s\n",
                        norm, expected_lock);
                return 1;
            }
        }
        remove("rxc_boot_lock.crexx");
        remove("rxc_boot_lock.rxas");
        remove("rxc_boot_lock.rxbin");
    }

    /* 9. Polymorphic <min>/<max>/<abs>/<sign> angle-bracket intrinsics, real library BIF preservation,
     *    local shadowing, .ns..proc(...), OPTIONS float remapping, and cross-namespace ambiguity */
    {
        const char *rxfnsb_stub =
            "options levelb\n"
            "namespace rxfnsb expose length upper intmin\n"
            "length: procedure = .int\n  arg s = .string\n  return -999\n"
            "upper: procedure = .string\n  arg s = .string\n  return 'STUB'\n"
            "intmin: procedure = .int\n  arg first = .int, ... = .int\n  return -777\n";

        const char *angle_prog =
            "options levelb floats_decimal\n"
            "/* Zero-import angle-bracket intrinsics + bare RETURN -> 0 (8d) + floats_decimal .float remap (8f) */\n"
            "constant C_FOLD = <max>(<min>(20, 9), <abs>(-15)) + <sign>(-4)\n"
            "f = .float(1) / .float(3)\n"
            "b = '414243'x as .binary\n"
            "sa = .string[]; sa[1] = 'x'; sa[2] = 'y'; hi1 = sa[0]; clear sa; hi2 = sa[0]\n"
            "say C_FOLD <blen>(b) hi1 hi2\n"
            "say <min>(9) <min>(7, -3, 12, -8, 4) <max>(7, -3, 12, -8, 4)\n"
            "say <sign>(-42) <sign>(0) <sign>(99) <abs>(-123) <abs>(0) <abs>(45)\n"
            "say <min>(2.5d, -1.25d, 4.5d) <max>(2.5d, -1.25d, 4.5d) <abs>(-5d) <sign>(-2.5d) <sign>(0d) <sign>(2.5d)\n"
            "min_ovf = 0\n"
            "do\n"
            "  bad_abs = <abs>(-9223372036854775807 - 1)\n"
            "  say bad_abs\n"
            "on signal overflow_underflow\n"
            "  min_ovf = 1\n"
            "end\n"
            "say min_ovf f\n"
            "return\n";

        const char *lib_preserve_prog =
            "options levelb\n"
            "import rxfnsb\n"
            "main: procedure = .int\n"
            "  fl_nan = 0.0 / 0.0\n"
            "  nan_err = 0\n"
            "  do\n"
            "    bad_f = <min>(1.5, fl_nan)\n"
            "    say bad_f\n"
            "  on signal invalid_arguments\n"
            "    nan_err = 1\n"
            "  end\n"
            "  say length('abc') upper('abc') intmin(10, 20) <min>(2.5, -1.5, 4.0) <max>(2.5, -1.5) <abs>(-3.5) <sign>(-0.0) nan_err\n"
            "  return 0\n";

        const char *shadow_and_ambig_a =
            "options levelb\n"
            "namespace nsa expose dupfn dotproc\n"
            "dupfn: procedure = .int\n  arg a = .int\n  return a + 1\n"
            "dotproc: procedure = .int\n  arg a = .int\n  return a * 3\n";

        const char *shadow_and_ambig_b =
            "options levelb\n"
            "namespace nsb expose dupfn\n"
            "dupfn: procedure = .int\n  arg a = .int, b = .int\n  return a + b\n";

        const char *ambig_bad =
            "options levelb\n"
            "import nsa\n"
            "import nsb\n"
            "main: procedure = .int\n"
            "  return dupfn(1)\n";

        const char *shadow_ok =
            "options levelb floats_binary\n"
            "import rxfnsb\n"
            "import nsa\n"
            "import nsb\n"
            "length: procedure = .int\n"
            "  arg s = .string\n"
            "  return 777\n"
            "dupfn: procedure = .int\n"
            "  arg x = .int\n"
            "  return x + 100\n"
            "main: procedure = .int\n"
            "  d = .decimal(4d) / 2d\n"
            "  call .nsa..dotproc(5)\n"
            "  say length('abc') dupfn(5) .nsa..dotproc(6) nsb..dupfn(3, 4) (d = 2.0)\n"
            "  return 0\n";

        char *rxas_text;
        if (!write_text_file("rxfnsb_stub.crexx", rxfnsb_stub) ||
            !write_text_file("rxc_boot_angle.crexx", angle_prog) ||
            !write_text_file("rxc_boot_lib.crexx", lib_preserve_prog) ||
            !write_text_file("nsa_mod.crexx", shadow_and_ambig_a) ||
            !write_text_file("nsb_mod.crexx", shadow_and_ambig_b) ||
            !write_text_file("ambig_bad.crexx", ambig_bad) ||
            !write_text_file("shadow_ok.crexx", shadow_ok)) {
            fprintf(stderr, "FAIL: cannot stage BIF/ambiguity fixtures\n");
            return 1;
        }

        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o rxc_boot_angle rxc_boot_angle.crexx",
                 rxc_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed on angle fixture (%d): %s\n", rc, out);
            return 1;
        }
        rxas_text = read_text_file("rxc_boot_angle.rxas");
        if (!rxas_text ||
            strstr(rxas_text, "   call") != NULL ||
            strstr(rxas_text, "   ilt ") == NULL ||
            strstr(rxas_text, "   igt ") == NULL ||
            strstr(rxas_text, "   dlt ") == NULL ||
            strstr(rxas_text, "   dgt ") == NULL ||
            strstr(rxas_text, "   ddiv ") == NULL) {
            fprintf(stderr, "FAIL: angle RXAS emitted external call or missed ilt/igt/dlt/dgt/ddiv opcodes\n");
            free(rxas_text);
            return 1;
        }
        free(rxas_text);

        /* Assemble & run standalone without linking any library (proves 0 external calls!) */
        snprintf(cmd, sizeof(cmd), "\"%s\" -o rxc_boot_angle rxc_boot_angle.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
            fprintf(stderr, "FAIL: rxas-boot failed on rxc_boot_angle.rxas: %s\n", out);
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload rxc_boot_angle.rxbin", rxbvm);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
            fprintf(stderr, "FAIL: rxbvm failed on rxc_boot_angle.rxbin: %s\n", out);
            return 1;
        }
        {
            const char *expected_angle =
                "14 3 2 0\n"
                "9 -8 12\n"
                "-1 0 1 123 0 45\n"
                "-1.25 4.5 5 -1 0 1\n"
                "1 0.333333333333333333\n";
            char norm[4096];
            size_t ni = 0, oi;
            for (oi = 0; out[oi] && ni + 1u < sizeof(norm); oi++) {
                if (out[oi] != '\r') norm[ni++] = out[oi];
            }
            norm[ni] = '\0';
            if (strcmp(norm, expected_angle) != 0) {
                fprintf(stderr, "FAIL: unexpected angle intrinsic VM output:\n--- got ---\n%s\n--- expected ---\n%s\n",
                        norm, expected_angle);
                return 1;
            }
        }

        /* Verify ordinary BIF names (length, upper, intmin) call rxfnsb_stub rather than being hijacked */
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o rxfnsb_stub rxfnsb_stub.crexx", rxc_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxc-boot rxfnsb_stub: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o rxc_boot_lib rxc_boot_lib.crexx", rxc_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxc-boot rxc_boot_lib: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" -o rxfnsb_stub rxfnsb_stub.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxas rxfnsb_stub: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" -o rxc_boot_lib rxc_boot_lib.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxas rxc_boot_lib: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload rxc_boot_lib.rxbin rxfnsb_stub.rxbin", rxbvm);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0 || strstr(out, "-999 STUB -777 -1.5 2.5 3.5 0 1") == NULL) {
            fprintf(stderr, "FAIL: rxbvm rxc_boot_lib did not invoke real rxfnsb_stub procedures: %s\n", out);
            return 1;
        }

        /* 8h: Strict imported callable collision ambiguity even when arities differ */
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -dp ambig_bad.crexx", rxc_boot);
        rc = run_cmd_capture(cmd, out, sizeof(out));
        if (rc == 0 || strstr(out, "ambiguous callable dupfn") == NULL) {
            fprintf(stderr, "FAIL: expected ambiguous callable dupfn rejection (rc=%d): %s\n", rc, out);
            return 1;
        }

        /* Local shadowing of length/dupfn + .nsa..dotproc + floats_binary .decimal->.float remap */
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o nsa_mod nsa_mod.crexx", rxc_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed on nsa_mod: %s\n", out);
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o nsb_mod nsb_mod.crexx", rxc_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed on nsb_mod: %s\n", out);
            return 1;
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" -x -i \"\" -s . --no-exe-import -o shadow_ok shadow_ok.crexx", rxc_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) {
            fprintf(stderr, "FAIL: rxc-boot failed on shadow_ok: %s\n", out);
            return 1;
        }
        rxas_text = read_text_file("shadow_ok.rxas");
        if (!rxas_text || strstr(rxas_text, "   fdiv ") == NULL || strstr(rxas_text, "   strlen ") != NULL) {
            fprintf(stderr, "FAIL: shadow_ok RXAS missing fdiv or wrongly inlined shadowed length()\n");
            free(rxas_text);
            return 1;
        }
        free(rxas_text);

        snprintf(cmd, sizeof(cmd), "\"%s\" -o nsa_mod nsa_mod.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxas nsa_mod: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" -o nsb_mod nsb_mod.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxas nsb_mod: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" -o shadow_ok shadow_ok.rxas", rxas_boot);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0) { fprintf(stderr, "FAIL: rxas shadow_ok: %s\n", out); return 1; }
        snprintf(cmd, sizeof(cmd), "\"%s\" --no-autoload shadow_ok.rxbin nsa_mod.rxbin nsb_mod.rxbin", rxbvm);
        if (run_cmd_capture(cmd, out, sizeof(out)) != 0 || strstr(out, "777 105 18 7 1") == NULL) {
            fprintf(stderr, "FAIL: rxbvm shadow_ok failed: %s\n", out);
            return 1;
        }

        remove("rxfnsb_stub.crexx");
        remove("rxfnsb_stub.rxas");
        remove("rxfnsb_stub.rxbin");
        remove("rxc_boot_angle.crexx");
        remove("rxc_boot_angle.rxas");
        remove("rxc_boot_angle.rxbin");
        remove("rxc_boot_lib.crexx");
        remove("rxc_boot_lib.rxas");
        remove("rxc_boot_lib.rxbin");
        remove("nsa_mod.crexx");
        remove("nsa_mod.rxas");
        remove("nsa_mod.rxbin");
        remove("nsb_mod.crexx");
        remove("nsb_mod.rxas");
        remove("nsb_mod.rxbin");
        remove("ambig_bad.crexx");
        remove("shadow_ok.crexx");
        remove("shadow_ok.rxas");
        remove("shadow_ok.rxbin");
    }

    remove("rxc_boot_bad.crexx");
    remove("rxc_boot_keep.rxas");
    remove("rxc_boot_ok.crexx");
    remove("rxc_boot_ok.rxas");
    remove("rxc_boot_ok.rxbin");
    printf("RXC_BOOT_REGRESSIONS|PASS\n");
    return 0;
}
