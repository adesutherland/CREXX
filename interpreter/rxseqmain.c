/* Offline analyser for dynamic RXSEQ instruction-window profiles. */

#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rxbin.h"
#include "rxdefs.h"
#include "rxseqfile.h"

typedef struct rxseq_profile_module {
    size_t id;
    uint64_t hash;
    size_t instruction_size;
    char *name;
    module_file *loaded;
} rxseq_profile_module;

typedef struct rxseq_site {
    size_t module_id;
    size_t start;
    uint64_t count;
} rxseq_site;

typedef struct rxseq_profile {
    unsigned int length;
    int overflowed;
    rxseq_profile_module *modules;
    size_t module_count;
    rxseq_site *sites;
    size_t site_count;
} rxseq_profile;

typedef struct rxseq_loaded_modules {
    module_file **items;
    size_t count;
    size_t capacity;
} rxseq_loaded_modules;

typedef struct rxseq_symbol {
    OperandType type;
    uint64_t value;
    size_t ordinal;
    char kind;
} rxseq_symbol;

typedef struct rxseq_candidate {
    char *pattern;
    char *mapping;
    char *example_module;
    size_t example_start;
    size_t symbols;
    uint64_t count;
    uint64_t sites;
    uint64_t modules;
    unsigned char *seen_modules;
} rxseq_candidate;

static const OpInfo rxseq_ops[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) \
    [OPCODE] = { #NAME, OPCODE, FMT, FLOW, FLAGS, DESC },
#include "rxops.h"
#undef X
};

static void rxseq_usage(FILE *out) {
    fprintf(out,
            "Usage: rxseq profile.rxseq module.rxbin [module2.rxbin ...] "
            "[--output candidates.csv]\n"
            "\n"
            "Reads a binary RXSEQ profile, verifies the exact modules, normalises register/constant "
            "reuse,\nclusters dynamic instruction sequences, and reports counts.\n");
}

static int rxseq_fail(const char *message, const char *detail) {
    fprintf(stderr, "ERROR: %s%s%s\n", message, detail ? ": " : "",
            detail ? detail : "");
    return 2;
}

static char *rxseq_strdup(const char *text) {
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    if (copy) memcpy(copy, text, size);
    return copy;
}

static int rxseq_read_profile(const char *path, rxseq_profile *profile) {
    FILE *file = fopen(path, "rb");
    unsigned char magic[8];
    uint32_t version, header_size, length, result, flags, reserved;
    uint64_t module_count, site_count;
    size_t i;
    if (!file) return rxseq_fail("cannot open RXSEQ profile", path);
    memset(profile, 0, sizeof(*profile));
    if (!rxseq_read_bytes(file, magic, sizeof(magic))) {
        fclose(file);
        return rxseq_fail("truncated RXSEQ header", path);
    }
    if (memcmp(magic, rxseq_file_magic, sizeof(magic)) != 0) {
        fclose(file);
        return rxseq_fail("invalid RXSEQ binary magic", path);
    }
    if (!rxseq_read_u32(file, &version) ||
            !rxseq_read_u32(file, &header_size) ||
            !rxseq_read_u32(file, &length) ||
            !rxseq_read_u32(file, &result) ||
            !rxseq_read_u32(file, &flags) ||
            !rxseq_read_u32(file, &reserved) ||
            !rxseq_read_u64(file, &module_count) ||
            !rxseq_read_u64(file, &site_count)) {
        fclose(file);
        return rxseq_fail("truncated RXSEQ header", path);
    }
    (void)result;
    if (version != RXSEQ_FORMAT_VERSION) {
        fclose(file);
        return rxseq_fail("unsupported RXSEQ binary version", path);
    }
    if (header_size != RXSEQ_HEADER_SIZE || reserved ||
            (flags & ~RXSEQ_FLAG_OVERFLOW) || length < 2 || length > 4) {
        fclose(file);
        return rxseq_fail("invalid RXSEQ binary header", path);
    }
    if (module_count > SIZE_MAX / sizeof(*profile->modules) ||
            site_count > SIZE_MAX / sizeof(*profile->sites)) {
        fclose(file);
        return rxseq_fail("RXSEQ record count is too large", path);
    }
    profile->length = length;
    profile->overflowed = (flags & RXSEQ_FLAG_OVERFLOW) != 0;
    profile->module_count = (size_t)module_count;
    profile->site_count = (size_t)site_count;
    profile->modules = calloc(profile->module_count, sizeof(*profile->modules));
    profile->sites = calloc(profile->site_count, sizeof(*profile->sites));
    if ((!profile->modules && profile->module_count) ||
            (!profile->sites && profile->site_count)) {
        fclose(file);
        return rxseq_fail("out of memory reading RXSEQ records", 0);
    }
    for (i = 0; i < profile->module_count; i++) {
        uint64_t id, hash, instruction_size, name_size;
        rxseq_profile_module *module = &profile->modules[i];
        if (!rxseq_read_varuint(file, &id) ||
                !rxseq_read_u64(file, &hash) ||
                !rxseq_read_varuint(file, &instruction_size) ||
                !rxseq_read_varuint(file, &name_size)) {
            fclose(file);
            return rxseq_fail("truncated RXSEQ module record", path);
        }
        if (id != (uint64_t)i + 1 || instruction_size > SIZE_MAX ||
                name_size > SIZE_MAX - 1 || name_size > UINT64_C(16777216)) {
            fclose(file);
            return rxseq_fail("invalid RXSEQ module record", path);
        }
        module->name = malloc((size_t)name_size + 1);
        if (!module->name) {
            fclose(file);
            return rxseq_fail("out of memory reading RXSEQ module name", 0);
        }
        if (!rxseq_read_bytes(file, module->name, (size_t)name_size)) {
            fclose(file);
            return rxseq_fail("truncated RXSEQ module name", path);
        }
        if (memchr(module->name, 0, (size_t)name_size)) {
            fclose(file);
            return rxseq_fail("invalid RXSEQ module name", path);
        }
        module->name[(size_t)name_size] = 0;
        module->id = (size_t)id;
        module->hash = hash;
        module->instruction_size = (size_t)instruction_size;
    }
    for (i = 0; i < profile->site_count; i++) {
        uint64_t module_id, start, count;
        rxseq_site *site = &profile->sites[i];
        if (!rxseq_read_varuint(file, &module_id) ||
                !rxseq_read_varuint(file, &start) ||
                !rxseq_read_varuint(file, &count)) {
            fclose(file);
            return rxseq_fail("truncated RXSEQ site record", path);
        }
        if (!module_id || module_id > module_count || start > SIZE_MAX ||
                !count ||
                start >= profile->modules[module_id - 1].instruction_size) {
            fclose(file);
            return rxseq_fail("invalid RXSEQ site record", path);
        }
        if (i && (module_id < profile->sites[i - 1].module_id ||
                (module_id == profile->sites[i - 1].module_id &&
                 start <= profile->sites[i - 1].start))) {
            fclose(file);
            return rxseq_fail("unordered or duplicate RXSEQ site record", path);
        }
        site->module_id = (size_t)module_id;
        site->start = (size_t)start;
        site->count = count;
    }
    if (fgetc(file) != EOF || ferror(file)) {
        fclose(file);
        return rxseq_fail("trailing or unreadable RXSEQ data", path);
    }
    if (fclose(file) != 0) {
        return rxseq_fail("failed while closing RXSEQ profile", path);
    }
    return 0;
}

static int rxseq_add_loaded(rxseq_loaded_modules *loaded, module_file *module) {
    if (loaded->count == loaded->capacity) {
        size_t capacity = loaded->capacity ? loaded->capacity * 2 : 16;
        module_file **items = realloc(loaded->items, capacity * sizeof(*items));
        if (!items) return 0;
        loaded->items = items;
        loaded->capacity = capacity;
    }
    loaded->items[loaded->count++] = module;
    return 1;
}

static int rxseq_load_file(const char *path, rxseq_loaded_modules *loaded) {
    FILE *file = fopen(path, "rb");
    int records = 0;
    if (!file) return rxseq_fail("cannot open RXBIN module", path);
    for (;;) {
        module_file *module = 0;
        int result = read_module(&module, file);
        if (result == 1) break;
        if (result != 0 || !module) {
            if (module) free_module(module);
            fclose(file);
            return rxseq_fail("cannot read RXBIN module", path);
        }
        if (!rxseq_add_loaded(loaded, module)) {
            free_module(module);
            fclose(file);
            return rxseq_fail("out of memory loading RXBIN modules", 0);
        }
        records++;
    }
    fclose(file);
    return records ? 0 : rxseq_fail("RXBIN file contains no modules", path);
}

static int rxseq_match_modules(rxseq_profile *profile,
                               rxseq_loaded_modules *loaded) {
    size_t i, j, matched = 0;
    for (i = 0; i < profile->module_count; i++) {
        rxseq_profile_module *expected = &profile->modules[i];
        int name_seen = 0;
        for (j = matched; j < loaded->count; j++) {
            module_file *actual = loaded->items[j];
            uint64_t hash;
            if (strcmp(expected->name, actual->name ? actual->name : "") != 0)
                continue;
            name_seen = 1;
            hash = rxseq_hash_module_file(actual);
            if (hash == expected->hash &&
                    actual->header.instruction_size == expected->instruction_size) {
                expected->loaded = actual;
                /* Consume each input exactly once without another ownership
                 * allocation. The free loop still owns the complete vector. */
                loaded->items[j] = loaded->items[matched];
                loaded->items[matched++] = actual;
                break;
            }
        }
        /* Version 1 has no native-kind bit. Runtime provider entries with no
         * instructions need no decoding input; their identity is unverified.
         * Final input coverage still requires every supplied module, even an
         * empty one, to find an exact entry elsewhere in the profile. */
        if (!expected->loaded && expected->instruction_size)
            return rxseq_fail(name_seen ? "module content hash mismatch" :
                                      "profiled module is missing",
                              expected->name);
    }
    if (matched != loaded->count)
        return rxseq_fail("input module was not profiled",
                          loaded->items[matched]->name);
    return 0;
}

static uint64_t rxseq_operand_value(const bin_code *operand, OperandType type) {
    switch (type) {
        case OP_INT: return (uint64_t)operand->iconst;
        case OP_CHAR: return (uint64_t)(unsigned char)operand->cconst;
        default: return (uint64_t)operand->index;
    }
}

static const char *rxseq_operand_type_name(OperandType type) {
    switch (type) {
        case OP_ID: return "label";
        case OP_FUNC: return "func";
        case OP_INT: return "int";
        case OP_FLOAT: return "float";
        case OP_CHAR: return "char";
        case OP_STRING: return "string";
        case OP_DECIMAL: return "decimal";
        case OP_BINARY: return "binary";
        default: return "operand";
    }
}

static int rxseq_symbol_for(rxseq_symbol **symbols,
                            size_t *symbol_count,
                            size_t *symbol_capacity,
                            size_t *register_count,
                            size_t *constant_count,
                            OperandType type,
                            uint64_t value,
                            size_t *symbol_out) {
    size_t i;
    char kind = type == OP_REG ? 'r' : 'c';
    for (i = 0; i < *symbol_count; i++) {
        if ((*symbols)[i].type == type && (*symbols)[i].value == value) {
            *symbol_out = i;
            return 1;
        }
    }
    if (*symbol_count == *symbol_capacity) {
        size_t capacity = *symbol_capacity ? *symbol_capacity * 2 : 16;
        rxseq_symbol *replacement;
        if (capacity < *symbol_capacity || capacity > SIZE_MAX / sizeof(*replacement)) return 0;
        replacement = realloc(*symbols, capacity * sizeof(*replacement));
        if (!replacement) return 0;
        *symbols = replacement;
        *symbol_capacity = capacity;
    }
    i = (*symbol_count)++;
    (*symbols)[i].type = type;
    (*symbols)[i].value = value;
    (*symbols)[i].kind = kind;
    (*symbols)[i].ordinal = kind == 'r' ? ++(*register_count) : ++(*constant_count);
    *symbol_out = i;
    return 1;
}

typedef struct rxseq_text {
    char *data;
    size_t used;
    size_t capacity;
} rxseq_text;

static int rxseq_append(rxseq_text *text, const char *format, ...) {
    int written;
    va_list args;
    va_list measure;
    size_t required;

    va_start(args, format);
    va_copy(measure, args);
    written = vsnprintf(0, 0, format, measure);
    va_end(measure);
    if (written < 0 || (size_t)written > SIZE_MAX - text->used - 1) {
        va_end(args);
        return 0;
    }
    required = text->used + (size_t)written + 1;
    if (required > text->capacity) {
        size_t capacity = text->capacity ? text->capacity : 128;
        char *replacement;
        while (capacity < required) {
            if (capacity > SIZE_MAX / 2) {
                capacity = required;
                break;
            }
            capacity *= 2;
        }
        replacement = realloc(text->data, capacity);
        if (!replacement) {
            va_end(args);
            return 0;
        }
        text->data = replacement;
        text->capacity = capacity;
    }
    vsnprintf(text->data + text->used, text->capacity - text->used, format, args);
    va_end(args);
    text->used += (size_t)written;
    return 1;
}

static int rxseq_describe_site(const rxseq_profile *profile,
                               const rxseq_site *site,
                               char **pattern_out,
                               char **mapping_out,
                               size_t *symbol_count_out) {
    const rxseq_profile_module *profile_module = &profile->modules[site->module_id - 1];
    const module_file *module = profile_module->loaded;
    const bin_code *binary;
    size_t index = site->start;
    rxseq_text pattern = {0};
    rxseq_text mapping = {0};
    rxseq_symbol *symbols = 0;
    size_t symbol_count = 0, symbol_capacity = 0;
    size_t register_count = 0, constant_count = 0;
    unsigned int instruction_number;

    *pattern_out = 0;
    *mapping_out = 0;
    if (!module || !profile_module->instruction_size) return 0;
    binary = (const bin_code *)module->instructions;
    for (instruction_number = 0; instruction_number < profile->length;
            instruction_number++) {
        int opcode;
        int encoded_operand_count;
        size_t operand_count;
        size_t operand;
        const OpInfo *info;
        if (index >= module->header.instruction_size) goto fail;
        opcode = binary[index].instruction.opcode;
        encoded_operand_count = binary[index].instruction.no_ops;
        if (encoded_operand_count < 0) goto fail;
        operand_count = (size_t)encoded_operand_count;
        if (opcode < 0 || opcode >= OP_MAX_INSTRUCTIONS ||
                !rxseq_ops[opcode].mnemonic ||
                index + (size_t)operand_count >=
                    module->header.instruction_size)
            goto fail;
        info = &rxseq_ops[opcode];
        if (rxop_format_operand_count(info->format) != operand_count)
            goto fail;
        if (instruction_number && !rxseq_append(&pattern, " | ")) goto fail;
        if (!rxseq_append(&pattern, "%s(", info->mnemonic)) goto fail;
        for (operand = 0; operand < operand_count; operand++) {
            size_t symbol;
            if (!rxseq_symbol_for(&symbols, &symbol_count, &symbol_capacity,
                    &register_count, &constant_count,
                    rxop_format_operand_type(info->format, operand),
                    rxseq_operand_value(&binary[index + operand + 1],
                                        rxop_format_operand_type(info->format, operand)),
                    &symbol)) goto fail;
            if (operand && !rxseq_append(&pattern, ",")) goto fail;
            if (!rxseq_append(&pattern, "%c%zu",
                              symbols[symbol].kind, symbols[symbol].ordinal)) goto fail;
        }
        if (!rxseq_append(&pattern, ")")) goto fail;
        index += operand_count + 1;
    }
    {
        size_t i;
        for (i = 0; i < symbol_count; i++) {
            if (i && !rxseq_append(&mapping, ";")) goto fail;
            if (symbols[i].kind == 'r') {
                if (!rxseq_append(&mapping, "r%zu=R%" PRIu64,
                                  symbols[i].ordinal, symbols[i].value)) goto fail;
            } else {
                if (symbols[i].type == OP_INT) {
                    if (!rxseq_append(&mapping, "c%zu=int:%" PRId64,
                                      symbols[i].ordinal,
                                      (int64_t)symbols[i].value)) goto fail;
                } else if (!rxseq_append(&mapping, "c%zu=%s@%" PRIu64,
                        symbols[i].ordinal,
                        rxseq_operand_type_name(symbols[i].type),
                        symbols[i].value)) {
                    goto fail;
                }
            }
        }
    }
    if (!pattern.data && !rxseq_append(&pattern, "")) goto fail;
    if (!mapping.data && !rxseq_append(&mapping, "")) goto fail;
    *pattern_out = pattern.data;
    *mapping_out = mapping.data;
    *symbol_count_out = symbol_count;
    free(symbols);
    return 1;

fail:
    free(pattern.data);
    free(mapping.data);
    free(symbols);
    return 0;
}

static int rxseq_add_candidate(rxseq_candidate **items,
                               size_t *count,
                               size_t *capacity,
                               const rxseq_profile *profile,
                               const rxseq_site *site,
                               const char *pattern,
                               const char *mapping,
                               size_t symbols) {
    size_t i;
    rxseq_candidate *candidate = 0;
    for (i = 0; i < *count; i++) {
        if (strcmp((*items)[i].pattern, pattern) == 0) {
            candidate = &(*items)[i];
            break;
        }
    }
    if (!candidate) {
        if (*count == *capacity) {
            size_t next_capacity = *capacity ? *capacity * 2 : 64;
            rxseq_candidate *next = realloc(*items,
                    next_capacity * sizeof(*next));
            if (!next) return 0;
            *items = next;
            *capacity = next_capacity;
        }
        candidate = &(*items)[(*count)++];
        memset(candidate, 0, sizeof(*candidate));
        candidate->pattern = rxseq_strdup(pattern);
        candidate->mapping = rxseq_strdup(mapping);
        candidate->example_module = rxseq_strdup(
                profile->modules[site->module_id - 1].name);
        candidate->seen_modules = calloc(profile->module_count, 1);
        candidate->example_start = site->start;
        candidate->symbols = symbols;
        if (!candidate->pattern || !candidate->mapping ||
                !candidate->example_module || !candidate->seen_modules)
            return 0;
    }
    if (UINT64_MAX - candidate->count < site->count)
        candidate->count = UINT64_MAX;
    else candidate->count += site->count;
    candidate->sites++;
    if (!candidate->seen_modules[site->module_id - 1]) {
        candidate->seen_modules[site->module_id - 1] = 1;
        candidate->modules++;
    }
    return 1;
}

static int rxseq_candidate_compare(const void *left, const void *right) {
    const rxseq_candidate *a = left;
    const rxseq_candidate *b = right;
    if (a->count < b->count) return 1;
    if (a->count > b->count) return -1;
    return strcmp(a->pattern, b->pattern);
}

static int rxseq_csv_path(const char *path) {
    size_t length;
    if (!path) return 0;
    length = strlen(path);
    return length >= 4 && path[length - 4] == '.' &&
            tolower((unsigned char)path[length - 3]) == 'c' &&
            tolower((unsigned char)path[length - 2]) == 's' &&
            tolower((unsigned char)path[length - 1]) == 'v';
}

static void rxseq_csv_text(FILE *out, const char *text) {
    const char *p;
    fputc('"', out);
    for (p = text; *p; p++) {
        if (*p == '"') fputc('"', out);
        fputc(*p, out);
    }
    fputc('"', out);
}

static void rxseq_write_report(FILE *out,
                               const rxseq_profile *profile,
                               const rxseq_candidate *candidates,
                               size_t count,
                               int csv) {
    size_t i;
    if (csv) {
        fprintf(out, "rank,count,sites,modules,symbols,status,pattern,mapping,example_module,example_start\n");
        for (i = 0; i < count; i++) {
            const rxseq_candidate *candidate = &candidates[i];
            fprintf(out, "%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%zu,%s,",
                    i + 1, candidate->count, candidate->sites,
                    candidate->modules, candidate->symbols,
                    "candidate");
            rxseq_csv_text(out, candidate->pattern);
            fputc(',', out);
            rxseq_csv_text(out, candidate->mapping);
            fputc(',', out);
            rxseq_csv_text(out, candidate->example_module);
            fprintf(out, ",%zu\n", candidate->example_start);
        }
    } else {
        fprintf(out, "RXSEQ CANDIDATES length=%u clusters=%zu sites=%zu overflow=%s\n",
                profile->length, count, profile->site_count,
                profile->overflowed ? "yes" : "no");
        fprintf(out, "Count       Sites Modules Args Status          Pattern\n");
        for (i = 0; i < count; i++) {
            const rxseq_candidate *candidate = &candidates[i];
            fprintf(out, "%-11" PRIu64 " %-5" PRIu64 " %-7" PRIu64
                    " %-4zu %-15s %s\n",
                    candidate->count, candidate->sites, candidate->modules,
                    candidate->symbols,
                    "candidate",
                    candidate->pattern);
            fprintf(out, "  mapping: %s; example: %s@%zu\n",
                    candidate->mapping, candidate->example_module,
                    candidate->example_start);
        }
    }
}

static void rxseq_free_all(rxseq_profile *profile,
                           rxseq_loaded_modules *loaded,
                           rxseq_candidate *candidates,
                           size_t candidate_count) {
    size_t i;
    for (i = 0; i < candidate_count; i++) {
        free(candidates[i].pattern);
        free(candidates[i].mapping);
        free(candidates[i].example_module);
        free(candidates[i].seen_modules);
    }
    free(candidates);
    for (i = 0; i < loaded->count; i++) free_module(loaded->items[i]);
    free(loaded->items);
    for (i = 0; i < profile->module_count; i++) free(profile->modules[i].name);
    free(profile->modules);
    free(profile->sites);
}

int main(int argc, char **argv) {
    const char *profile_path = 0;
    const char *output_path = 0;
    const char **module_paths;
    size_t module_path_count = 0;
    rxseq_profile profile;
    rxseq_loaded_modules loaded = {0};
    rxseq_candidate *candidates = 0;
    size_t candidate_count = 0, candidate_capacity = 0;
    FILE *out = stdout;
    int rc = 0;
    int i;
    memset(&profile, 0, sizeof(profile));
    module_paths = calloc((size_t)argc, sizeof(*module_paths));
    if (!module_paths) return rxseq_fail("out of memory parsing arguments", 0);
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            rxseq_usage(stdout);
            free(module_paths);
            return 0;
        }
        if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc || !argv[i][0]) {
                free(module_paths);
                return rxseq_fail("missing filename after --output", 0);
            }
            output_path = argv[i];
        } else if (strncmp(argv[i], "--output=", 9) == 0) {
            if (!argv[i][9]) {
                free(module_paths);
                return rxseq_fail("missing filename after --output=", 0);
            }
            output_path = argv[i] + 9;
        } else if (argv[i][0] == '-') {
            free(module_paths);
            return rxseq_fail("unknown option", argv[i]);
        } else if (!profile_path) {
            profile_path = argv[i];
        } else {
            module_paths[module_path_count++] = argv[i];
        }
    }
    if (!profile_path || !module_path_count) {
        rxseq_usage(stderr);
        free(module_paths);
        return 2;
    }
    rc = rxseq_read_profile(profile_path, &profile);
    for (i = 0; !rc && (size_t)i < module_path_count; i++)
        rc = rxseq_load_file(module_paths[i], &loaded);
    if (!rc) rc = rxseq_match_modules(&profile, &loaded);
    if (!rc) {
        size_t site_index;
        for (site_index = 0; site_index < profile.site_count; site_index++) {
            char *pattern = 0;
            char *mapping = 0;
            size_t symbols = 0;
            const rxseq_site *site = &profile.sites[site_index];
            if (!rxseq_describe_site(&profile, site, &pattern, &mapping, &symbols)) {
                rc = rxseq_fail("profile site does not decode as a sequential window",
                                profile.modules[site->module_id - 1].name);
                break;
            }
            if (!rxseq_add_candidate(&candidates, &candidate_count,
                    &candidate_capacity, &profile, site, pattern, mapping,
                    symbols)) {
                free(pattern);
                free(mapping);
                rc = rxseq_fail("out of memory clustering RXSEQ sites", 0);
                break;
            }
            free(pattern);
            free(mapping);
        }
    }
    if (!rc) {
        qsort(candidates, candidate_count, sizeof(*candidates),
              rxseq_candidate_compare);
        if (output_path) {
            out = fopen(output_path, "w");
            if (!out) rc = rxseq_fail("cannot open candidate output", output_path);
        }
        if (!rc) {
            rxseq_write_report(out, &profile, candidates, candidate_count,
                               rxseq_csv_path(output_path));
            if (out != stdout && fclose(out) != 0)
                rc = rxseq_fail("failed while closing candidate output", output_path);
        }
    }
    rxseq_free_all(&profile, &loaded, candidates, candidate_count);
    free(module_paths);
    return rc;
}
