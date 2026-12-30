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
        "  address crexx 'run :argv[]' output out_str error err_str\n"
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
    if (!write_text_file("rxc_boot_bad.crexx", "options levelb\nmain: procedure = .int\n  parse var x y\n") ||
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
            fprintf(stderr, "FAIL: rxc-boot accepted PARSE in Level B\n");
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

    remove("rxc_boot_bad.crexx");
    remove("rxc_boot_keep.rxas");
    remove("rxc_boot_ok.crexx");
    remove("rxc_boot_ok.rxas");
    remove("rxc_boot_ok.rxbin");
    printf("RXC_BOOT_REGRESSIONS|PASS\n");
    return 0;
}
