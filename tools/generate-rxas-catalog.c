/* cREXX License (MIT). Build-time SDK view of the owning native metadata. */
#include "rxdefs.h"
#include "rxvmentry.h"
#include "rxvmparse_bindings.h"
#include "rxvminvoke.h"
#include "rxvmroots.h"
#include "rxas-catalog-liveness.h"
#include <errno.h>
#include "rxas_local_rules.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifndef LL_RXAS_CATALOG_FINGERPRINT
#error LL_RXAS_CATALOG_FINGERPRINT must identify the owning metadata inputs
#endif

static void quoted(FILE *out, const char *text) {
    fputc('\'', out);
    for (; *text; ++text) {
        fputc(*text, out);
        if (*text == '\'') fputc('\'', out);
    }
    fputc('\'', out);
}

/* Generate from the same DECL_ONLY objects that rx_core_binding_classify
 * reads. A core callable claimed by another provider is also a conflict.
 * Shared across llrxascatalog methods (as_methods=1) and standalone
 * rxfnsl-rxas-free llcoredecl procedures (as_methods=0). */
static void emit_core_binding_row(FILE *out, const char *body,
                                  const char *provider, const char *symbol,
                                  const char *type, const char *args) {
    fputs(body, out);
    fputs("if symbol == ", out);
    quoted(out, symbol);
    fputs(" then do\n", out);
    fputs(body, out);
    fputs("  if provider \\== ", out);
    quoted(out, provider);
    fputs(" then return -1\n", out);
    fputs(body, out);
    fputs("  if core_text(options_text) \\== 'b' then return -1\n", out);
    fputs(body, out);
    fputs("  if core_text(result_type) \\== core_text(", out);
    quoted(out, type);
    fputs(") then return -1\n", out);
    fputs(body, out);
    fputs("  if core_text(arguments) \\== core_text(", out);
    quoted(out, args);
    fputs(") then return -1\n", out);
    fputs(body, out);
    fputs("  return 1\n", out);
    fputs(body, out);
    fputs("end\n", out);
}

static void emit_core_decl_row(FILE *out, const char *body,
                               const char *provider, const char *symbol,
                               const char *kind_str, const char *owner,
                               const char *type, const char *args) {
    fputs(body, out);
    fputs("if symbol == ", out);
    quoted(out, symbol);
    fputs(" then do\n", out);
    fputs(body, out);
    fputs("  if provider \\== ", out);
    quoted(out, provider);
    fputs(" then return out\n", out);
    fputs(body, out);
    fputs("  out[1] = ", out);
    quoted(out, provider);
    fputs("; out[2] = ", out);
    quoted(out, symbol);
    fputs("; out[3] = ", out);
    quoted(out, kind_str);
    fputs("; out[4] = ", out);
    quoted(out, owner);
    fputc('\n', out);
    fputs(body, out);
    fputs("  out[5] = ", out);
    quoted(out, type);
    fputs("; out[6] = ", out);
    quoted(out, args);
    fputs("; out[7] = 'b'; out[8] = '0'\n", out);
    fputs(body, out);
    fputs("  return out\n", out);
    fputs(body, out);
    fputs("end\n", out);
}

static void emit_core_declarations(FILE *out, int as_methods) {
    const char *hdr = as_methods ? "  " : "";
    const char *body = as_methods ? "    " : "  ";
    const char *kind = as_methods ? "method" : "procedure";
    const char *sep = as_methods ? "" : "\n";
    size_t i;
    /* Match rx_sig_provider_text_equal. Only whitespace around punctuation,
     * runs of whitespace and the unbounded array shorthand are trivia. */
    fprintf(out,
            "%score_text: %s = .string\n"
            "%sarg text = .string\n"
            "%sraw = text as .binary; buf = .binary; previous = .int; c = .int\n"
            "%sn = <blen>(raw); len = 2*n; used = 0; pending = 0; punct = 0; i = .int; next_punct = .int\n"
            "%sassembler bresize buf,len\n"
            "%sdo i = 0 to n-1\n"
            "%s  c = <at..u8>(i) raw\n"
            "%s  if c = 32 | (c >= 9 & c <= 13) then do; pending = 1; iterate; end\n"
            "%s  next_punct = c = 61 | c = 44 | c = 91 | c = 93 | c = 42\n"
            "%s  if pending & used > 0 & \\punct & \\next_punct then do\n"
            "%s    <at..u8>(used) buf = 32; used = used + 1\n"
            "%s  end\n"
            "%s  if previous = 91 & c = 93 then do; <at..u8>(used) buf = 42; used = used+1; end\n"
            "%s  <at..u8>(used) buf = c; used = used+1\n"
            "%s  previous = c; pending = 0; punct = next_punct\n"
            "%send\n"
            "%sassembler bresize buf,used\n"
            "%sreturn buf as .string\n%s"
            "%s/** 1 mandatory, 0 external, -1 conflicting mandatory claim. */\n"
            "%score_binding: %s = .int\n"
            "%sarg provider = .string, symbol = .string, options_text = .string, result_type = .string, arguments = .string\n",
            hdr, kind, body, body, body, body, body, body, body, body,
            body, body, body, body, body, body, body, body, body, sep,
            hdr, hdr, kind, body);
    for (i = 0; i < rxvm_parse_cursor_binding_count; ++i) {
        const rxvm_parse_binding *row = &rxvm_parse_cursor_bindings[i];
        if (row->kind == RXVM_PARSE_BIND_FUNCTION)
            emit_core_binding_row(out, body, rxvm_parse_cursor_provider_id, row->symbol, row->type, row->args);
    }
    for (i = 0; i < rxvm_invoke_binding_count; ++i) {
        const rxvm_invoke_binding *row = &rxvm_invoke_bindings[i];
        if (row->kind == RXVM_INVOKE_BIND_FUNCTION)
            emit_core_binding_row(out, body, rxvm_invoke_provider_id, row->symbol, row->type, row->args);
    }
    for (i = 0; i < rxvm_roots_binding_count; ++i) {
        const rxvm_core_func_binding *row = &rxvm_roots_bindings[i];
        emit_core_binding_row(out, body, row->provider_id, row->symbol, row->type, row->args);
    }
    fputs(body, out);
    fputs("if provider == ", out);
    quoted(out, rxvm_parse_cursor_provider_id);
    fputs(" | provider == ", out);
    quoted(out, rxvm_invoke_provider_id);
    fputs(" | provider == ", out);
    quoted(out, rxvm_roots_provider_id);
    fputs(" | provider == ", out);
    quoted(out, rxvm_checkpoint_provider_id);
    fprintf(out, " then return -1\n%sreturn 0\n%s", body, sep);
    fprintf(out,
            "%s/** Mandatory VM-core callable declaration projection, or empty on miss. */\n"
            "%score_declaration: %s = .string[]\n"
            "%sarg provider = .string, symbol = .string\n"
            "%sout = .string[]\n",
            hdr, hdr, kind, body, body);
    for (i = 0; i < rxvm_parse_cursor_binding_count; ++i) {
        const rxvm_parse_binding *row = &rxvm_parse_cursor_bindings[i];
        const char *kind_str = "0", *owner = "";
        if (row->kind != RXVM_PARSE_BIND_FUNCTION) continue;
        if (i > 0 && rxvm_parse_cursor_bindings[i - 1].kind == RXVM_PARSE_BIND_MEMBER) {
            owner = rxvm_parse_cursor_bindings[i - 1].symbol;
            kind_str = strcmp(rxvm_parse_cursor_bindings[i - 1].member_kind, "factory") == 0 ? "2" : "1";
        }
        emit_core_decl_row(out, body, rxvm_parse_cursor_provider_id, row->symbol, kind_str, owner, row->type, row->args);
    }
    for (i = 0; i < rxvm_invoke_binding_count; ++i) {
        const rxvm_invoke_binding *row = &rxvm_invoke_bindings[i];
        const char *kind_str = "0", *owner = "";
        if (row->kind != RXVM_INVOKE_BIND_FUNCTION) continue;
        if (i > 0 && rxvm_invoke_bindings[i - 1].kind == RXVM_INVOKE_BIND_MEMBER) {
            owner = rxvm_invoke_bindings[i - 1].symbol;
            kind_str = strcmp(rxvm_invoke_bindings[i - 1].member_kind, "factory") == 0 ? "2" : "1";
        }
        emit_core_decl_row(out, body, rxvm_invoke_provider_id, row->symbol, kind_str, owner, row->type, row->args);
    }
    for (i = 0; i < rxvm_roots_binding_count; ++i) {
        const rxvm_core_func_binding *row = &rxvm_roots_bindings[i];
        emit_core_decl_row(out, body, row->provider_id, row->symbol, "0", "", row->type, row->args);
    }
    fprintf(out, "%sreturn out\n", body);
}

static void core_methods(FILE *out) {
    emit_core_declarations(out, 1);
}

/* The native table is declarative input, not an optimizer service. Resolve
 * its finite patterns against the same opcode/format authority at build time. */
static int local_pattern_opcode(const instruction_pattern *pattern) {
    int opcode;
    size_t operand;
    size_t count;
    if (pattern->inst_type != OP_CODE) return -1;
    count = pattern_operand_count(pattern);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        const OpInfo *op = &op_table[opcode];
        size_t i = 0;
        if (rxop_format_operand_count(op->format) != count) continue;
        while (pattern->instruction[i] && op->mnemonic[i] &&
               op->mnemonic[i] != '_' &&
               toupper((unsigned char)pattern->instruction[i]) ==
                       toupper((unsigned char)op->mnemonic[i])) ++i;
        if (pattern->instruction[i] ||
            (op->mnemonic[i] && op->mnemonic[i] != '_')) continue;
        for (operand = 0; operand < count; ++operand) {
            operand_pattern field = pattern_operand(pattern, operand);
            OperandType wanted;
            switch (field.type) {
                case 'r': case 'R': case 'G': case 'A': wanted = OP_REG; break;
                case 'i': wanted = OP_INT; break;
                case 'l': case 'b': wanted = OP_ID; break;
                default: return -1;
            }
            if (rxop_format_operand_type(op->format, operand) != wanted) break;
        }
        if (operand == count) return opcode;
    }
    return -1;
}

static int local_patterns_valid(void) {
    size_t step;
    for (step = 0; step < sizeof(rules) / sizeof(rules[0]); ++step) {
        const instruction_pattern *patterns[3] = {
                &rules[step].in, &rules[step].out, &rules[step].out2};
        size_t i;
        if (rules[step].flag == END_OF_RULE) continue;
        for (i = 0; i < 3; ++i) {
            if (pattern_operand_count(patterns[i]) > 9) return 0;
            if (patterns[i]->inst_type == OP_CODE &&
                local_pattern_opcode(patterns[i]) < 0) return 0;
        }
    }
    return 1;
}

typedef struct { int code; const char *name; const char *response; } EntrySignal;
typedef struct { unsigned int bit; int value; } EntryNumeric;
#define ENTRY_SIGNAL(name, response) { RXSIGNAL_##name, #name, #response },
#define ENTRY_NUMERIC(member, domain, default_value) { RXOP_CONTEXT_##domain, default_value },
static const EntrySignal entry_signals[] = { RXVM_PROGRAM_DEFAULT_SIGNALS(ENTRY_SIGNAL) };
static const EntryNumeric entry_numeric[] = { RXVM_PROGRAM_DEFAULT_NUMERIC(ENTRY_NUMERIC) };
#undef ENTRY_NUMERIC
#undef ENTRY_SIGNAL

/* A missing/duplicate code or unknown response cannot become a known default
 * through catalog generation. Validate before opening publication scratch. */
static int program_defaults_valid(void) {
    size_t i;
    unsigned int numeric_bits = 0u;
    if (sizeof(entry_signals) / sizeof(entry_signals[0]) != RXSIGNAL_MAX - 1u ||
        sizeof(entry_numeric) / sizeof(entry_numeric[0]) != 5u) return 0;
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i) {
        const EntrySignal *row = &entry_signals[i];
        if (row->code != (int)i + 1 || !row->name[0] ||
            (strcmp(row->response, "IGNORE") && strcmp(row->response, "HALT") &&
             strcmp(row->response, "SILENT_HALT"))) return 0;
    }
    for (i = 0u; i < sizeof(entry_numeric) / sizeof(entry_numeric[0]); ++i) {
        unsigned int bit = entry_numeric[i].bit;
        if (!bit || (bit & (bit - 1u)) || (bit & ~(unsigned int)RXOP_CONTEXT_ALL_NUMERIC) ||
            (bit & numeric_bits) || entry_numeric[i].value < 0) return 0;
        numeric_bits |= bit;
    }
    return numeric_bits == RXOP_CONTEXT_ALL_NUMERIC;
}

static void program_default_queries(FILE *out) {
    size_t i;
    fputs("  /* VM root defaults are data, not an inherited-policy proof. */\n"
          "  programdefaultcontract: method = .string\n    return ", out);
    quoted(out, RXVM_PROGRAM_DEFAULT_CONTRACT);
    fputs("\n  programdefaultsignals: method = .string\n    return '", out);
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i)
        fprintf(out, "%s%s", i ? " " : "", entry_signals[i].name);
    fputs("'\n  programdefaultresponse: method = .string\n    arg name = .string\n", out);
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i) {
        fputs("    if name == ", out); quoted(out, entry_signals[i].name);
        fputs(" then return ", out); quoted(out, entry_signals[i].response); fputc('\n', out);
    }
    fputs("    return 'unknown'\n"
          "  programdefaultnumeric: method = .int\n    arg contextBit = .int\n", out);
    for (i = 0u; i < sizeof(entry_numeric) / sizeof(entry_numeric[0]); ++i)
        fprintf(out, "    if contextBit = %u then return %d\n", entry_numeric[i].bit, entry_numeric[i].value);
    fputs("    return -1\n", out);
}

static void signature(FILE *out, const RxOpEffects *effect, size_t count,
                      int which) {
    size_t i;
    if (!count) { fputc('-', out); return; }
    for (i = 0; i < count; ++i) {
        int bit = which == 0 ? rxop_effect_reads_operand(effect, i) :
                  which == 1 ? rxop_effect_writes_operand(effect, i) :
                  which == 2 ? rxop_effect_kills_operand(effect, i) :
                               rxop_effect_branch_target_operand(effect, i);
        fputc(bit ? '1' : '0', out);
    }
}

static void components(FILE *out, int opcode, size_t count, int which) {
    size_t i;
    if (!count) { fputc('-', out); return; }
    for (i = 0; i < count; ++i) {
        if (i) fputc(',', out);
        fprintf(out, "%u", which == 0 ? rxop_component_reads(opcode, i) :
                           which == 1 ? rxop_component_writes(opcode, i) :
                                        rxop_component_clears(opcode, i));
    }
}

static void target_operands(FILE *out, int opcode, size_t count, int which) {
    size_t i;
    if (!count) { fputc('-', out); return; }
    for (i = 0; i < count; ++i) {
        unsigned long value;
        if (i) fputc(',', out);
        switch (which) {
            case 0: value = (unsigned long)rxop_operand_relocation(opcode, i); break;
            case 1: value = rxop_component_may_reads(opcode, i); break;
            case 2: value = rxop_component_may_writes(opcode, i); break;
            case 3: value = rxop_flag_may_reads(opcode, i); break;
            case 4: value = rxop_flag_may_writes(opcode, i); break;
            case 5: value = rxop_definition_components(opcode, i); break;
            case 6: value = rxop_observed_components(opcode, i); break;
            case 7: value = rxop_observed_flags(opcode, i); break;
            case 8: value = (unsigned long)rxop_observation_is_known(opcode, i); break;
            case 9: value = rxop_callback_inputs(opcode, i); break;
            case 10: value = rxop_callback_outputs(opcode, i); break;
            case 12: value = (unsigned long)rxop_value_writer(opcode, i); break;
            default: value = (unsigned long)rxop_callback_capacity(opcode, i); break;
        }
        fprintf(out, "%lu", value);
    }
}

static const char *nonempty(const char *value) {
    return value && *value ? value : "-";
}

typedef struct { char key[256]; int opcode; } Lookup;
typedef struct { const char *name; int field; int numeric; } Query;
typedef struct { RxOpAbiContract contract; uint32_t start; uint32_t size; } AbiTable;
#define ABI_TABLE_LIMIT 64u
enum { CATALOG_FIELDS = 139 };

static size_t abi_table(AbiTable *tables, size_t *count, RxOpAbiContract contract) {
    size_t i;
    for (i = 0u; i < *count; ++i)
        if (tables[i].contract.state == contract.state &&
            tables[i].contract.steps == contract.steps &&
            tables[i].contract.count == contract.count) return i;
    if (*count >= ABI_TABLE_LIMIT) return ABI_TABLE_LIMIT;
    i = (*count)++; tables[i].contract = contract;
    return i;
}

static const Query queries[] = {
    {"mnemonic", 1, 0}, {"signature", 2, 0}, {"flow", 3, 1},
    {"classification", 4, 1}, {"implicit", 5, 1}, {"semantics", 6, 1},
    {"barrier", 7, 1}, {"sourcevisible", 8, 1},
    {"signalstate", 15, 1}, {"signalphase", 16, 1},
    {"signalsource", 17, 1}, {"signalsourceoperand", 18, 1},
    {"signalnames", 19, 0}, {"failurecomponents", 21, 1},
    {"failurecontext", 22, 1}, {"signaldependencies", 23, 1},
    {"continuations", 24, 1}, {"signalproperties", 25, 1},
    {"policyeffect", 26, 1}, {"policysource", 27, 1},
    {"policysourceoperand", 28, 1}, {"policyname", 29, 0},
    {"samecopyisnoop", 32, 1}, {"derivation", 33, 1},
    {"derivationsource", 34, 1}, {"derivationcomponent", 35, 1},
    {"contextreads", 36, 1}, {"contextwrites", 37, 1},
    {"normalsuccessors", 38, 1}, {"normalfallthrough", 39, 1},
    {"clonecategory", 40, 1}, {"binding", 41, 1},
    {"activation", 43, 1},
    {"callkind", 44, 1}, {"calltarget", 45, 1}, {"callresult", 46, 1},
    {"callcount", 47, 1}, {"callwindow", 48, 1}, {"callactuals", 49, 0},
    {"callprefix", 50, 0}, {"callcapture", 51, 1}, {"callatomic", 52, 1},
    {"bindingrecipe", 53, 0}, {"returnkind", 54, 1}, {"returnsource", 55, 1},
    {"contextreadmask", 56, 1}, {"contextwritemask", 57, 1},
    {"observations", 58, 1}, {"implicitrecipe", 64, 0},
    {"bindingcomplete", 65, 1}, {"callbytecode", 66, 1},
    {"transportsource", 68, 1}, {"transportcomponents", 69, 1},
    {"literaloperand", 70, 1}, {"literalcomponents", 71, 1},
    {"scopecontinuation", 72, 1}, {"observedflagmaskoperand", 75, 1},
    {"recipeoperand", 77, 1}, {"explicitvariant", 78, 1},
    {"returninvalidcomponents", 79, 1}, {"returninvalidflags", 80, 1},
    {"callinvokes", 81, 1}, {"calltargetcomponents", 82, 1},
    {"selectionkind", 83, 1}, {"selectionresult", 84, 1},
    {"selectiondescriptor", 85, 1}, {"selectionreceiver", 86, 1},
    {"selectioncount", 87, 1}, {"selectionwindow", 88, 1},
    {"opaqueeffects", 89, 1}, {"residualobservable", 90, 1},
    {"selectionwindowcomponents", 92, 1}, {"selectioncallbacks", 93, 1},
    {"hostcallbacks", 94, 1}, {"abicallbacks", 98, 1},
    {"departurecallbacks", 99, 1}, {"intrinsicfootprint", 101, 1}, {"callbackobligations", 103, 1},
    {"contextsynccallbacks", 104, 1}, {"callcausestate", 105, 0},
    {"callbacknormalpreservesframe", 107, 1}, {"callbackpostwriteoperand", 108, 1},
    {"callbackpreservessignalpolicy", 109, 1},
    {"callframestate", 110, 0}, {"callframefreshmode", 111, 0},
    {"callframeclearrole", 112, 0}, {"callframeclearextent", 113, 0},
    {"callframeclearwhen", 114, 0}, {"callframelocalmode", 115, 0},
    {"callframecountrole", 116, 0}, {"callbackvaluesurface", 117, 0},
    {"callframecontrolstate", 118, 0}, {"framecontrolstate", 120, 0},
    {"framecontrolmask", 121, 1}, {"integerbranchrelation", 122, 1},
    {"integerbranchleft", 123, 1}, {"integerbranchright", 124, 1},
    {"flagrule", 125, 0}, {"flagtarget", 126, 1}, {"flagsource", 127, 1},
    {"flagliteral", 128, 1}, {"flagmaskoperand", 129, 1}, {"flagmaskfixed", 130, 1},
    {"executioncontinuations", 131, 1},
    {"executionstate", 132, 1}, {"executionphase", 133, 1},
    {"attributekind", 134, 1}, {"attributeobject", 135, 1},
    {"attributeindex", 136, 1}, {"attributevalue", 137, 1},
    {"attributecomponent", 138, 1}, {"attributeflags", 139, 1}
};

static int compare_lookup(const void *a, const void *b) {
    return strcmp(((const Lookup *)a)->key, ((const Lookup *)b)->key);
}

static void hex_file(FILE *out, FILE *input) {
    int byte;
    rewind(input);
    while ((byte = fgetc(input)) != EOF) fprintf(out, "%02X", (unsigned int)byte);
}

static void hex_u32(FILE *out, uint32_t value) {
    unsigned int i;
    for (i = 0; i < 4; ++i) fprintf(out, "%02X", (value >> (i * 8)) & 255u);
}

static int catalog_position(FILE *stream, uint32_t *position) {
    long offset = ftell(stream);
    if (offset < 0 || (unsigned long)offset > UINT32_MAX) return 0;
    *position = (uint32_t)offset;
    return 1;
}

static void hex_u16(FILE *out, uint16_t value) {
    fprintf(out, "%02X%02X", (unsigned int)value & 255u, (unsigned int)value >> 8);
}

/* Each opcode has CATALOG_FIELDS starts and one row-end sentinel. The
 * difference between adjacent starts includes one ASCII space or newline.
 * Check that invariant and the offset width before publishing the index. */
static int hex_field_index(FILE *out, FILE *rows, const uint32_t *sizes) {
    int opcode;
    if (fseek(rows, 0, SEEK_SET)) return 0;
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        uint32_t position, start = 0, size = sizes[opcode];
        unsigned int column = 0;
        if (size > UINT16_MAX) return 0;
        hex_u16(out, 0);
        for (position = 0; position < size; ++position) {
            int byte = fgetc(rows);
            if (byte == ' ' || byte == '\n') {
                if (position == start || (byte == '\n') != (position + 1 == size) ||
                    ++column > CATALOG_FIELDS) return 0;
                start = position + 1;
                hex_u16(out, (uint16_t)start);
            }
            else if (byte < '!' || byte > '~') return 0;
        }
        if (start != size || column != CATALOG_FIELDS) return 0;
    }
    return 1;
}

static size_t local_rule_count(void) {
    size_t step;
    size_t count = 0;
    for (step = 0; step + 1 < sizeof(rules) / sizeof(rules[0]); ++step)
        if (rules[step].flag == END_OF_RULE) ++count;
    return count;
}

static size_t local_step_count(void) {
    size_t step;
    size_t count = 0;
    for (step = 0; step < sizeof(rules) / sizeof(rules[0]); ++step)
        if (rules[step].flag != END_OF_RULE) ++count;
    return count;
}

static void hex_local_pattern(FILE *out, const instruction_pattern *pattern) {
    size_t operand;
    size_t count = pattern_operand_count(pattern);
    hex_u32(out, (uint32_t)pattern->inst_type);
    hex_u32(out, (uint32_t)local_pattern_opcode(pattern));
    hex_u32(out, (uint32_t)count);
    for (operand = 0; operand < 9; ++operand) {
        operand_pattern field = {0, 0};
        if (operand < count) field = pattern_operand(pattern, operand);
        hex_u32(out, (unsigned char)field.type);
        hex_u32(out, (uint32_t)field.number);
    }
}

/* Private in-memory pattern data: rule ranges followed by 256-byte steps.
 * Existing catalogue/image formats are unchanged. Both matchers consume the
 * one declarative rule owner, with independent native and B algorithms. */
static void hex_local_program(FILE *out) {
    size_t step;
    size_t first = 0;
    size_t count = 0;
    hex_u32(out, (uint32_t)local_rule_count());
    hex_u32(out, (uint32_t)local_step_count());
    for (step = 0; step + 1 < sizeof(rules) / sizeof(rules[0]); ++step) {
        if (rules[step].flag == END_OF_RULE) {
            hex_u32(out, (uint32_t)first);
            hex_u32(out, (uint32_t)count);
            first += count;
            count = 0;
        }
        else ++count;
    }
    for (step = 0; step < sizeof(rules) / sizeof(rules[0]); ++step) {
        if (rules[step].flag == END_OF_RULE) continue;
        hex_u32(out, (uint32_t)rules[step].flag);
        hex_local_pattern(out, &rules[step].in);
        hex_local_pattern(out, &rules[step].out);
        hex_local_pattern(out, &rules[step].out2);
    }
}

static void hex_branch_fusions(FILE *out) {
    int opcode;
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        int branch;
        for (branch = 0; branch < 2; ++branch) {
            RxOpCompareBranchFusion fusion;
            int found = rxop_compare_branch_fusion(
                    opcode, branch ? OP_BRF_ID_REG : OP_BRT_ID_REG, &fusion);
            hex_u32(out, found ? (uint32_t)fusion.fused_opcode : UINT32_MAX);
            hex_u32(out, found ? (uint32_t)fusion.left_source_operand + 1u : 0u);
            hex_u32(out, found ? (uint32_t)fusion.right_source_operand + 1u : 0u);
        }
    }
}

enum {
    OPFACTS_N_OPS            = OP_MAX_INSTRUCTIONS,
    OPFACTS_N_ALIGN8         = (OP_MAX_INSTRUCTIONS + 7) & ~7,
    OPFACTS_OFF_SCALARS      = 0,
    OPFACTS_OFF_FLAG_BANDS   = 192,
    OPFACTS_OFF_CAP_OPFACTS  = 248,
    OPFACTS_OFF_FLAG_FX      = OPFACTS_OFF_CAP_OPFACTS + OPFACTS_N_OPS * 20 * 8,
    OPFACTS_OFF_CAP_COMP_FX  = OPFACTS_OFF_FLAG_FX + OPFACTS_N_OPS * 2 * 8,
    OPFACTS_OFF_IMM_VAR      = OPFACTS_OFF_CAP_COMP_FX + OPFACTS_N_OPS * 6 * 8,
    OPFACTS_OFF_CMP_BR       = OPFACTS_OFF_IMM_VAR + OPFACTS_N_OPS * 12 * 8,
    OPFACTS_OFF_ID_RULE      = OPFACTS_OFF_CMP_BR + OPFACTS_N_OPS * 6 * 8,
    OPFACTS_OFF_SAME_NOOP    = OPFACTS_OFF_ID_RULE + OPFACTS_N_OPS * 8,
    OPFACTS_OFF_DEF_COMP1    = OPFACTS_OFF_SAME_NOOP + OPFACTS_N_OPS * 8,
    OPFACTS_OFF_DERIV_MASK   = OPFACTS_OFF_DEF_COMP1 + OPFACTS_N_OPS * 8,
    OPFACTS_OFF_WIN_OP       = OPFACTS_OFF_DERIV_MASK + OPFACTS_N_OPS * 8,
    OPFACTS_OFF_TABLE_OP     = OPFACTS_OFF_WIN_OP + OPFACTS_N_ALIGN8,
    OPFACTS_OFF_RET_STORE    = OPFACTS_OFF_TABLE_OP + OPFACTS_N_ALIGN8,
    OPFACTS_OFF_FORGE_UNBOX  = OPFACTS_OFF_RET_STORE + OPFACTS_N_ALIGN8,
    OPFACTS_OFF_OBS_FLAGS    = OPFACTS_OFF_FORGE_UNBOX + OPFACTS_N_ALIGN8,
    OPFACTS_TOTAL_BYTES      = OPFACTS_OFF_OBS_FLAGS + OPFACTS_N_ALIGN8
};

static int find_sorted_opcode(const Lookup *lookup, size_t lookup_count,
                              const char *mnemonic, const char *sig) {
    Lookup target;
    const Lookup *found;
    size_t i;
    memset(&target, 0, sizeof(target));
    for (i = 0; mnemonic[i] && i + 2 < sizeof(target.key); ++i)
        target.key[i] = (char)tolower((unsigned char)mnemonic[i]);
    target.key[i++] = '|';
    snprintf(target.key + i, sizeof(target.key) - i, "%s", sig);
    found = (const Lookup *)bsearch(&target, lookup, lookup_count,
                                    sizeof(*lookup), compare_lookup);
    return found ? found->opcode : -1;
}

static unsigned char forge_unboxed_mask(const char *name, const char *sig_s) {
    if (!strcmp(name, "null") || !strcmp(name, "icopy") || !strcmp(name, "fcopy") ||
        !strcmp(name, "btoi") || !strcmp(name, "itob") || !strcmp(name, "jumpi"))
        return 15u;
    if (!strcmp(name, "load") && (!strcmp(sig_s, "RI") || !strcmp(sig_s, "RF")))
        return 15u;
    if (!strcmp(sig_s, "RR")) {
        if (!strcmp(name, "itof") || !strcmp(name, "btof") ||
            !strcmp(name, "ftoi") || !strcmp(name, "ftob"))
            return 15u;
        if (!strcmp(name, "itos") || !strcmp(name, "ftos") ||
            !strcmp(name, "btos") || !strcmp(name, "itod") ||
            !strcmp(name, "ftod") || !strcmp(name, "btod"))
            return 2u;
        if (!strcmp(name, "stoi") || !strcmp(name, "stof") ||
            !strcmp(name, "stob") || !strcmp(name, "dtoi") ||
            !strcmp(name, "dtof") || !strcmp(name, "dtob"))
            return 1u;
    }
    if (!strcmp(name, "iadd") || !strcmp(name, "isub") || !strcmp(name, "imult") ||
        !strcmp(name, "iaddw") || !strcmp(name, "isubw") || !strcmp(name, "imulw") ||
        !strcmp(name, "idiv") || !strcmp(name, "imod") || !strcmp(name, "inc") ||
        !strcmp(name, "dec") || !strcmp(name, "inc0") || !strcmp(name, "inc1") ||
        !strcmp(name, "inc2") || !strcmp(name, "dec0") || !strcmp(name, "dec1") ||
        !strcmp(name, "dec2"))
        return 15u;
    if (!strcmp(name, "ieq") || !strcmp(name, "ine") || !strcmp(name, "igt") ||
        !strcmp(name, "igte") || !strcmp(name, "ilt") || !strcmp(name, "ilte"))
        return 15u;
    if (!strcmp(name, "iand") || !strcmp(name, "ior") || !strcmp(name, "ixor") ||
        !strcmp(name, "ishl") || !strcmp(name, "ishr") || !strcmp(name, "iushr") ||
        !strcmp(name, "isext") || !strcmp(name, "inot") ||
        !strcmp(name, "and") || !strcmp(name, "or") || !strcmp(name, "not"))
        return 15u;
    if (!strcmp(name, "brt") || !strcmp(name, "brf") || !strcmp(name, "brtf") ||
        !strcmp(name, "beq") || !strcmp(name, "bne") || !strcmp(name, "bgt") ||
        !strcmp(name, "bge") || !strcmp(name, "blt") || !strcmp(name, "ble") ||
        !strcmp(name, "igtbr") || !strcmp(name, "iltbr") || !strcmp(name, "bctp") ||
        !strcmp(name, "bct") || !strcmp(name, "bcf") || !strcmp(name, "ichkrng"))
        return 15u;
    if (!strcmp(name, "fadd") || !strcmp(name, "fsub") || !strcmp(name, "fmult") ||
        !strcmp(name, "fdiv") || !strcmp(name, "fpow") || !strcmp(name, "feq") ||
        !strcmp(name, "fne") || !strcmp(name, "fgt") || !strcmp(name, "fgte") ||
        !strcmp(name, "flt") || !strcmp(name, "flte") || !strcmp(name, "fgtbr") ||
        !strcmp(name, "fltbr"))
        return 15u;
    if (!strcmp(name, "setnumdgts") || !strcmp(name, "setnumfuz") ||
        !strcmp(name, "setnumfrm") || !strcmp(name, "setnumcas") ||
        !strcmp(name, "setnumstd") || !strcmp(name, "getnumdgts") ||
        !strcmp(name, "getnumfuz") || !strcmp(name, "getnumfrm") ||
        !strcmp(name, "getnumcas") || !strcmp(name, "getnumstd"))
        return 15u;
    if (!strcmp(name, "ret") && !strcmp(sig_s, "R"))
        return 15u;
    if (!strcmp(name, "call") && !strcmp(sig_s, "RP"))
        return 1u;
    if (!strcmp(name, "call") && !strcmp(sig_s, "RPR"))
        return 5u;
    if (!strcmp(name, "call1") || !strcmp(name, "call2") ||
        !strcmp(name, "call3") || !strcmp(name, "call4"))
        return 1u;
    if (!strcmp(name, "attrlink") && !strcmp(sig_s, "RRR"))
        return 4u;
    if ((!strcmp(name, "setattrs") || !strcmp(name, "minattrs")) &&
        !strncmp(sig_s, "RR", 2))
        return 2u;
    if (!strcmp(name, "attrseti") || !strcmp(name, "attrsetf"))
        return 6u;
    if (!strcmp(name, "attrgeti") || !strcmp(name, "attrgetf"))
        return 3u;
    if (!strcmp(name, "getattrs") || !strcmp(name, "isinit") ||
        !strcmp(name, "refvalid") || !strcmp(name, "strlen") ||
        !strcmp(name, "blen") || !strcmp(name, "istype") ||
        !strcmp(name, "stemsize") || !strcmp(name, "refsame") ||
        !strcmp(name, "getflags"))
        return 1u;
    if (!strcmp(name, "seq") || !strcmp(name, "rseq") || !strcmp(name, "sne") ||
        !strcmp(name, "sgt") || !strcmp(name, "sgte") || !strcmp(name, "slt") ||
        !strcmp(name, "slte") || !strcmp(name, "req") || !strcmp(name, "rrseq") ||
        !strcmp(name, "rne") || !strcmp(name, "rgt") || !strcmp(name, "rgte") ||
        !strcmp(name, "rlt") || !strcmp(name, "rlte") || !strcmp(name, "deq") ||
        !strcmp(name, "dne") || !strcmp(name, "dgt") || !strcmp(name, "dgte") ||
        !strcmp(name, "dlt") || !strcmp(name, "dlte"))
        return 1u;
    if (!strcmp(name, "bgetu8") || !strcmp(name, "bgeti8") ||
        !strcmp(name, "bgetu16") || !strcmp(name, "bgeti16") ||
        !strcmp(name, "bgetu32") || !strcmp(name, "bgeti32") ||
        !strcmp(name, "bgeti64") || !strcmp(name, "pgeti") ||
        !strcmp(name, "fndblnk") || !strcmp(name, "fndnblnk") ||
        !strcmp(name, "getbyte") || !strcmp(name, "bgetf32") ||
        !strcmp(name, "bgetf64") || !strcmp(name, "pgetf"))
        return 5u;
    if (!strcmp(name, "bsetu8") || !strcmp(name, "bseti8") ||
        !strcmp(name, "bsetu16") || !strcmp(name, "bseti16") ||
        !strcmp(name, "bsetu32") || !strcmp(name, "bseti32") ||
        !strcmp(name, "bseti64") || !strcmp(name, "pseti") ||
        !strcmp(name, "bsetf32") || !strcmp(name, "bsetf64") ||
        !strcmp(name, "psetf"))
        return 6u;
    return 0u;
}

static void put_blob_i64(unsigned char *blob, size_t byte_off, int64_t val) {
    uint64_t bits = (uint64_t)val;
    unsigned int k;
    for (k = 0; k < 8u; ++k)
        blob[byte_off + k] = (unsigned char)((bits >> (k * 8u)) & 255u);
}

static int hex_opfacts_blob(FILE *out, const Lookup *lookup, size_t lookup_count) {
    unsigned char *blob;
    int64_t dig = 0;
    int op_inc_reg, op_dec_reg, attrlink_imm = -1, attrlink_reg = -1;
    int imp_inc[3] = {-1, -1, -1}, imp_dec[3] = {-1, -1, -1};
    int op;
    size_t i;

    if (OP_MAX_INSTRUCTIONS <= 0) return 0;
    blob = (unsigned char *)calloc(OPFACTS_TOTAL_BYTES, 1u);
    if (!blob) return 0;

    for (i = 0; i < 8u && LL_RXAS_CATALOG_FINGERPRINT[i]; ++i) {
        unsigned char ch = (unsigned char)LL_RXAS_CATALOG_FINGERPRINT[i];
        int64_t nib = 0;
        if (ch >= '0' && ch <= '9') nib = (int64_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') nib = (int64_t)(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') nib = (int64_t)(ch - 'A' + 10);
        dig = (dig << 4) | nib;
    }

    op_inc_reg = find_sorted_opcode(lookup, lookup_count, "inc", "R");
    op_dec_reg = find_sorted_opcode(lookup, lookup_count, "dec", "R");

    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 0 * 8, (int64_t)rxop_flag_mask_named("compiler-abi"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 1 * 8, (int64_t)rxop_flag_mask_named("language"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 2 * 8, (int64_t)rxop_flag_mask_named("library"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 3 * 8, (int64_t)rxop_flag_mask_named("user"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 4 * 8, (int64_t)rxop_flag_mask_named("private"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 5 * 8, (int64_t)rxop_flag_mask_named("public-writable"));
    put_blob_i64(blob, OPFACTS_OFF_FLAG_BANDS + 6 * 8, (int64_t)rxop_flag_mask_named("public-test"));

    for (i = 0; i < (size_t)OP_MAX_INSTRUCTIONS * 12u; ++i)
        put_blob_i64(blob, OPFACTS_OFF_IMM_VAR + i * 8u, -1);

    /* First pass: compute capsule opfacts, flag_fx, comp_fx, table_op, and splice basics. */
    for (op = 0; op < OP_MAX_INSTRUCTIONS; ++op) {
        const OpInfo *info = &op_table[op];
        RxOpEffects effect = rxop_effects(op);
        RxOpFlagContract flag = rxop_flag_contract(op);
        RxOpSignalContract signal = rxop_signal_contract(op);
        RxOpSignalContract execution = rxop_execution_signal_contract(op);
        RxOpCallContract call = rxop_call_contract(op);
        RxOpSelectionContract selection = rxop_selection_contract(op);
        RxOpAttributeContract attribute = rxop_attribute_contract(op);
        RxOpIntegerBranch integer_branch = rxop_integer_branch(op);
        const char *sig_s = info->format ? info->format : "";
        size_t ar = strlen(sig_s), j0;
        char name[128];
        int64_t spack = 0, bmask = 0, rmask = 0, wmask = 0, kmask = 0, rcpack = 0;
        int64_t wcomp1 = 0, attrpack, ibrpack, maysig, sem_v, kill_m = 0, eff_m = 0;
        int64_t fixed, rmask_sp, eff_m_sp, second;
        int nsucc, exp_v, imp, branch;
        unsigned int ordinal, obs_fl = 0u;

        for (j0 = 0; info->mnemonic[j0] && info->mnemonic[j0] != '_' && j0 + 1 < sizeof(name); ++j0)
            name[j0] = (char)tolower((unsigned char)info->mnemonic[j0]);
        name[j0] = 0;

        for (j0 = 0; j0 < ar; ++j0) {
            unsigned char c = (unsigned char)sig_s[j0];
            int64_t otype = 0, rcnib;
            size_t j = j0 + 1u;
            if (c == 'L') otype = 1;
            else if (c == 'R') otype = 2;
            else if (c == 'P') otype = 3;
            else if (c == 'I') otype = 4;
            else if (c == 'F') otype = 5;
            else if (c == 'C') otype = 6;
            else if (c == 'S') otype = 7;
            else if (c == 'D') otype = 8;
            else if (c == 'B') otype = 9;
            if (otype == 7) {
                if ((op == OP_OBJTYPE_REG_STRING || op == OP_CHECKTYPE_REG_STRING ||
                     op == OP_OBJUNINIT_REG_STRING) && j == 2u) otype = 10;
                else if (op == OP_ISTYPE_REG_REG_STRING && j == 3u) otype = 10;
                else if (op == OP_RESOLVEMETHOD_REG_REG_STRING && j == 3u) otype = 11;
                else if (op == OP_RESOLVEFACTORY_REG_STRING_REG && j == 2u) otype = 12;
            }
            spack |= (otype << (j0 * 4u));
            if (rxop_effect_branch_target_operand(&effect, j0))
                bmask |= (1LL << j0);
            if (rxop_effect_reads_operand(&effect, j0)) {
                unsigned int rcomp = rxop_component_reads(op, j0);
                rmask |= (1LL << j0);
                if (rxop_observed_flags(op, j0) != 0u) rcnib = 8;
                else if (rcomp == 1u) rcnib = 1;
                else if (rcomp == 2u) rcnib = 2;
                else if (rcomp == 4u) rcnib = 4;
                else rcnib = 8;
                if (j <= 8u) rcpack |= (rcnib << (j0 * 4u));
            }
            if (rxop_effect_writes_operand(&effect, j0))
                wmask |= (1LL << j0);
            if (rxop_effect_kills_operand(&effect, j0))
                kmask |= (1LL << j0);
        }
        if (ar >= 1u) wcomp1 = (int64_t)(rxop_component_writes(op, 0u) & 1023u);
        kmask |= (wcomp1 << 16);
        attrpack = (int64_t)((attribute.kind & 15u) |
                             ((attribute.object_operand & 15u) << 4) |
                             ((attribute.index_operand & 15u) << 8));
        ibrpack = (int64_t)(((unsigned int)integer_branch.relation & 15u) |
                            ((integer_branch.left_operand & 15u) << 4) |
                            ((integer_branch.right_operand & 15u) << 8));
        maysig = (execution.continuations & 14u) != 0u ? 1 : 0;
        nsucc = rxop_normal_successors(op);
        if (nsucc == -2) spack |= (1LL << 28);

        imp = (int)effect.implicit;
        exp_v = rxop_explicit_variant(op);
        sem_v = (int64_t)effect.semantics;

        {
            size_t base_b = OPFACTS_OFF_CAP_OPFACTS + (size_t)op * 20u * 8u;
            put_blob_i64(blob, base_b +  0 * 8, (int64_t)ar);
            put_blob_i64(blob, base_b +  1 * 8, (int64_t)(int)effect.flow);
            put_blob_i64(blob, base_b +  2 * 8, (int64_t)imp);
            put_blob_i64(blob, base_b +  3 * 8, (int64_t)exp_v);
            put_blob_i64(blob, base_b +  4 * 8, sem_v);
            put_blob_i64(blob, base_b +  5 * 8, (int64_t)rxop_context_read_mask(op));
            put_blob_i64(blob, base_b +  6 * 8, (int64_t)rxop_context_write_mask(op));
            put_blob_i64(blob, base_b +  7 * 8, (int64_t)rxop_observation_mask(op));
            put_blob_i64(blob, base_b +  8 * 8, (int64_t)(int)signal.policy_effect);
            put_blob_i64(blob, base_b +  9 * 8, signal.policy_source_operand == SIZE_MAX ? -1LL : (int64_t)signal.policy_source_operand);
            put_blob_i64(blob, base_b + 10 * 8, (int64_t)rxop_return_kind(op));
            put_blob_i64(blob, base_b + 11 * 8, bmask);
            put_blob_i64(blob, base_b + 12 * 8, rmask);
            put_blob_i64(blob, base_b + 13 * 8, wmask);
            put_blob_i64(blob, base_b + 14 * 8, maysig);
            put_blob_i64(blob, base_b + 15 * 8, spack);
            put_blob_i64(blob, base_b + 16 * 8, rcpack);
            put_blob_i64(blob, base_b + 17 * 8, kmask);
            put_blob_i64(blob, base_b + 18 * 8, attrpack);
            put_blob_i64(blob, base_b + 19 * 8, ibrpack);
        }

        fixed = ar > 0u ? (int64_t)rxop_flag_may_writes(op, 0u) : 0;
        put_blob_i64(blob, OPFACTS_OFF_FLAG_FX + (size_t)(op * 2) * 8u, fixed);
        fixed = 0;
        if (!strcmp(rxop_flag_rule_name(flag.rule), "band-replace") &&
            flag.target_operand == 1u && flag.literal_operand == 2u) {
            fixed = (int64_t)flag.mask;
        }
        put_blob_i64(blob, OPFACTS_OFF_FLAG_FX + (size_t)(op * 2 + 1) * 8u, fixed);

        if (ar > 0u && (sem_v & 2102) == 0 && (rmask & 1) == 0) {
            if ((kmask & 1) != 0) {
                if (op == OP_NULL_REG || op == OP_COPY_REG_REG || op == OP_MOVE_REG_REG ||
                    rxop_component_clears(op, 0u) == RXOP_COMPONENT_ALL)
                    kill_m = 2047;
                else if (wcomp1 == 0 && !rxop_component_write_is_known(op, 0u)) kill_m = 1023;
                else kill_m = (wcomp1 | (int64_t)rxop_component_clears(op, 0u)) & 1023;
            } else if ((wmask & 1) != 0 && wcomp1 != 0) {
                kill_m = (wcomp1 | (int64_t)rxop_component_clears(op, 0u)) & 1023;
            }
        }
        put_blob_i64(blob, OPFACTS_OFF_CAP_COMP_FX + (size_t)(op * 6) * 8u, kill_m);

        if (ar > 0u && (wmask & 1) != 0) {
            if (op == OP_NULL_REG || op == OP_COPY_REG_REG || op == OP_MOVE_REG_REG) eff_m = 2047;
            else if (op == OP_SETFLAGS_REG_REG_INT || op == OP_SETFLAGS_REG_INT) eff_m = 1024;
            else if (op == OP_SAPPEND_REG_REG || op == OP_APPEND_REG_REG) eff_m = 1028;
            else if (wcomp1 != 0) {
                eff_m = wcomp1;
                if ((wcomp1 & 4) != 0) eff_m |= 1024;
            } else if ((rxop_component_clears(op, 0u) & 192u) != 0u) {
                eff_m = 1023;
            } else {
                eff_m = 2047;
            }
        }
        put_blob_i64(blob, OPFACTS_OFF_CAP_COMP_FX + (size_t)(op * 6 + 1) * 8u, eff_m);

        for (j0 = 0; j0 < 4u; ++j0) {
            int64_t rm_m = 0;
            if (j0 < ar && (rmask & (1LL << j0)) != 0) {
                int64_t rc_m = (int64_t)(rxop_component_reads(op, j0) & 1023u);
                int64_t rf_m = 0;
                if ((op == OP_SAPPEND_REG_REG || op == OP_APPEND_REG_REG) && j0 <= 1u) rc_m = 4;
                if (rxop_flag_may_reads(op, j0) != 0u ||
                    rxop_observed_flags(op, j0) != 0u || rc_m == 1023) {
                    rf_m = 1024;
                }
                rm_m = rc_m | rf_m;
                if (rm_m == 0) rm_m = 2047;
            }
            put_blob_i64(blob, OPFACTS_OFF_CAP_COMP_FX + (size_t)(op * 6 + 2 + (int)j0) * 8u, rm_m);
        }

        ordinal = call.window_operand;
        if (ordinal == 0u) ordinal = selection.window_operand;
        if (ordinal > 0u) blob[OPFACTS_OFF_WIN_OP + (size_t)op] = (unsigned char)ordinal;

        blob[OPFACTS_OFF_TABLE_OP + (size_t)op] = (unsigned char)(((spack & (1LL << 28)) != 0 && ar < 8u) ? 1u : 0u);

        if (!strcmp(name, "attrlink")) {
            if (((spack >> 8) & 15) == 2) attrlink_reg = op;
            else attrlink_imm = op;
        }
        second = (spack >> 4) & 15;
        blob[OPFACTS_OFF_RET_STORE + (size_t)op] = (unsigned char)(
            ((!strcmp(name, "copy") && second == 2) ||
             (!strcmp(name, "load") && (second == 4 || second == 5 || second == 7))) ? 1u : 0u);

        rmask_sp = rmask;
        eff_m_sp = eff_m;
        if ((sem_v & 2) != 0 && ar >= 3u) rmask_sp |= 1;

        put_blob_i64(blob, OPFACTS_OFF_ID_RULE + (size_t)op * 8u, (int64_t)rxop_integer_identity(op));
        put_blob_i64(blob, OPFACTS_OFF_SAME_NOOP + (size_t)op * 8u, (int64_t)rxop_same_storage_copy_is_noop(op));
        put_blob_i64(blob, OPFACTS_OFF_DEF_COMP1 + (size_t)op * 8u,
                     ar >= 1u ? (int64_t)rxop_definition_components(op, 0u) : 0);

        for (branch = 0; branch < 2; ++branch) {
            RxOpCompareBranchFusion fusion;
            int found = rxop_compare_branch_fusion(op, branch ? OP_BRF_ID_REG : OP_BRT_ID_REG, &fusion);
            size_t fb = OPFACTS_OFF_CMP_BR + (size_t)(op * 6 + branch * 3) * 8u;
            put_blob_i64(blob, fb + 0 * 8u, found ? (int64_t)fusion.fused_opcode : -1);
            put_blob_i64(blob, fb + 1 * 8u, found ? (int64_t)fusion.left_source_operand + 1 : 0);
            put_blob_i64(blob, fb + 2 * 8u, found ? (int64_t)fusion.right_source_operand + 1 : 0);
        }

        if (exp_v == op_inc_reg && imp >= 3 && imp <= 5) imp_inc[imp - 3] = op;
        if (exp_v == op_dec_reg && imp >= 3 && imp <= 5) imp_dec[imp - 3] = op;

        for (j0 = 0; j0 < ar && j0 < 4u; ++j0) {
            if (rxop_observed_flags(op, j0) != 0u) obs_fl |= (1u << j0);
        }
        blob[OPFACTS_OFF_OBS_FLAGS + (size_t)op] = (unsigned char)obs_fl;
        blob[OPFACTS_OFF_FORGE_UNBOX + (size_t)op] = forge_unboxed_mask(name, sig_s);

        if (ar == 1u && wmask == 1 && rmask_sp == 1 && maysig == 0 &&
            (int)effect.flow == 0 && imp == 0 && sem_v == 0 &&
            rxop_context_write_mask(op) == 0u && rxop_observation_mask(op) == 0u &&
            (int)signal.policy_effect == 0 && (int)rxop_value_derivation(op) != 0) {
            int64_t dm = eff_m_sp | ((int64_t)rxop_component_clears(op, 0u) & 1023);
            if (dm != 0) put_blob_i64(blob, OPFACTS_OFF_DERIV_MASK + (size_t)op * 8u, dm);
        }
    }

    /* Second pass: populate 4-slot _imm_var (k = 0:'I', 1:'F', 2:'S', 3:'B') using complete table_op[]. */
    for (op = 0; op < OP_MAX_INSTRUCTIONS; ++op) {
        const OpInfo *info = &op_table[op];
        RxOpEffects effect = rxop_effects(op);
        RxOpIntegerBranch integer_branch = rxop_integer_branch(op);
        const char *sig_s = info->format ? info->format : "";
        size_t ar = strlen(sig_s), j0;
        char name[128], mod_sig[16];
        int64_t rmask = 0, wmask = 0, sem_v = (int64_t)effect.semantics;
        int is_comm, is_bcomm, rel, rkind;

        if (op == OP_LOAD_REG_REG || op == OP_SAY_REG || ar < 1u || ar > 3u || (sem_v & 64) != 0) continue;
        for (j0 = 0; info->mnemonic[j0] && info->mnemonic[j0] != '_' && j0 + 1 < sizeof(name); ++j0)
            name[j0] = (char)tolower((unsigned char)info->mnemonic[j0]);
        name[j0] = 0;
        for (j0 = 0; j0 < ar; ++j0) {
            if (rxop_effect_reads_operand(&effect, j0)) rmask |= (1LL << j0);
            if (rxop_effect_writes_operand(&effect, j0)) wmask |= (1LL << j0);
        }
        if ((sem_v & 2) != 0 && ar >= 3u) rmask |= 1;

        is_comm = (!strcmp(name, "iadd") || !strcmp(name, "imult") ||
                   !strcmp(name, "iaddw") || !strcmp(name, "imulw") || !strcmp(name, "ieq") ||
                   !strcmp(name, "ine") || !strcmp(name, "iand") || !strcmp(name, "ior") ||
                   !strcmp(name, "ixor") || !strcmp(name, "fadd") || !strcmp(name, "fmult") ||
                   !strcmp(name, "feq") || !strcmp(name, "fne") || !strcmp(name, "seq") ||
                   !strcmp(name, "rseq") || !strcmp(name, "sne"));
        is_bcomm = (!strcmp(name, "bineq") || !strcmp(name, "binne"));
        rel = (int)((unsigned int)integer_branch.relation & 15u);
        rkind = rxop_return_kind(op);

        for (j0 = 0; j0 < ar; ++j0) {
            size_t j = j0 + 1u;
            unsigned int rcomp;
            int cand_op, swap_b;
            size_t slot_base = OPFACTS_OFF_IMM_VAR + (size_t)((op * 3 + (int)j0) * 4) * 8u;

            if (sig_s[j0] != 'R' || (rmask & (1LL << j0)) == 0 ||
                (wmask & (1LL << j0)) != 0 || (j == 1u && (sem_v & 2064) != 0)) {
                continue;
            }
            rcomp = rxop_component_reads(op, j0);

            /* k = 0: INT ('I') */
            memcpy(mod_sig, sig_s, ar + 1u);
            mod_sig[j0] = 'I';
            cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
            swap_b = 0;
            if (cand_op < 0 && ar == 3u && sig_s[1] == 'R' && sig_s[2] == 'R') {
                if (j == 2u && is_comm) {
                    memcpy(mod_sig, sig_s, ar + 1u);
                    mod_sig[2] = 'I';
                    cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
                    swap_b = 1;
                } else if (rel > 0 && sig_s[0] == 'L') {
                    if (j == 2u) {
                        swap_b = 1;
                        if (rel == 2) cand_op = find_sorted_opcode(lookup, lookup_count, "beq", "LRI");
                        else if (rel == 5) cand_op = find_sorted_opcode(lookup, lookup_count, "bne", "LRI");
                        else if (rel == 4) cand_op = find_sorted_opcode(lookup, lookup_count, "blt", "LRI");
                        else if (rel == 6) cand_op = find_sorted_opcode(lookup, lookup_count, "ble", "LRI");
                        else if (rel == 1) cand_op = find_sorted_opcode(lookup, lookup_count, "bgt", "LRI");
                        else if (rel == 3) cand_op = find_sorted_opcode(lookup, lookup_count, "bge", "LRI");
                    } else if (j == 3u) {
                        if (rel == 4) cand_op = find_sorted_opcode(lookup, lookup_count, "bgt", "LRI");
                        else if (rel == 1) cand_op = find_sorted_opcode(lookup, lookup_count, "blt", "LRI");
                    }
                }
            }
            if (cand_op >= 0) {
                if (rcomp == 1u) {
                    put_blob_i64(blob, slot_base + 0 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1));
                } else if (rkind == 2 && rxop_return_kind(cand_op) == 3) {
                    put_blob_i64(blob, slot_base + 0 * 8u, ((int64_t)cand_op << 2) | 1);
                }
            }

            /* k = 1: FLOAT ('F') */
            memcpy(mod_sig, sig_s, ar + 1u);
            mod_sig[j0] = 'F';
            cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
            swap_b = 0;
            if (cand_op < 0 && j == 2u && ar == 3u && sig_s[1] == 'R' && sig_s[2] == 'R' && is_comm) {
                memcpy(mod_sig, sig_s, ar + 1u);
                mod_sig[2] = 'F';
                cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
                swap_b = 1;
            }
            if (cand_op >= 0) {
                if (rcomp == 2u) {
                    put_blob_i64(blob, slot_base + 1 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1));
                } else if (rkind == 2 && rxop_return_kind(cand_op) == 4) {
                    put_blob_i64(blob, slot_base + 1 * 8u, ((int64_t)cand_op << 2) | 1);
                }
            }

            /* k = 2: STRING ('S') */
            memcpy(mod_sig, sig_s, ar + 1u);
            mod_sig[j0] = 'S';
            cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
            swap_b = 0;
            if (cand_op < 0 && j == 2u && ar == 3u && sig_s[1] == 'R' && sig_s[2] == 'R' && is_comm) {
                memcpy(mod_sig, sig_s, ar + 1u);
                mod_sig[2] = 'S';
                cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
                swap_b = 1;
            }
            if (cand_op >= 0) {
                if (rcomp == 4u) {
                    put_blob_i64(blob, slot_base + 2 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1));
                } else if ((rkind == 2 && rxop_return_kind(cand_op) == 5) ||
                           (op >= OP_REQ_REG_REG_REG && op <= OP_RLTE_REG_STRING_REG)) {
                    put_blob_i64(blob, slot_base + 2 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1) | 1);
                }
            }

            /* k = 3: BINARY ('B'), excluding jump-table opcodes. */
            if (!blob[OPFACTS_OFF_TABLE_OP + (size_t)op]) {
                memcpy(mod_sig, sig_s, ar + 1u);
                mod_sig[j0] = 'B';
                cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
                swap_b = 0;
                if (cand_op < 0 && j == 2u && ar == 3u && sig_s[1] == 'R' && sig_s[2] == 'R' && is_bcomm) {
                    memcpy(mod_sig, sig_s, ar + 1u);
                    mod_sig[2] = 'B';
                    cand_op = find_sorted_opcode(lookup, lookup_count, name, mod_sig);
                    swap_b = 1;
                }
                if (cand_op >= 0 && !blob[OPFACTS_OFF_TABLE_OP + (size_t)cand_op]) {
                    if (rcomp == 16u) {
                        put_blob_i64(blob, slot_base + 3 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1));
                    } else {
                        put_blob_i64(blob, slot_base + 3 * 8u, ((int64_t)cand_op << 2) | ((int64_t)swap_b << 1) | 1);
                    }
                }
            }
        }
    }

    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  0 * 8, dig);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  1 * 8, (int64_t)rxop_flag_mask_named("readable"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  2 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "checkinit", "R"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  3 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "isinit", "RR"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  4 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "objtype", "RS"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  5 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "objuninit", "RS"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  6 * 8, (int64_t)op_inc_reg);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  7 * 8, (int64_t)op_dec_reg);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  8 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "parseplan", "RRS"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS +  9 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "fextr", "RRR"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 10 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "dextr", "RRR"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 11 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "linkparent", "RR"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 12 * 8, (int64_t)find_sorted_opcode(lookup, lookup_count, "bctp", "LR"));
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 13 * 8, (int64_t)attrlink_imm);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 14 * 8, (int64_t)attrlink_reg);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 15 * 8, (int64_t)imp_inc[0]);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 16 * 8, (int64_t)imp_inc[1]);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 17 * 8, (int64_t)imp_inc[2]);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 18 * 8, (int64_t)imp_dec[0]);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 19 * 8, (int64_t)imp_dec[1]);
    put_blob_i64(blob, OPFACTS_OFF_SCALARS + 20 * 8, (int64_t)imp_dec[2]);

    for (i = 0; i < OPFACTS_TOTAL_BYTES; ++i)
        fprintf(out, "%02X", (unsigned int)blob[i]);
    free(blob);
    return !ferror(out);
}

static int replace_output(const char *temporary, const char *output) {
#ifdef _WIN32
    if (MoveFileExA(temporary, output, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
    fprintf(stderr, "catalog replacement failed (Windows error %lu)\n", (unsigned long)GetLastError());
    return -1;
#else
    return rename(temporary, output);
#endif
}

static int close_catalog_data(FILE *stream, const char *path) {
    int failed;
    if (!stream) return 0;
    failed = fclose(stream) != 0;
    if (remove(path)) { perror(path); failed = 1; }
    return failed;
}

/* Generate rxfnsl-rxas-free VM core & root-signal declarations (llcoredecl)
 * from the owning native headers via the single shared emit_core_declarations
 * implementation so seed, promoted B/G/C, and llgdynamic share one authority. */
static int generate_core_decl(const char *output) {
    FILE *out = NULL;
    char *temporary = NULL;
    size_t path_size, i;
    int temporary_owned = 0, write_failed = 0, result = 1;

    if (!program_defaults_valid()) {
        fputs("invalid VM default-entry inventory\n", stderr);
        return 1;
    }
    path_size = strlen(output) + sizeof(".tmp");
    temporary = (char *)malloc(path_size);
    if (!temporary) {
        fputs("core-decl output path allocation failed\n", stderr);
        return 1;
    }
    snprintf(temporary, path_size, "%s.tmp", output);
    out = fopen(temporary, "wb");
    if (!out) {
        perror(temporary);
        free(temporary);
        return 1;
    }
    temporary_owned = 1;

    fputs("/* cREXX License (MIT). Generated; native VM core & signal metadata is the owner. */\n"
          "options levelb\n"
          "namespace llcoredecl expose core_binding core_declaration signal_code signal_name signal_default_response signal_off_mnemonic\n"
          "import rxfnsb\n\n", out);
    emit_core_declarations(out, 0);
    fputs("\n"
          "/** Map typed B/G signal name (including SYNTAX -> ERROR) to VM signal code 1..31, or 0. */\n"
          "signal_code: procedure = .int\n"
          "  arg name = .string\n"
          "  u = upper(name)\n"
          "  if u == 'SYNTAX' then return 3\n", out);
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i) {
        fputs("  if u == ", out); quoted(out, entry_signals[i].name);
        fprintf(out, " then return %d\n", entry_signals[i].code);
    }
    fputs("  return 0\n\n"
          "/** Map VM signal code 1..31 to its canonical signal name, or empty string. */\n"
          "signal_name: procedure = .string\n"
          "  arg code = .int\n", out);
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i) {
        fprintf(out, "  if code = %d then return ", entry_signals[i].code);
        quoted(out, entry_signals[i].name);
        fputc('\n', out);
    }
    fputs("  return ''\n\n"
          "/** VM root default response (HALT, IGNORE, or SILENT_HALT) from RXVM_PROGRAM_DEFAULT_SIGNALS. */\n"
          "signal_default_response: procedure = .string\n"
          "  arg name = .string\n"
          "  u = upper(name)\n"
          "  if u == 'SYNTAX' then u = 'ERROR'\n", out);
    for (i = 0u; i < sizeof(entry_signals) / sizeof(entry_signals[0]); ++i) {
        fputs("  if u == ", out); quoted(out, entry_signals[i].name);
        fputs(" then return ", out); quoted(out, entry_signals[i].response);
        fputc('\n', out);
    }
    fputs("  return ''\n\n"
          "/** RXAS policy instruction restoring a signal's VM root response on SIGNAL OFF. */\n"
          "signal_off_mnemonic: procedure = .string\n"
          "  arg name = .string\n"
          "  resp = signal_default_response(name)\n"
          "  if resp == 'HALT' then return 'sighalt'\n"
          "  if resp == 'SILENT_HALT' then return 'sigshalt'\n"
          "  if resp == 'IGNORE' then return 'sigignore'\n"
          "  return ''\n", out);

    write_failed = ferror(out);
    if (fclose(out)) write_failed = 1;
    out = NULL;
    if (write_failed) {
        perror(temporary);
        goto cleanup;
    }
    if (replace_output(temporary, output)) {
        perror(output);
        goto cleanup;
    }
    temporary_owned = 0;
    result = 0;

cleanup:
    if (out && fclose(out)) result = 1;
    if (temporary_owned && remove(temporary)) perror(temporary);
    free(temporary);
    return result;
}

/* Optional storage projection of the existing native-owned textual rows. */
typedef struct { uint32_t column, kind, offset; } TypedField;
#define TYPED_FIELD(column,kind,offset) {column,LL_RXAS_TYPED_##kind,offset},
static const TypedField typed_fields[] = { LL_RXAS_LIVENESS_FIELDS(TYPED_FIELD) };
#undef TYPED_FIELD
static const TypedField *typed_field(unsigned int column) {
    size_t i;
    for (i=0; i<sizeof(typed_fields)/sizeof(*typed_fields); ++i)
        if (typed_fields[i].column==column) return &typed_fields[i];
    return NULL;
}
static void typed_u32(unsigned char *p, uint32_t value) {
    unsigned int i; for (i=0; i<4; ++i) p[i]=(unsigned char)(value>>(i*8));
}
static void typed_i64(unsigned char *p, int64_t value) {
    unsigned int i; uint64_t bits=(uint64_t)value;
    for (i=0; i<8; ++i) p[i]=(unsigned char)(bits>>(i*8));
}
static int typed_integer(const unsigned char *p,size_t n,int64_t *value) {
    char *text,*end; long long number;
    if (!n || n==SIZE_MAX) return 0;
    text=malloc(n+1); if (!text) return 0;
    memcpy(text,p,n); text[n]=0; errno=0;
    number=strtoll(text,&end,10);
    if (errno || end!=text+n || end==text) { free(text); return 0; }
    *value=(int64_t)number; free(text); return 1;
}
typedef struct { unsigned char *p; size_t n, capacity; } TypedPool;
static int typed_push(TypedPool *pool,int64_t value) {
    if (pool->n>LL_RXAS_TYPED_LIMIT-8) return 0;
    if (pool->n+8>pool->capacity) {
        size_t next=pool->capacity?pool->capacity*2:4096;
        unsigned char *p;
        if (next>LL_RXAS_TYPED_LIMIT) next=LL_RXAS_TYPED_LIMIT;
        p=realloc(pool->p,next); if (!p) return 0;
        pool->p=p;pool->capacity=next;
    }
    typed_i64(pool->p+pool->n,value);pool->n+=8;return 1;
}
static int typed_blob(FILE *out,FILE *rows,const uint32_t *starts,const uint32_t *sizes) {
    unsigned char *raw=NULL,*blob=NULL; TypedPool pool={NULL,0,0};
    size_t rawsize,base,poolbase,opcode,i; long length; int result=0;
    if (strlen(LL_RXAS_CATALOG_FINGERPRINT)!=64) goto done;
    for (i=0;i<64;i++) if (!isxdigit((unsigned char)LL_RXAS_CATALOG_FINGERPRINT[i])) goto done;
    if (fseek(rows,0,SEEK_END) || (length=ftell(rows))<0 || (unsigned long)length>UINT32_MAX) goto done;
    rawsize=(size_t)length;
    if ((size_t)OP_MAX_INSTRUCTIONS>(LL_RXAS_TYPED_LIMIT-LL_RXAS_TYPED_ROWS)/LL_RXAS_TYPED_STRIDE) goto done;
    poolbase=LL_RXAS_TYPED_ROWS+(size_t)OP_MAX_INSTRUCTIONS*LL_RXAS_TYPED_STRIDE;
    raw=malloc(rawsize?rawsize:1);blob=calloc(poolbase,1);
    if (!raw || !blob || fseek(rows,0,SEEK_SET) || fread(raw,1,rawsize,rows)!=rawsize) goto done;
    for (opcode=0;opcode<OP_MAX_INSTRUCTIONS;opcode++) {
        size_t cursor=starts[opcode],end=cursor+sizes[opcode]; unsigned int column=0;
        if (cursor>rawsize || sizes[opcode]>rawsize-cursor) goto done;
        while (cursor<end) {
            size_t first,n; const TypedField *field; unsigned char *cell;
            while (cursor<end && isspace(raw[cursor])) cursor++;
            if (cursor==end) break;
            first=cursor;while (cursor<end && !isspace(raw[cursor])) cursor++;
            n=cursor-first;column++;field=typed_field(column);if (!field) continue;
            cell=blob+LL_RXAS_TYPED_ROWS+opcode*LL_RXAS_TYPED_STRIDE+field->offset;
            if (field->kind==LL_RXAS_TYPED_SCALAR) {
                int64_t value;if (!typed_integer(raw+first,n,&value)) goto done;typed_i64(cell,value);
            } else if (field->kind==LL_RXAS_TYPED_VECTOR) {
                size_t item=first,finish=first+n,count=0;
                if (pool.n>LL_RXAS_TYPED_LIMIT-poolbase) goto done;
                typed_u32(cell,(uint32_t)(poolbase+pool.n));
                if (!(n==1 && raw[first]=='-')) while (item<finish) {
                    size_t stop=item;int64_t value;
                    while (stop<finish && raw[stop]!=',') stop++;
                    if (!typed_integer(raw+item,stop-item,&value) || !typed_push(&pool,value)) goto done;
                    count++;item=stop+1;
                    if (stop+1==finish) goto done;
                }
                if (count>UINT32_MAX) goto done;
                typed_u32(cell+4,(uint32_t)count);
            } else {
                if (field->kind==LL_RXAS_TYPED_BITS) {
                    size_t j;for (j=0;j<n;j++)
                        if (raw[first+j]!='0' && raw[first+j]!='1' && !(n==1 && raw[first]=='-')) goto done;
                }
                typed_u32(cell,(uint32_t)first);typed_u32(cell+4,(uint32_t)n);
            }
        }
        if (column!=139) goto done;
    }
    if (pool.n>LL_RXAS_TYPED_LIMIT-poolbase) goto done;
    memcpy(blob,LL_RXAS_TYPED_MAGIC,8);typed_u32(blob+8,LL_RXAS_TYPED_VERSION);
    typed_u32(blob+12,LL_RXAS_TYPED_HEADER);typed_u32(blob+16,(uint32_t)(poolbase+pool.n));
    typed_u32(blob+20,OP_MAX_INSTRUCTIONS);typed_u32(blob+24,LL_RXAS_TYPED_FIELDS);
    typed_u32(blob+28,LL_RXAS_TYPED_STRIDE);typed_u32(blob+32,(uint32_t)rawsize);
    typed_u32(blob+36,LL_RXAS_TYPED_DIRECTORY);typed_u32(blob+40,LL_RXAS_TYPED_ROWS);
    typed_u32(blob+44,(uint32_t)poolbase);typed_u32(blob+48,(uint32_t)(pool.n/8));
    memcpy(blob+64,LL_RXAS_CATALOG_FINGERPRINT,64);
    for (i=0;i<LL_RXAS_TYPED_FIELDS;i++) {
        base=LL_RXAS_TYPED_DIRECTORY+i*LL_RXAS_TYPED_DIRECTORY_STRIDE;
        typed_u32(blob+base,typed_fields[i].column);typed_u32(blob+base+4,typed_fields[i].kind);
        typed_u32(blob+base+8,typed_fields[i].offset);
    }
    fputs("  constant LL_RXAS_LIVENESS_TYPED = '",out);
    for (i=0;i<poolbase;i++) fprintf(out,"%02X",blob[i]);
    for (i=0;i<pool.n;i++) fprintf(out,"%02X",pool.p[i]);
    fputs("'x as .binary\n",out);result=!ferror(out);
done:
    if (!result) fputs("typed liveness catalogue projection failed\n",stderr);
    free(raw);free(blob);free(pool.p);return result;
}
/* Emit only a guarded fast path. The original body remains the fallback, so
 * invalid opcodes/operands keep each owning getter's distinct signal/sentinel. */
static void typed_fast(FILE *out,const TypedField *field,int valuewriter) {
    unsigned int at=LL_RXAS_TYPED_ROWS+field->offset;
    if (field->kind==LL_RXAS_TYPED_SCALAR) {
        fprintf(out,"    if opcode >= 0 & opcode < count() then do\n"
            "      /* LCTYP query scalar */\n      /* LCTYP read 8 */\n"
            "      return <at..i64>(opcode * %u + %u) LL_RXAS_LIVENESS_TYPED\n    end\n",
            LL_RXAS_TYPED_STRIDE,at);
    } else if (field->kind==LL_RXAS_TYPED_TEXT) {
        fprintf(out,"    if opcode >= 0 & opcode < count() then do\n"
            "      typedvalue = livenesstypedtext(opcode,%u)\n"
            "      if typedvalue = '-' then return ''\n      return typedvalue\n    end\n",field->offset);
    } else {
        fprintf(out,"    if opcode >= 0 & opcode < count() & operand >= 1 then do\n"
            "      /* LCTYP query %s */\n      /* LCTYP read 4 */\n"
            "      size = <at..u32>(opcode * %u + %u) LL_RXAS_LIVENESS_TYPED\n",
            field->kind==LL_RXAS_TYPED_BITS?"bits":"vector",LL_RXAS_TYPED_STRIDE,at+4);
        if (field->kind==LL_RXAS_TYPED_BITS) {
            fputs("      if operand > size then return 0\n",out);
            fprintf(out,"      /* LCTYP read 4 */\n      start = <at..u32>(opcode * %u + %u) LL_RXAS_LIVENESS_TYPED\n"
                "      return <at..u8>(start + operand - 1) LL_RXAS_ROWS = 49\n    end\n",
                LL_RXAS_TYPED_STRIDE,at);
        } else {
            if (valuewriter) fputs("      if operand > size then return 'unknown'\n",out);
            else fputs("      if operand <= size then do\n",out);
            fprintf(out,"      /* LCTYP read 4 */\n      start = <at..u32>(opcode * %u + %u) LL_RXAS_LIVENESS_TYPED\n"
                "      /* LCTYP read 8 */\n",LL_RXAS_TYPED_STRIDE,at);
            if (valuewriter) fputs("      typedkind = <at..i64>(start + (operand - 1) * 8) LL_RXAS_LIVENESS_TYPED\n"
                "      if typedkind = 0 then return 'none'\n"
                "      if typedkind = 1 then return 'field'\n"
                "      if typedkind = 2 then return 'setter'\n"
                "      return 'unknown'\n    end\n",out);
            else fputs("      return <at..i64>(start + (operand - 1) * 8) LL_RXAS_LIVENESS_TYPED\n      end\n    end\n",out);
        }
    }
}
typedef struct { const char *name; unsigned int column; } TypedOperand;
static const TypedOperand typed_operands[] = {
    {"reads",9},{"writes",10},{"failurewrites",20},{"writecomplete",42},
    {"writecomponents",14},{"clearcomponents",31},{"mayreadcomponents",60},
    {"maywritecomponents",61},{"mayreadflags",62},{"maywriteflags",63},
    {"observedcomponents",73},{"observedflags",74},{"observationcomplete",76},{"valuewriter",102}
};
/* The chunks retain their exact default spelling. Only opt-in named getters
 * receive fixed schema offsets, with no runtime column-to-policy dispatch. */
static void typed_fputs(FILE *out,int enabled,const char *text) {
    const TypedOperand *pending=NULL;
    if (!enabled) { fputs(text,out);return; }
    while (*text) {
        const char *end=strchr(text,'\n');size_t n=end?(size_t)(end-text)+1:strlen(text),i;
        if (n>2 && text[0]==' ' && text[1]==' ' && text[2]!=' ') {
            pending=NULL;
            for (i=0;i<sizeof(typed_operands)/sizeof(*typed_operands);i++) {
                size_t name=strlen(typed_operands[i].name);
                if (n>name+3 && !memcmp(text+2,typed_operands[i].name,name) && text[name+2]==':') pending=&typed_operands[i];
            }
        }
        fwrite(text,1,n,out);
        if (pending && n>=8 && !memcmp(text,"    arg ",8)) {
            typed_fast(out,typed_field(pending->column),pending->column==102);pending=NULL;
        }
        text+=n;
    }
}
static void typed_methods(FILE *out) {
    fputs("  /* Private immutable descriptor export; not a snapshot field. */\n"
          "  livenesstypedblob: method = .binary\n    return LL_RXAS_LIVENESS_TYPED\n"
          "  livenesstypedtext: method = .string\n    arg opcode = .int, slot = .int\n"
          "    /* LCTYP query text */\n    /* LCTYP read 4 */\n"
          "    start = <at..u32>(816 + opcode * 344 + slot) LL_RXAS_LIVENESS_TYPED\n"
          "    /* LCTYP read 4 */\n"
          "    size = <at..u32>(820 + opcode * 344 + slot) LL_RXAS_LIVENESS_TYPED\n"
          "    /* LCTYP stringbytes size */\n"
          "    slice = .binary\n    assembler bresize slice,size\n"
          "    assembler bcopy slice,LL_RXAS_ROWS,start\n    return slice as .string\n",out);
}

int main(int argc, char **argv) {
    FILE *out = NULL, *rows = NULL, *keys = NULL;
    char *temporary=NULL, *rows_path=NULL, *keys_path=NULL;
    const char *output;int typed=0;
    size_t path_size;
    int opcode, write_failed, temporary_owned = 0, result = 1;
    uint32_t end;
    Lookup lookup[OP_MAX_INSTRUCTIONS];
    uint32_t row_start[OP_MAX_INSTRUCTIONS], row_size[OP_MAX_INSTRUCTIONS];
    uint32_t key_start[OP_MAX_INSTRUCTIONS], key_size[OP_MAX_INSTRUCTIONS];
    size_t lookup_count = 0, entry, abi_count = 1u;
    AbiTable abi_tables[ABI_TABLE_LIMIT] = { { { RXOP_ABI_UNKNOWN, NULL, 0u }, 0u, 0u } };
    if (argc==3 && !strcmp(argv[1],"--core-decl")) return generate_core_decl(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--typed-liveness")) { typed=1;output=argv[2]; }
    else if (argc==2 && strcmp(argv[1],"--typed-liveness") && strcmp(argv[1],"--core-decl")) output=argv[1];
    else {
        fprintf(stderr, "usage: %s [--typed-liveness|--core-decl] OUTPUT\n", argv[0]);
        return 2;
    }
    if (!program_defaults_valid()) {
        fputs("invalid VM default-entry inventory\n", stderr);
        return 1;
    }
    if (!local_patterns_valid()) {
        fputs("invalid native local RXAS rule inventory\n", stderr);
        return 1;
    }
    path_size = strlen(output) + sizeof(".rows.tmp");
    temporary = malloc(path_size);
    rows_path = malloc(path_size);
    keys_path = malloc(path_size);
    if (!temporary || !rows_path || !keys_path) {
        fputs("catalog output path allocation failed\n", stderr);
        goto cleanup;
    }
    snprintf(temporary, path_size, "%s.tmp", output);
    snprintf(rows_path, path_size, "%s.rows.tmp", output);
    snprintf(keys_path, path_size, "%s.keys.tmp", output);
    out = fopen(temporary, "wb");
    if (!out) { perror(temporary); goto cleanup; }
    temporary_owned = 1;
    /* Windows CRT tmpfile() can require root-directory write access. Keep
     * binary update streams beside the output already owned by this build. */
    rows = fopen(rows_path, "w+b");
    if (!rows) { perror(rows_path); goto cleanup; }
    keys = fopen(keys_path, "w+b");
    if (!keys) { perror(keys_path); goto cleanup; }
    fputs("/* cREXX License (MIT). Generated; native rxop metadata is the owner. */\n"
          "options levelb\nnamespace llrxascatalog expose catalog\nimport rxfnsb\n\n"
          "rxas_catalog_constants: procedure expose LL_RXAS_ROWS LL_RXAS_ROWINDEX LL_RXAS_FIELDINDEX LL_RXAS_ABIINDEX LL_RXAS_KEYS LL_RXAS_KEYINDEX LL_RXAS_LOCAL LL_RXAS_FUSION LL_RXAS_OPFACTS LL_RXAS_DESCRIPTIONS", out);
    if (typed) fputs(" LL_RXAS_LIVENESS_TYPED",out);
    fputs("\n  /* Exact binary constants share read-only module-pool operands. */\n",out);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        const OpInfo *op = &op_table[opcode];
        RxOpEffects effect = rxop_effects(opcode);
        RxOpFlagContract flag = rxop_flag_contract(opcode);
        RxOpSignalContract signal = rxop_signal_contract(opcode);
        RxOpSignalContract execution = rxop_execution_signal_contract(opcode);
        RxOpCallContract call = rxop_call_contract(opcode);
        RxOpCallCauseContract call_causes = rxop_call_cause_contract(opcode);
        RxOpCallFrameContract call_frame = rxop_call_frame_contract(opcode);
        RxOpFrameControlContract frame_control = rxop_frame_control_contract(opcode);
        RxOpIntegerBranch integer_branch = rxop_integer_branch(opcode);
        const char *frame_unavailable = call_frame.state == RXOP_CALL_FRAME_KNOWN
                ? NULL : rxop_call_frame_state_name(call_frame.state);
        RxOpSelectionContract selection = rxop_selection_contract(opcode);
        RxOpAttributeContract attribute = rxop_attribute_contract(opcode);
        const char *binding_recipe = rxop_binding_recipe(opcode);
        size_t derivation_source = rxop_derivation_source_operand(opcode);
        size_t count = rxop_format_operand_count(op->format), i;
        char name[128];
        for (i = 0; op->mnemonic[i] && op->mnemonic[i] != '_' &&
                    i + 1 < sizeof(name); ++i)
            name[i] = (char)tolower((unsigned char)op->mnemonic[i]);
        name[i] = 0;
        if (rxop_is_source_mnemonic(op->mnemonic)) {
            snprintf(lookup[lookup_count].key, sizeof(lookup[lookup_count].key),
                     "%s|%s", name, op->format);
            lookup[lookup_count++].opcode = opcode;
        }
        if (!catalog_position(rows, &row_start[opcode])) goto invalid_extent;
        fprintf(rows, "%s %s %d %d %d %u %d %d ",
                name, nonempty(op->format), (int)effect.flow,
                (int)effect.state, (int)effect.implicit, effect.semantics,
                effect.optimizer_barrier, rxop_is_source_mnemonic(op->mnemonic));
        for (i = 0; i < 4; ++i) { signature(rows, &effect, count, (int)i); fputc(' ', rows); }
        components(rows, opcode, count, 0); fputc(' ', rows);
        components(rows, opcode, count, 1);
        fprintf(rows, " %d %d %d %lld %s ", (int)signal.state,
                (int)signal.phase, (int)signal.source,
                signal.source_operand == SIZE_MAX ? -1LL : (long long)signal.source_operand,
                nonempty(signal.static_names));
        if (!count) fputc('-', rows);
        for (i = 0; i < count; ++i)
            fputc(rxop_signal_failure_writes_operand(&signal, i) ? '1' : '0', rows);
        fprintf(rows, " %u %u %u %u %u %d %d %lld %s %d ",
                signal.failure_component_writes, signal.failure_context_writes,
                signal.dependencies, signal.continuations, signal.properties,
                (int)signal.policy_effect, (int)signal.policy_source,
                signal.policy_source_operand == SIZE_MAX ? -1LL : (long long)signal.policy_source_operand,
                nonempty(signal.policy_static_name),
                (effect.semantics & (RXOP_SEM_INDIRECT_WRITE | RXOP_SEM_INDIRECT_BRANCH)) != 0 ||
                (signal.properties & RXOP_SIGNAL_PROP_ASYNC_ENTRY) != 0);
        components(rows, opcode, count, 2);
        fprintf(rows, " %d %d %lld %u %u %u %d %d %d %d ",
                rxop_same_storage_copy_is_noop(opcode),
                (int)rxop_value_derivation(opcode),
                derivation_source == SIZE_MAX ? -1LL : (long long)derivation_source,
                rxop_derivation_source_component(opcode),
                rxop_derivation_context_reads(opcode), rxop_context_writes(opcode),
                rxop_normal_successors(opcode), rxop_normal_fallthrough(opcode),
                (int)rxop_clone_category(opcode), (int)rxop_binding_action(opcode));
        if (!count) fputc('-', rows);
        for (i = 0; i < count; ++i)
            fputc(rxop_component_write_is_known(opcode, i) ? '1' : '0', rows);
        fprintf(rows, " %u %d %u %u %u %u %s %s %d %d %s %d %u %u %u %u ",
                rxop_activation_effects(opcode), (int)call.kind,
                call.target_operand, call.result_operand, call.count_operand,
                call.window_operand, nonempty(call.actual_operands),
                nonempty(call.prefix), call.capture_after_prefix, call.atomic_prefix,
                nonempty(binding_recipe), rxop_return_kind(opcode),
                rxop_return_source_operand(opcode), rxop_context_read_mask(opcode),
                rxop_context_write_mask(opcode), rxop_observation_mask(opcode));
        for (i = 0; i < 5; ++i) {
            target_operands(rows, opcode, count, (int)i); fputc(' ', rows);
        }
        fprintf(rows, "%s %d %d ", nonempty(rxop_implicit_recipe(opcode)),
                binding_recipe != NULL, *call.actual_operands != 0);
        target_operands(rows, opcode, count, 5);
        fprintf(rows, " %u %u %u %u %u ", rxop_transport_source_operand(opcode),
                rxop_transport_components(opcode), rxop_literal_operand(opcode),
                rxop_literal_components(opcode), rxop_scope_continuation_operand(opcode));
        target_operands(rows, opcode, count, 6); fputc(' ', rows);
        target_operands(rows, opcode, count, 7);
        fprintf(rows, " %u ", rxop_observed_flags_mask_operand(opcode));
        target_operands(rows, opcode, count, 8);
        fprintf(rows, " %u %d %u %u %d %u %d %u %u %u %u %u %d %d ",
                rxop_recipe_operand(opcode), rxop_explicit_variant(opcode),
                rxop_return_result_component_invalidations(opcode),
                rxop_return_result_flag_invalidations(opcode),
                rxop_call_invokes(opcode), rxop_call_target_components(opcode),
                (int)selection.kind, selection.result_operand,
                selection.descriptor_operand, selection.receiver_operand,
                selection.count_operand, selection.window_operand,
                !!(effect.semantics & RXOP_SEM_OPAQUE),
                rxop_residual_observable(opcode));
        for (i = 0u; i <= 4u; ++i) {
            if (i) fputc(',', rows);
            fprintf(rows, "%d", rxop_call_variant(opcode, i));
        }
        fprintf(rows, " %u %d %d ", rxop_selection_window_components(opcode),
                rxop_selection_callbacks(opcode), rxop_host_callbacks(opcode));
        target_operands(rows, opcode, count, 9); fputc(' ', rows);
        target_operands(rows, opcode, count, 10); fputc(' ', rows);
        target_operands(rows, opcode, count, 11);
        fprintf(rows, " %d %d ", rxop_abi_callbacks(opcode),
                rxop_departure_callbacks(opcode));
        for (i = 0u; i < RXOP_ABI_MODE_COUNT; ++i) {
            size_t table = abi_table(abi_tables, &abi_count,
                    rxop_abi_contract(opcode, (RxOpAbiMode)i));
            if (table >= ABI_TABLE_LIMIT) {
                fputs("catalog ABI table limit exceeded\n", stderr); goto cleanup;
            }
            if (i) fputc(',', rows);
            fprintf(rows, "%lu", (unsigned long)table);
        }
        fprintf(rows, " %d ", rxop_intrinsic_value_footprint_is_known(opcode));
        target_operands(rows, opcode, count, 12);
        fprintf(rows, " %u %d %s ", rxop_callback_obligations(opcode),
                rxop_context_sync_callbacks(opcode),
                rxop_call_cause_state_name(call_causes.state));
        if (!call_causes.count) fputc('-', rows);
        for (i = 0u; i < call_causes.count; ++i) {
            const RxOpCallCause *cause = &call_causes.causes[i];
            if (i) fputc(';', rows);
            fprintf(rows, "%s,%d,%s,%s,%s,%u",
                    rxop_call_cause_kind_name(cause->kind), (int)cause->source,
                    nonempty(cause->static_names),
                    rxop_call_checkpoint_name(cause->checkpoint),
                    rxop_call_cause_condition_name(cause->condition), cause->callbacks);
        }
        fprintf(rows, " %d %u %d %s %s %s %s %s %s %s %s %s ", rxop_callback_normal_preserves_frame(opcode),
                rxop_callback_postwrite_operand(opcode),
                rxop_callback_preserves_signal_policy(opcode),
                rxop_call_frame_state_name(call_frame.state),
                frame_unavailable ? frame_unavailable : rxop_call_frame_fresh_mode_name(call_frame.fresh_mode),
                frame_unavailable ? frame_unavailable : rxop_abi_role_name(call_frame.clear_role),
                frame_unavailable ? frame_unavailable : rxop_abi_extent_name(call_frame.clear_extent),
                frame_unavailable ? frame_unavailable : rxop_call_frame_clear_when_name(call_frame.clear_when),
                frame_unavailable ? frame_unavailable : rxop_call_frame_local_mode_name(call_frame.local_mode),
                frame_unavailable ? frame_unavailable : rxop_abi_role_name(call_frame.count_role),
                rxop_callback_value_surface_name(rxop_callback_value_surface(opcode)),
                rxop_call_frame_state_name(rxop_call_frame_control_state(opcode)));
        for (i = 0u; i < RXOP_FRAME_ENTRY_FIELD_COUNT; ++i) {
            if (i) fputc(';', rows);
            fprintf(rows, "%s,%s", rxop_frame_control_entry_field_name((RxOpFrameControlEntryField)i),
                    rxop_frame_control_entry_value_name(rxop_call_frame_control_entry(opcode,
                            (RxOpFrameControlEntryField)i)));
        }
        fprintf(rows, " %s %u %u %u %u %s %u %u %u %u %u %u %d %d %u %u %u %u %u %u\n", rxop_frame_control_state_name(frame_control.state), frame_control.mask,
                (unsigned int)integer_branch.relation, integer_branch.left_operand, integer_branch.right_operand,
                rxop_flag_rule_name(flag.rule), flag.target_operand, flag.source_operand,
                flag.literal_operand, flag.mask_operand, flag.mask, execution.continuations,
                (int)execution.state, (int)execution.phase,
                (unsigned int)attribute.kind, attribute.object_operand,
                attribute.index_operand, attribute.value_operand,
                attribute.component, attribute.flag_mask);
        if (!catalog_position(rows, &end) || end < row_start[opcode]) goto invalid_extent;
        row_size[opcode] = end - row_start[opcode];
    }
    /* Store each native immutable contract once. The opcode row holds only
     * mode-specific table IDs; common leave templates are not duplicated. */
    for (entry = 0u; entry < abi_count; ++entry) {
        const RxOpAbiContract *contract = &abi_tables[entry].contract;
        size_t i;
        if (!catalog_position(rows, &abi_tables[entry].start)) goto invalid_extent;
        fprintf(rows, "%s %lu", rxop_abi_state_name(contract->state),
                (unsigned long)contract->count);
        for (i = 0u; i < contract->count; ++i) {
            const RxOpAbiStep *step = &contract->steps[i];
            fprintf(rows, " %s %s %s %s %s %s %s %s",
                    rxop_abi_operation_name(step->operation),
                    rxop_abi_checkpoint_name(step->checkpoint),
                    rxop_abi_role_name(step->source),
                    rxop_abi_role_name(step->destination),
                    rxop_abi_extent_name(step->source_extent),
                    rxop_abi_extent_name(step->destination_extent),
                    rxop_abi_rule_name(step->rule),
                    rxop_abi_repeat_name(step->repeat));
        }
        fputc('\n', rows);
        if (!catalog_position(rows, &end) || end < abi_tables[entry].start) goto invalid_extent;
        abi_tables[entry].size = end - abi_tables[entry].start;
    }
    qsort(lookup, lookup_count, sizeof(*lookup), compare_lookup);
    for (entry = 0; entry < lookup_count; ++entry) {
        if (!catalog_position(keys, &key_start[entry])) goto invalid_extent;
        fputs(lookup[entry].key, keys);
        if (!catalog_position(keys, &end) || end < key_start[entry]) goto invalid_extent;
        key_size[entry] = end - key_start[entry];
    }
    write_failed = ferror(rows) || ferror(keys);
    fputs("  constant LL_RXAS_ROWS = '", out); hex_file(out, rows);
    fputs("'x as .binary\n  constant LL_RXAS_ROWINDEX = '", out);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        hex_u32(out, row_start[opcode]); hex_u32(out, row_size[opcode]);
    }
    fputs("'x as .binary\n  constant LL_RXAS_FIELDINDEX = '", out);
    if (!hex_field_index(out, rows, row_size)) {
        fputs("invalid catalogue field count, separators or offset width\n", stderr);
        goto cleanup;
    }
    fputs("'x as .binary\n  constant LL_RXAS_ABIINDEX = '", out);
    for (entry = 0u; entry < abi_count; ++entry) {
        hex_u32(out, abi_tables[entry].start); hex_u32(out, abi_tables[entry].size);
    }
    fputs("'x as .binary\n  constant LL_RXAS_KEYS = '", out); hex_file(out, keys);
    fputs("'x as .binary\n  constant LL_RXAS_KEYINDEX = '", out);
    for (entry = 0; entry < lookup_count; ++entry) {
        hex_u32(out, key_start[entry]); hex_u32(out, key_size[entry]);
        hex_u32(out, (uint32_t)lookup[entry].opcode);
    }
    fputs("'x as .binary\n  constant LL_RXAS_LOCAL = '", out);
    hex_local_program(out);
    fputs("'x as .binary\n  constant LL_RXAS_FUSION = '", out);
    hex_branch_fusions(out);
    fputs("'x as .binary\n  constant LL_RXAS_OPFACTS = '", out);
    if (!hex_opfacts_blob(out, lookup, lookup_count)) {
        fputs("precomputed opfacts catalogue projection failed\n", stderr);
        goto cleanup;
    }
    fputs("'x as .binary\n",out);
    /* Descriptive text is not a field of the whitespace-delimited machine
     * contract. Keep it in a separate indexed blob so it cannot shift fields. */
    {
        uint32_t offset = (OP_MAX_INSTRUCTIONS + 1u) * 4u;
        fputs("  constant LL_RXAS_DESCRIPTIONS = '", out);
        for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
            hex_u32(out, offset);
            offset += (uint32_t)strlen(op_table[opcode].description);
        }
        hex_u32(out, offset);
        for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
            const unsigned char *p = (const unsigned char *)op_table[opcode].description;
            while (*p) fprintf(out, "%02x", (unsigned int)*p++);
        }
        fputs("'x as .binary\n", out);
    }
    if (typed && !typed_blob(out,rows,row_start,row_size)) goto cleanup;
    fputs("  return\n\ncatalog: class\n  *: factory\n    return\n",out);
    core_methods(out);
    if (typed) typed_methods(out);
    fprintf(out, "  count: method = .int\n    return %d\n", OP_MAX_INSTRUCTIONS);
    fputs("  /** Instruction description for human-readable listings. */\n"
          "  description: method = .string\n    arg opcode = .int\n"
          "    if opcode < 0 | opcode >= count() then return ''\n"
          "    first = <at..u32>(opcode * 4) LL_RXAS_DESCRIPTIONS\n"
          "    limit = <at..u32>(opcode * 4 + 4) LL_RXAS_DESCRIPTIONS\n"
          "    return (<at..binary>(first,limit-first) LL_RXAS_DESCRIPTIONS) as .string\n", out);
    fputs("  fingerprint: method = .string\n    return ", out); quoted(out, LL_RXAS_CATALOG_FINGERPRINT);
    fputs("\n  version: method = .string\n    return 'llrxas.catalog.v1'\n"
          "  /* Preflight before the one owned descriptor slice per opcode. */\n"
          "  rowextent: method = .int\n    arg opcode = .int\n"
          "    if opcode < 0 | opcode >= count() then return 0\n"
          "    return <at..u32>(opcode * 8 + 4) LL_RXAS_ROWINDEX\n"
          "  row: method = .string\n    arg opcode = .int\n"
          "    if opcode < 0 | opcode >= count() then return ''\n"
          "    start = <at..u32>(opcode * 8) LL_RXAS_ROWINDEX\n"
          "    size = <at..u32>(opcode * 8 + 4) LL_RXAS_ROWINDEX\n"
          "    slice = .binary\n    assembler bresize slice,size\n"
          "    assembler bcopy slice,LL_RXAS_ROWS,start\n"
          "    return slice as .string\n", out);
    fprintf(out, "  field: method = .string\n    arg opcode = .int, column = .int\n"
          "    if opcode < 0 | opcode >= count() then return ''\n"
          "    if column < 1 then return word('',column)\n"
          "    if column > %d then return ''\n"
          "    offset = (opcode * %d + column - 1) * 2\n"
          "    start = <at..u16>(offset) LL_RXAS_FIELDINDEX\n"
          "    next = <at..u16>(offset + 2) LL_RXAS_FIELDINDEX\n"
          "    size = next - start - 1\n"
          "    rowstart = <at..u32>(opcode * 8) LL_RXAS_ROWINDEX\n"
          "    start = rowstart + start\n"
          "    slice = .binary\n    assembler bresize slice,size\n"
          "    assembler bcopy slice,LL_RXAS_ROWS,start\n"
          "    return slice as .string\n", CATALOG_FIELDS, CATALOG_FIELDS + 1);
    typed_fputs(out,typed,"  find: method = .int\n    arg mnemonic = .string, signature = .string\n"
          "    key = lower(mnemonic) || '|' || signature\n"
          "    low = 0; high = <blen>(LL_RXAS_KEYINDEX) <idiv> 12 - 1\n    do while low <= high\n"
          "      middle = low + (high - low) <idiv> 2\n"
          "      start = <at..u32>(middle * 12) LL_RXAS_KEYINDEX\n"
          "      size = <at..u32>(middle * 12 + 4) LL_RXAS_KEYINDEX\n"
          "      slice = .binary\n      assembler bresize slice,size\n"
          "      assembler bcopy slice,LL_RXAS_KEYS,start\n"
          "      candidate = slice as .string\n"
          "      if candidate = key then return <at..u32>(middle * 12 + 8) LL_RXAS_KEYINDEX\n"
          "      if candidate < key then low = middle + 1\n"
          "      else high = middle - 1\n    end\n    return -1\n"
          "  bit: method = .int\n    arg opcode = .int, column = .int, operand = .int\n"
          "    if opcode >= 0 & opcode < count() & column >= 1 & column <= 139 & operand >= 1 then do\n"
          "      offset = (opcode * 140 + column - 1) * 2\n"
          "      fstart = <at..u16>(offset) LL_RXAS_FIELDINDEX\n"
          "      fnext = <at..u16>(offset + 2) LL_RXAS_FIELDINDEX\n"
          "      if operand > fnext - fstart - 1 then return 0\n"
          "      rowstart = <at..u32>(opcode * 8) LL_RXAS_ROWINDEX\n"
          "      return (<at..u8>(rowstart + fstart + operand - 1) LL_RXAS_ROWS) = 49\n"
          "    end\n"
          "    return substr(field(opcode,column),operand,1) = '1'\n"
          "  fieldnonempty: method = .string\n    arg opcode = .int, column = .int\n"
          "    if opcode >= 0 & opcode < count() & column >= 1 & column <= 139 then do\n"
          "      offset = (opcode * 140 + column - 1) * 2\n"
          "      fstart = <at..u16>(offset) LL_RXAS_FIELDINDEX\n"
          "      fnext = <at..u16>(offset + 2) LL_RXAS_FIELDINDEX\n"
          "      if fnext - fstart - 1 = 1 then do\n"
          "        rowstart = <at..u32>(opcode * 8) LL_RXAS_ROWINDEX\n"
          "        if (<at..u8>(rowstart + fstart) LL_RXAS_ROWS) = 45 then return ''\n"
          "      end\n"
          "    end\n"
          "    value = field(opcode,column)\n"
          "    if value = '-' then return ''\n"
          "    return value\n"
          "  commaint: method = .int\n    arg opcode = .int, column = .int, operand = .int\n"
          "    if opcode >= 0 & opcode < count() & column >= 1 & column <= 139 & operand >= 1 then do\n"
          "      offset = (opcode * 140 + column - 1) * 2\n"
          "      fstart = <at..u16>(offset) LL_RXAS_FIELDINDEX\n"
          "      fnext = <at..u16>(offset + 2) LL_RXAS_FIELDINDEX\n"
          "      rowstart = <at..u32>(opcode * 8) LL_RXAS_ROWINDEX\n"
          "      pos = rowstart + fstart; limit = rowstart + fnext - 1; ord = 1\n"
          "      do while pos < limit & ord < operand\n"
          "        if (<at..u8>(pos) LL_RXAS_ROWS) = 44 then ord = ord + 1\n"
          "        pos = pos + 1\n"
          "      end\n"
          "      if ord < operand | pos >= limit then return 0\n"
          "      neg = 0; c = <at..u8>(pos) LL_RXAS_ROWS\n"
          "      if c = 45 then do; neg = 1; pos = pos + 1; end\n"
          "      if pos < limit then do\n"
          "        c = <at..u8>(pos) LL_RXAS_ROWS\n"
          "        if c >= 48 & c <= 57 then do\n"
          "          acc = 0\n"
          "          do while pos < limit\n"
          "            c = <at..u8>(pos) LL_RXAS_ROWS\n"
          "            if c = 44 then leave\n"
          "            if c < 48 | c > 57 then return word(translate(field(opcode,column),' ',','),operand) as .int\n"
          "            acc = acc * 10 + (c - 48); pos = pos + 1\n"
          "          end\n"
          "          if neg then return -acc\n"
          "          return acc\n"
          "        end\n"
          "      end\n"
          "    end\n"
          "    return word(translate(field(opcode,column),' ',','),operand) as .int\n"
          "  reads: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,9,operand)\n"
          "  writes: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,10,operand)\n"
          "  kills: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,11,operand)\n"
          "  branch: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,12,operand)\n"
          "  failurewrites: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,20,operand)\n"
          "  /* Component-write coverage is optional cleanup information; an\n"
          "   * unknown projection does not prohibit unchanged cloning. */\n"
          "  writecomplete: method = .int\n    arg opcode = .int, operand = .int\n    return bit(opcode,42,operand)\n"
          "  unbounded: method = .int\n    arg opcode = .int\n    return field(opcode,30) = '1'\n"
          "  readcomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,13,operand)\n"
          "  writecomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,14,operand)\n"
          "  /* Operand queries are one-based; derivationsource retains the native\n"
          "   * zero-based operand index, with -1 for no derivation source. */\n"
          "  clearcomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,31,operand)\n");
    typed_fputs(out,typed,"  /* Complete conservative may-effects are separate from optional\n"
          "   * precise success/value projections. No may-write proves a kill. */\n"
          "  relocation: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,59,operand)\n"
          "  mayreadcomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,60,operand)\n"
          "  maywritecomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,61,operand)\n"
          "  mayreadflags: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,62,operand)\n"
          "  maywriteflags: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,63,operand)\n"
          "  definitioncomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,67,operand)\n"
          "  observedcomponents: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,73,operand)\n"
          "  observedflags: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,74,operand)\n"
          "  observationcomplete: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,76,operand)\n");
    fprintf(out,
          "  /* Symbolic declarations qualify the existing native table role. */\n"
          "  tableoperand: method = .int\n    arg opcode = .int\n"
          "    if opcode < 0 | opcode >= count() then return 0\n"
          "    if normalsuccessors(opcode) <> -2 then return 0\n"
          "    do i = 1 to length(signature(opcode))\n"
          "      if relocation(opcode,i) = %u then return i\n    end\n    return 0\n",
          (unsigned int)RXOP_RELOC_JUMP_TABLE);
    fputs("  tablevariant: method = .int\n    arg mnemonic = .string, signature = .string\n"
          "    opcode = find(mnemonic,signature)\n"
          "    if opcode >= 0 then do\n      if tableoperand(opcode) > 0 then return opcode\n      return -1\n    end\n"
          "    do i = 1 to length(signature)\n"
          "      if substr(signature,i,1) \\== 'L' then iterate\n"
          "      wanted = overlay('B',signature,i)\n      opcode = find(mnemonic,wanted)\n"
          "      if opcode >= 0 then do\n        if tableoperand(opcode) = i then return opcode\n      end\n"
          "    end\n    return -1\n", out);
    fputs("  /* Hidden ABI rows use native enums. Unknown is never an empty proof.\n"
          "   * owned-begin..owned-end repeats one body per slot: clear/restore\n"
          "   * slot0, then clear/restore slot1; never two whole-array phases.\n"
          "   * internal-parent requires an ordinary parent with no invocation or\n"
          "   * interrupt-action completion. Root modes have their own conditional\n"
          "   * entry/receiver/count roles and never confer internal-parent.\n"
          "   * root copyback/free use separate live base-a0 snapshots; abrupt\n"
          "   * saved-root-arguments uses frame.number_args. recycled-begin..end\n"
          "   * repeats a whole frame block in module/procedure/LIFO order.\n"
          "   * Unproved is unknown, not a skipped row or observer absence. */\n"
          "  abifield: method = .string\n    arg opcode = .int, mode = .string, row = .int, column = .int\n"
          "    if opcode < 0 | opcode >= count() | row < 0 | column < 1 | column > 8 then return 'unknown'\n"
          "    selected = 0\n", out);
    for (entry = 0u; entry < RXOP_ABI_MODE_COUNT; ++entry) {
        fputs("    if mode = ", out); quoted(out, rxop_abi_mode_name((RxOpAbiMode)entry));
        fprintf(out, " then selected = %lu\n", (unsigned long)entry + 1u);
    }
    fputs("    if selected = 0 then return 'unknown'\n"
          "    table = commaint(opcode,100,selected)\n"
          "    if table < 0 then return 'unknown'\n"
          "    indexbytes = .int\n    indexbytes = <blen>(LL_RXAS_ABIINDEX)\n"
          "    entries = indexbytes <idiv> 8\n"
          "    if table >= entries then return 'unknown'\n"
          "    indexoffset = table * 8\n"
          "    start = <at..u32>(indexoffset) LL_RXAS_ABIINDEX\n"
          "    sizeoffset = indexoffset + 4\n"
          "    size = <at..u32>(sizeoffset) LL_RXAS_ABIINDEX\n"
          "    limit = start + size; pos = start; outstart = 0; outsize = 0\n"
          "    do while limit > start & (<at..u8>(limit - 1) LL_RXAS_ROWS) <= 32; limit = limit - 1; end\n"
          "    do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) <= 32; pos = pos + 1; end\n"
          "    t1s = pos\n"
          "    do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) > 32; pos = pos + 1; end\n"
          "    t1e = pos\n"
          "    if row = 0 & column = 1 then do\n"
          "      if t1e <= t1s then return ''\n"
          "      outstart = t1s; outsize = t1e - t1s\n"
          "    end\n"
          "    else do\n"
          "      if row = 0 & column > 2 then return 'unknown'\n"
          "      do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) <= 32; pos = pos + 1; end\n"
          "      t2s = pos\n"
          "      do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) > 32; pos = pos + 1; end\n"
          "      t2e = pos\n"
          "      if row = 0 then do\n"
          "        if t2e <= t2s then return ''\n"
          "        outstart = t2s; outsize = t2e - t2s\n"
          "      end\n"
          "      else do\n"
          "        if t1e - t1s <> 5 then return 'unknown'\n"
          "        if (<at..u8>(t1s) LL_RXAS_ROWS) <> 107 | (<at..u8>(t1s + 1) LL_RXAS_ROWS) <> 110 | (<at..u8>(t1s + 2) LL_RXAS_ROWS) <> 111 | (<at..u8>(t1s + 3) LL_RXAS_ROWS) <> 119 | (<at..u8>(t1s + 4) LL_RXAS_ROWS) <> 110 then return 'unknown'\n"
          "        if t2e <= t2s then return 'unknown'\n"
          "        nrows = 0; p2 = t2s\n"
          "        do while p2 < t2e\n"
          "          c = <at..u8>(p2) LL_RXAS_ROWS\n"
          "          if c < 48 | c > 57 then return 'unknown'\n"
          "          nrows = nrows * 10 + (c - 48); p2 = p2 + 1\n"
          "        end\n"
          "        if row > nrows then return 'unknown'\n"
          "        wanted = 2 + (row - 1) * 8 + column; cur = 2\n"
          "        ts = 0; te = 0\n"
          "        do while cur < wanted & pos < limit\n"
          "          do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) <= 32; pos = pos + 1; end\n"
          "          ts = pos\n"
          "          do while pos < limit & (<at..u8>(pos) LL_RXAS_ROWS) > 32; pos = pos + 1; end\n"
          "          te = pos; cur = cur + 1\n"
          "        end\n"
          "        if cur < wanted | te <= ts then return ''\n"
          "        outstart = ts; outsize = te - ts\n"
          "      end\n"
          "    end\n"
          "    slice = .binary; assembler bresize slice,outsize; assembler bcopy slice,LL_RXAS_ROWS,outstart\n"
          "    return slice as .string\n"
          "  abistate: method = .string\n    arg opcode = .int, mode = .string\n    return abifield(opcode,mode,0,1)\n"
          "  abisteps: method = .int\n    arg opcode = .int, mode = .string\n"
          "    if abistate(opcode,mode) <> 'known' then return 0\n    return abifield(opcode,mode,0,2) as .int\n", out);
    {
        static const char *const fields[] = { "abioperation", "abicheckpoint", "abisource", "abidestination",
                "abisourceextent", "abidestinationextent", "abirule", "abirepeat" };
        for (entry = 0u; entry < sizeof(fields) / sizeof(fields[0]); ++entry)
            fprintf(out, "  %s: method = .string\n    arg opcode = .int, mode = .string, row = .int\n"
                    "    if row < 1 then return 'unknown'\n    return abifield(opcode,mode,row,%lu)\n",
                    fields[entry], (unsigned long)entry + 1u);
    }
    fputs("  /* CALL cause rows describe local native checkpoints. They do not\n"
          "   * remove aggregate wildcard, callback or asynchronous CFG edges. */\n"
          "  callcauses: method = .int\n    arg opcode = .int\n"
          "    if callcausestate(opcode) <> 'known' then return 0\n"
          "    return words(translate(field(opcode,106),' ',';'))\n"
          "  callcausefield: method = .string\n    arg opcode = .int, row = .int, column = .int\n"
          "    if callcausestate(opcode) <> 'known' | row < 1 | column < 1 | column > 6 then return 'unknown'\n"
          "    if row > callcauses(opcode) then return 'unknown'\n"
          "    value = word(translate(field(opcode,106),' ',';'),row)\n"
          "    return word(translate(value,' ',','),column)\n"
          "  callcausesource: method = .int\n    arg opcode = .int, row = .int\n"
          "    value = callcausefield(opcode,row,2)\n"
          "    if value = 'unknown' then return -1\n    return value as .int\n"
          "  callcausecallbacks: method = .int\n    arg opcode = .int, row = .int\n"
          "    value = callcausefield(opcode,row,6)\n"
          "    if value = 'unknown' then return -1\n    return value as .int\n"
          "  contextsynccontract: method = .string\n"
          "    return 'value-only-nonreentrant.v1'\n", out);
    {
        static const char *const fields[] = { "callcausekind", "callcausenames",
                "callcausecheckpoint", "callcausecondition" };
        static const int columns[] = { 1, 3, 4, 5 };
        for (entry = 0u; entry < sizeof(fields) / sizeof(fields[0]); ++entry)
            fprintf(out, "  %s: method = .string\n    arg opcode = .int, row = .int\n"
                    "    value = callcausefield(opcode,row,%d)\n"
                    "    if value = '-' then return ''\n    return value\n",
                    fields[entry], columns[entry]);
    }
    typed_fputs(out,typed,"  callbackinputs: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,95,operand)\n"
          "  callbackoutputs: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,96,operand)\n"
          "  callbackcapacity: method = .int\n    arg opcode = .int, operand = .int\n"
          "    return commaint(opcode,97,operand)\n"
          "  valuewriter: method = .string\n    arg opcode = .int, operand = .int\n"
          "    if opcode < 0 | opcode >= count() | operand < 1 then return 'unknown'\n"
          "    encoded = field(opcode,102)\n"
          "    if encoded = '-' | operand > words(translate(encoded,' ',',')) then return 'unknown'\n"
          "    kind = word(translate(encoded,' ',','),operand) as .int\n"
          "    if kind < 0 | kind > 3 then return 'unknown'\n"
          "    return word('none field setter unknown',kind + 1)\n");
    fputs("  callvariant: method = .int\n    arg opcode = .int, count = .int\n"
          "    if count < 0 | count > 4 then return 0\n"
          "    return word(translate(field(opcode,91),' ',','),count + 1) as .int\n", out);
    fprintf(out, "  callbackmask: method = .int\n    arg kind = .string\n"
                 "    if kind = 'input' then return %u\n"
                 "    if kind = 'output' then return %u\n"
                 "    if kind = 'capacity' then return %u\n"
                 "    if kind = 'selection' then return %u\n"
                 "    if kind = 'host' then return %u\n"
                 "    if kind = 'abi' then return %u\n"
                 "    if kind = 'departure' then return %u\n"
                 "    if kind = 'invocation' then return %u\n"
                 "    if kind = 'plugin-sync' then return %u\n"
                 "    return %u\n", RXOP_CALLBACK_INPUT, RXOP_CALLBACK_OUTPUT,
                 RXOP_CALLBACK_CAPACITY, RXOP_CALLBACK_SELECTION,
                 RXOP_CALLBACK_HOST, RXOP_CALLBACK_ABI, RXOP_CALLBACK_DEPARTURE,
                 RXOP_CALLBACK_INVOCATION, RXOP_CALLBACK_PLUGIN_SYNC, RXOP_CALLBACK_UNKNOWN);
    fprintf(out, "  /* Intrinsic and callback/execution producers have distinct masks.\n"
                 "   * Independent ambient events do not inherit an intrinsic mask. */\n"
                 "  continuationmask: method = .int\n    arg name = .string\n"
                 "    if name = 'normal' then return %u\n"
                 "    if name = 'skip' then return %u\n"
                 "    if name = 'handler' then return %u\n"
                 "    if name = 'unwind' then return %u\n"
                 "    if name = 'terminal' then return %u\n"
                 "    if name = 'all' then return %u\n"
                 "    return 0\n", (unsigned int)RXOP_SIGNAL_CONT_NORMAL,
                 (unsigned int)RXOP_SIGNAL_CONT_SKIP, (unsigned int)RXOP_SIGNAL_CONT_HANDLER,
                 (unsigned int)RXOP_SIGNAL_CONT_UNWIND, (unsigned int)RXOP_SIGNAL_CONT_TERMINAL,
                 (unsigned int)RXOP_SIGNAL_CONT_ALL);
    fprintf(out, "  /* Named native observation bits; zero for an unknown NAME\n"
                 "   * is not a proved empty observation set. */\n"
                 "  observationmask: method = .int\n    arg name = .string\n"
                 "    if name = 'frame' then return %u\n"
                 "    if name = 'module' then return %u\n"
                 "    if name = 'code' then return %u\n"
                 "    if name = 'debug' then return %u\n"
                 "    if name = 'unknown' then return %u\n"
                 "    return 0\n", RXOP_ACTIVATION_FRAME, RXOP_ACTIVATION_MODULE,
                 RXOP_ACTIVATION_CODE, RXOP_ACTIVATION_DEBUG, RXOP_ACTIVATION_UNKNOWN);
    fprintf(out, "  componentmask: method = .int\n    arg type = .string\n"
                 "    if type = 'I' then return %u\n"
                 "    if type = 'F' then return %u\n"
                 "    if type = 'S' then return %u\n"
                 "    if type = 'D' then return %u\n"
                 "    if type = 'B' then return %u\n"
                 "    if type = 'attributes' then return %u\n"
                 "    if type = 'reference' then return %u\n"
                 "    if type = 'native-payload' then return %u\n"
                 "    if type = 'attribute-count' then return %u\n"
                 "    if type = 'object-type' then return %u\n"
                 "    return %u\n", RXOP_COMPONENT_INTEGER, RXOP_COMPONENT_FLOAT,
                 RXOP_COMPONENT_STRING, RXOP_COMPONENT_DECIMAL, RXOP_COMPONENT_BINARY,
                 RXOP_COMPONENT_ATTRIBUTES, RXOP_COMPONENT_REFERENCE,
                 RXOP_COMPONENT_NATIVE_PAYLOAD, RXOP_COMPONENT_ATTRIBUTE_COUNT,
                 RXOP_COMPONENT_OBJECT_TYPE,
                 RXOP_COMPONENT_ALL);
    fprintf(out, "  scopeddiagnostics: method = .int\n    return %d\n",
            rxop_scoped_diagnostics());
    /* Recipe verbs describe existing VM operations; the Level L decoder must
     * obtain setter payload effects from this owner rather than copy masks. */
    fprintf(out, "  recipeintegerclears: method = .int\n    return %u\n",
            rxop_component_clears(OP_LOAD_REG_INT, 0));
    for (entry = 0; entry < sizeof(queries) / sizeof(*queries); ++entry) {
        const Query *query = &queries[entry];
        fprintf(out, "  %s: method = .%s\n    arg opcode = .int\n", query->name,
                query->numeric ? "int" : "string");
        if (!strcmp(query->name, "callbackobligations"))
            fprintf(out, "    if opcode < 0 | opcode >= count() then return %u\n", RXOP_CALLBACK_UNKNOWN);
        if (!strcmp(query->name, "executioncontinuations"))
            fprintf(out, "    if opcode < 0 | opcode >= count() then return %u\n", (unsigned int)RXOP_SIGNAL_CONT_ALL);
        if (!strcmp(query->name, "executionstate"))
            fprintf(out, "    if opcode < 0 | opcode >= count() then return %u\n", (unsigned int)RXOP_SIGNAL_STATE_UNKNOWN);
        if (!strcmp(query->name, "executionphase"))
            fprintf(out, "    if opcode < 0 | opcode >= count() then return %u\n", (unsigned int)RXOP_SIGNAL_PHASE_UNKNOWN);
        if (!strcmp(query->name, "callcausestate") || !strcmp(query->name, "callframestate") ||
                !strcmp(query->name, "callbackvaluesurface") ||
                !strcmp(query->name, "callframecontrolstate") || !strcmp(query->name, "framecontrolstate") ||
                !strcmp(query->name, "flagrule"))
            fputs("    if opcode < 0 | opcode >= count() then return 'unknown'\n", out);
        if (!strcmp(query->name, "framecontrolmask"))
            fprintf(out, "    if opcode < 0 | opcode >= count() then return %u\n", RXOP_FRAME_CONTROL_UNCLASSIFIED);
        if (!strncmp(query->name, "integerbranch", 13))
            fputs("    if opcode < 0 | opcode >= count() then return 0\n", out);
        if (query->field >= 126 && query->field <= 130)
            fputs("    if opcode < 0 | opcode >= count() then return 0\n", out);
        if (query->field >= 134 && query->field <= 139)
            fputs("    if opcode < 0 | opcode >= count() then return 0\n", out);
        if (query->field >= 111 && query->field <= 116)
            fputs("    state = callframestate(opcode)\n"
                  "    if state <> 'known' then return state\n", out);
        if (typed && typed_field((unsigned int)query->field)) typed_fast(out,typed_field((unsigned int)query->field),0);
        if (query->field != 24 && query->field < 110) {
            if (query->numeric) fprintf(out, "    return commaint(opcode,%d,1)\n", query->field);
            else fprintf(out, "    return fieldnonempty(opcode,%d)\n", query->field);
        } else if (query->numeric) fprintf(out, "    return field(opcode,%d) as .int\n", query->field);
        else fprintf(out, "    value = field(opcode,%d)\n    if value = '-' then return ''\n"
                          "    return value\n", query->field);
    }
    fputs("  flagmask: method = .int\n    arg name = .string\n", out);
    {
        static const char *names[] = { "private", "compiler-abi", "language", "library", "user",
            "readable", "public-writable", "public-test", "value", "not-symbol" };
        for (entry = 0u; entry < sizeof(names) / sizeof(names[0]); ++entry)
            fprintf(out, "    if name = '%s' then return %u\n", names[entry], rxop_flag_mask_named(names[entry]));
    }
    fputs("    return 0\n", out);
    /* Additive direct queries preserve every existing row-column identity. */
    fputs("  integeridentity: method = .int\n    arg opcode = .int\n", out);
    for (entry = 0; entry < OP_MAX_INSTRUCTIONS; ++entry) {
        unsigned int identity = rxop_integer_identity((int)entry);
        if (identity) fprintf(out, "    if opcode = %lu then return %u\n",
                (unsigned long)entry, identity);
    }
    fputs("    return 0\n", out);
    fputs("  policybindingoperand: method = .int\n    arg opcode = .int\n", out);
    for (entry = 0; entry < OP_MAX_INSTRUCTIONS; ++entry) {
        unsigned int slot = rxop_policy_binding_operand((int)entry);
        if (slot) fprintf(out, "    if opcode = %lu then return %u\n", (unsigned long)entry, slot);
    }
    fputs("    return 0\n  deliverytype: method = .string\n    arg opcode = .int\n", out);
    for (entry = 0; entry < OP_MAX_INSTRUCTIONS; ++entry) {
        const char *type = rxop_signal_delivery_type_name((int)entry);
        if (!type) continue;
        fprintf(out, "    if opcode = %lu then return ", (unsigned long)entry); quoted(out, type); fputc('\n', out);
    }
    fputs("    return ''\n  deliveryattributes: method = .int\n    arg opcode = .int\n", out);
    for (entry = 0; entry < OP_MAX_INSTRUCTIONS; ++entry) {
        unsigned int count = rxop_signal_delivery_attribute_count((int)entry);
        if (count) fprintf(out, "    if opcode = %lu then return %u\n", (unsigned long)entry, count);
    }
    fputs("    return 0\n  deliveryinitializedflag: method = .int\n    arg opcode = .int\n", out);
    for (entry = 0; entry < OP_MAX_INSTRUCTIONS; ++entry) {
        uint32_t flag = rxop_signal_delivery_initialized_flag((int)entry);
        if (flag) fprintf(out, "    if opcode = %lu then return %u\n", (unsigned long)entry, flag);
    }
    fputs("    return 0\n", out);
    fputs("  /* Entry fields require an exact ordinary-bytecode child premise. */\n"
          "  callframecontrolentry: method = .string\n    arg opcode = .int, name = .string\n"
          "    selected = 0\n", out);
    for (entry = 0u; entry < RXOP_FRAME_ENTRY_FIELD_COUNT; ++entry) {
        fputs("    if name = ", out);
        quoted(out, rxop_frame_control_entry_field_name((RxOpFrameControlEntryField)entry));
        fprintf(out, " then selected = %lu\n", (unsigned long)entry + 1u);
    }
    fputs("    if selected = 0 then return 'unknown'\n"
          "    state = callframecontrolstate(opcode)\n    if state <> 'known' then return state\n"
          "    value = word(translate(field(opcode,119),' ',';'),selected)\n"
          "    return word(translate(value,' ',','),2)\n"
          "  /* Unknown-name zero is not an absence proof. Check state and name. */\n"
          "  framecontrolmasknamed: method = .int\n    arg name = .string\n", out);
    {
        static const char *const names[] = { "plugin-owners", "policy", "handlers", "scope", "references",
            "ancestor-references", "child", "retire", "foreign", "signal", "unknown" };
        for (entry = 0u; entry < sizeof(names) / sizeof(names[0]); ++entry) {
            fputs("    if name = ", out); quoted(out, names[entry]);
            fprintf(out, " then return %u\n", rxop_frame_control_mask_named(names[entry]));
        }
    }
    fputs("    return 0\n", out);
    fputs("  /* Private loaded_here ownership only; plugin state and hooks remain. */\n"
          "  framepluginownership: method = .string\n    return ", out);
    quoted(out, rxop_frame_plugin_ownership_name(rxop_frame_plugin_ownership()));
    fputc('\n', out);
    fprintf(out,
            "  localqueuebound: method = .int\n    return %u\n"
            "  localqueueextra: method = .int\n    return %u\n"
            "  localprogramextent: method = .int\n    return %lu\n"
            "  localprogram: method = .binary\n    return LL_RXAS_LOCAL\n"
            "  opfactsslice: method = .binary\n"
            "    arg offset = .int, size = .int\n"
            "    slice = .binary; totalbytes = .int\n"
            "    if offset < 0 | size <= 0 then return slice\n"
            "    totalbytes = <blen>(LL_RXAS_OPFACTS)\n"
            "    if offset > totalbytes - size then return slice\n"
            "    assembler bresize slice,size\n"
            "    assembler bcopy slice,LL_RXAS_OPFACTS,offset\n"
            "    return slice\n"
            "  /* Fusion operand ordinals are one-based, like other SDK reads. */\n"
            "  comparebranch: method = .int\n"
            "    arg opcode = .int, branch = .int, column = 0\n"
            "    if opcode < 0 | opcode >= count() | column < 0 | column > 2 then return -1\n"
            "    selected = .int\n"
            "    if branch = %d then selected = 0\n"
            "    else if branch = %d then selected = 1\n"
            "    else return -1\n"
            "    return <at..i32>(opcode * 24 + selected * 12 + column * 4) LL_RXAS_FUSION\n",
            (unsigned int)OPTIMISER_TARGET_MAX_QUEUE_SIZE,
            (unsigned int)OPTIMISER_QUEUE_EXTRA_BUFFER_SIZE,
            (unsigned long)(8 + local_rule_count() * 8 + local_step_count() * 256),
            OP_BRT_ID_REG, OP_BRF_ID_REG);
    fputs("  /* Zero-based label operand; -1 is lexical ignored-signal skip. */\n"
          "  ignoredsuccessor: method = .int\n"
          "    arg opcode = .int\n"
          "    if opcode < 0 | opcode >= count() then return -2\n",out);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; opcode++) {
        int ignored_operand = rxop_ignored_successor_operand(opcode);
        if (ignored_operand >= 0)
            fprintf(out,"    if opcode = %d then return %d\n",opcode,ignored_operand);
    }
    fputs("    return -1\n",out);
    program_default_queries(out);
    write_failed = write_failed || ferror(out) || ferror(rows) || ferror(keys);
    if (close_catalog_data(rows, rows_path)) write_failed = 1;
    rows = NULL;
    if (close_catalog_data(keys, keys_path)) write_failed = 1;
    keys = NULL;
    if (fclose(out)) write_failed = 1;
    out = NULL;
    if (write_failed) {
        perror(temporary); goto cleanup;
    }
    if (replace_output(temporary, output)) {
        perror(output); goto cleanup;
    }
    temporary_owned = 0;
    result = 0;
    goto cleanup;

invalid_extent:
    fputs("invalid catalogue row or key extent\n", stderr);

cleanup:
    if (close_catalog_data(rows, rows_path)) result = 1;
    if (close_catalog_data(keys, keys_path)) result = 1;
    if (out && fclose(out)) result = 1;
    if (temporary_owned && remove(temporary)) perror(temporary);
    free(temporary);
    free(rows_path);
    free(keys_path);
    return result;
}
