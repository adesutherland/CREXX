/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * Compiler Context Definitions
 */

#ifndef CREXX_RXCP_CTX_H
#define CREXX_RXCP_CTX_H

#include "rxcp_types.h"
#include "rxcp_token.h"
#include "rxcp_ast.h"
#include "rxcp_sym.h"
#include "rxcp_import_report.h"
#include <stdint.h>
#include <time.h>

/* Walker Flags */
#define FLAG_VAL_TRANS   (1 << 0)
#define FLAG_VAL_SYM     (1 << 1)
#define FLAG_UTIL        (1 << 2)
#define FLAG_EXIT        (1 << 3)
#define FLAG_VAL_PLUGIN  (1 << 4)
#define FLAG_VAL_TYPE    (1 << 5)
#define FLAG_ORCH        (1 << 6)
#define FLAG_FUNC        (1 << 7)

/* Compiler Context Object */
struct Context {
    const struct RxcpFrontend *frontend; /* Explicit parser/mapper services. */
    struct pending_import_contracts *pending_import_contracts; /* Active binary metadata forward declarations. */
    struct Context *master_context; /* This points to the context of the file being compiled (rather than imported files* */
    int debug_mode;
    int stop_after_parse;
    char* location;
    char* file_name;
    char *initial_source_extension;
    char** import_locations;
    char import_locations_owns_buffer;
    char** source_import_locations;
    char source_import_locations_owns_buffer;
    char *import_resolution_report_path;
    RxcpImportReport *import_resolution_report;
    char executable_import_included;
    size_t executable_import_root_index;
    importable_file **importable_file_list;
    int import_discovery_error; /* errno of incomplete enumeration, never a usable list */
    unsigned char core_parse_metadata_loaded; /* Per-request immutable native declarations. */
    FILE *file_pointer;
    FILE *traceFile;
    char *buff_start;
    char *buff_end;
    char *top, *cursor, *marker, *ctxmarker, *linestart, *prev_linestart;
    char lexer_stem_mode; /* 1 if lexing a stem */
    char lexer_intrinsic_mode; /* 1 if lexing the head of an angle intrinsic */
    int line;
    int token_counter;
    Token* token_head;
    Token* token_tail;
    Token* current_clause_token;
    Token* current_parser_token;
    Token* next_parser_token;
    Token* syntax_error_clause_token;
    Token* syntax_error_token;
    ASTNode* ast;
    SourceNode* source_tree;
    SourceNode* source_free_list;
    SourceDiagnostic* source_diagnostics_list;
    SourceDiagnostic* source_diagnostics_free_list;
    ASTNode* work_ast;
    ASTNode* free_list;
    ASTNode* namespace;
    ASTNode* temp_node; /* Temporary node store to pass node between functions */
    Scope *current_scope;
    void *detached_scope_array; /* Context-owned scopes not reachable from the source scope tree */
    void* importable_function_tree;
    void* importable_class_tree;
    size_t importable_function_count;
    size_t importable_variable_count;
    size_t importable_class_count;
    char after_rewrite; /* To avoid duplicate processing / warnings after the compiler rewrites */
    uint32_t changed_flags; /* Bitmask used to see which walkers have made changes */
    /* Do we need to import _rxsysb */
    char need_rxsysb;
    char has_rxsysb;
    /* Source Options */
    char is_final_pass;
    char processedOptions;
    char source_has_options;
    char source_has_srcmap;
    char levelc_strict_classic; /* Leading OPTIONS STRICTC: runtime Classic transfer errors. */
    char levelc_routine_mode; /* Emit a typed, exposed Classic routine instead of main. */
    char levelc_lowered; /* The canonical tree originated as Classic Level C. */
    RexxLevel level;
    RexxLevel cli_level_override;
    RexxLevel cli_default_level;
    char comments_hash;
    char comments_dash;
    char comments_slash;
    char numeric_standard; /* 0 = common, 1 = classic - this is the mode in use */
    /* Language Options */
    char floats_decimal;
    char floats_binary;
    /* Options validation */
    char numeric_common;   /* Numeric options - used to check process numeric options specified */
    char numeric_classic;  /*                   these are set if explicitly specified           */
    char comments_slash_specified;   /* 1 - slash/no slash specified - for checking inconsistent options  */
    char comments_dash_specified;    /* 1 - dash/no dash specified - for checking inconsistent options   */
    char comments_hash_specified;    /* 1 - hash/no hash specified - for checking inconsistent options   */
    /* Plugins */
    void *decimal_plugin; /* Pointer to the decimal plugin */
    void *rxvml_bridge;   /* Pointer to the VM bridge */
    /* Optimiser Options */
    int optimise;
    int iterations;
    int in_factory;
    char in_exit_bridge;
    char disable_exits;
    char auto_import_rxas;
    char emit_autoload_hints;
    /* Contract-stub parsing validates declarations before the complete class
     * registry exists. Imported inline bodies are attached later, when the
     * stub enters a real consumer compilation context. */
    char defer_imported_inline_attachments;
    void *exit_registry; /* Pointer to the list of registered exits (primary and additional keywords) */
    void *exit_additional_keywords; /* Pointer to the list of all additional keywords across all exits */
    void *exit_helper_registry; /* Pointer to per-file helper definitions injected by exits */

    /* Recursion Guard for Imports */
    char** loading_files;
    size_t loading_files_count;

    /* Extra buffers to be freed with the context */
    char** extra_buffers;
    size_t extra_buffers_count;
    size_t *extra_buffer_lengths;

    /* CLI-injected imports for the primary source file */
    char** cli_import_names;
    size_t cli_import_count;

    /* Diagnostics list (collected from AST for safe emission) */
    void *diagnostics_list;

    /* Generated source to original source map for preprocessed input. */
    RxcpSrcMap *srcmap;

    /* Rebuildable typed control/data-flow overlay. It owns no AST, Symbol or
     * Scope object and is released before those objects. */
    RxcpFlowProgram *flow_program;
};

#include "rxcp_emit.h"

/*  Importable Functions and Variables */
struct imported_func {
    char *namespace;
    char *file_name;
    char *fqname;
    char *name;
    char *options;
    char *type;
    char *args;
    char *implementation;
    char *provider_id; /* Stable RXPA provider ID, or NULL for bytecode/legacy imports. */
    char *autoload_stem; /* Packaged RXBIN provider stem, or NULL for source/RXAS imports. */
    Context *context;
    char is_variable; /* 0=function, 1=global variable */
    char is_task_callable; /* Sealed Gate F callable contract. */
    char *error_state; /* Pointer to a constant string with error code (or null). Not malloced/freed */
    const char *error_field; /* Constant metadata field name for structured import diagnostics */
    const char *error_detail; /* Constant reason for structured import diagnostics */
    struct imported_func *duplicate;
};

/* Superseded parsed class contracts remain reachable by active recursive
 * import/validation frames.  Keep the Context and its shared file-name storage
 * together until the owning imported-class registry record is destroyed. */
struct retained_imported_class_context {
    Context *context;
    char *file_name;
    struct retained_imported_class_context *next;
};

/*  Importable Classes */
struct imported_class {
    char *namespace;
    char *file_name;
    char *fqname;
    char *name;
    Context *context; /* parsed import context providing the AST */
    ASTNode *contract_node; /* pointer into import AST for signature extraction */
    NodeType contract_type;
    char **implements_fqnames;
    size_t implements_count;
    struct retained_imported_class_context *retained_contexts;
};

/*  Importable Files */
struct importable_file {
    char *name;
    file_type type;
    char *location;
    char imported;
    char shadowed;
    char source_root;
    RexxLevel source_default_level;
    time_t mtime;
    char *namespace_name;
    char header_scanned;
    RxcpImportRootKind root_kind;
    size_t root_index;
};

/* RXC Main Function */
int rxcmain(int argc, char *argv[]);

/* functions to interface the lemon parser */
/* OPTIONS Parser */
void *Opts_Alloc(void *(*mallocProc)(size_t));
void Opts_(void *parser, int token, Token *minor, Context *context);
void Opts_Free(void *parser, void (*freeProc)(void*));
void Opts_Trace(FILE *stream, char *zPrefix);

/* Level B Parser */
void *RexxBAlloc(void *(*mallocProc)(size_t));
void RexxB(void *parser, int token, Token *minor, Context *context);
void RexxBFree(void *parser, void (*freeProc)(void*));
void RexxBTrace(FILE *stream, char *zPrefix);

/* Level C Parser */
void *RexxCAlloc(void *(*mallocProc)(size_t));
void RexxC(void *parser, int token, Token *minor, Context *context);
void RexxCFree(void *parser, void (*freeProc)(void*));
void RexxCTrace(FILE *stream, char *zPrefix);

/* Context Factory */
Context *cntx_f();
/* Set Context Buffer */
void cntx_buf(Context *context, char* buff_start, size_t bytes);
/* Free Context */
void fre_cntx(Context *context);

int rexbscan(Context* s);
int rexbpars(Context *context);
int rexcscan(Context* s);
int rexcpars(Context *context);
void rxcp_levelc_prepare_source_ast(Context *context);
ASTNode *rxcp_levelc_ast_error(Context *context,
                               const char *standard_code,
                               Token *token);
ASTNode *rxcp_levelc_ast_error_insert(Context *context,
                                      const char *standard_code,
                                      Token *token,
                                      const char *insert_name,
                                      const char *insert_value);
ASTNode *rxcp_levelc_ast_error_insert2(Context *context,
                                       const char *standard_code,
                                       Token *token,
                                       const char *insert_name1,
                                       const char *insert_value1,
                                       const char *insert_name2,
                                       const char *insert_value2);
ASTNode *rxcp_levelc_ast_error_token(Context *context,
                                     const char *standard_code,
                                     Token *token);
ASTNode *rxcp_levelc_add_error(ASTNode *node,
                               const char *standard_code,
                               const char *insert_name,
                               const char *insert_value);
ASTNode *rxcp_levelc_add_error2(ASTNode *node,
                                const char *standard_code,
                                const char *insert_name1,
                                const char *insert_value1,
                                const char *insert_name2,
                                const char *insert_value2);
int rxcp_levelc_run_fallback_diagnostics(Context *context);
int rxcp_levelc_validate_control_diagnostics(Context *context);
int rxcp_levelc_validate_recovered_syntax(Context *context);
int opt_scan(Context* s);
int opt_pars(Context *context);
int rxcp_scan_source_header(const char *location, const char *file_name, RexxLevel cli_default_level,
                            RexxLevel *level_out, char **namespace_out);
/* Encodes a string into a malloced buffer */
char* encdstrg(const char* string, size_t length);

/* Try and import an external function - return its symbol if successful */
Symbol *sym_imfn(Context *context, ASTNode *node);
/* Check if a function is importable - return 1 if it is a function, 0 otherwise */
int sym_is_imfn(Context *context, ASTNode *node);
/* Check if a symbol is an importable Variable - return 1 if it is, 0 otherwise */
int sym_is_glob_var(Context *context, ASTNode *node);
/* Check if a class is importable - return 1 if it is, 0 otherwise */
int sym_is_imcls(Context *context, ASTNode *node);
/* Try and import an external class - return its symbol if successful */
Symbol *sym_imcls(Context *context, ASTNode *node);
/* Try and import an external class by name - return its symbol if successful */
Symbol *ensure_class_imported(Context *context, const char *class_name, size_t class_name_length);
/* Exact fully-qualified dependency lookup for sealed imported inline bodies.
 * Unlike ordinary source lookup, this does not require the consumer source to
 * import the producer's dependency namespace independently. */
imported_func *rxcp_find_imported_function_exact(Context *context, const char *fqname);
/* Borrowed native factory records; caller owns the returned pointer array. */
dpa *rxcp_native_interface_factories(Context *context, const char *interface_name,
                                    const char *factory_suffix);
Symbol *ensure_function_imported_exact(Context *context,
                                       const char *fqname,
                                       size_t fqname_length);
int sym_is_interface_symbol(Symbol *symbol);
int sym_is_class_contract_symbol(Symbol *symbol);
int symbol_names_equivalent(Context *context, const char *left_name, const char *right_name);
int symbol_name_assignable_to(Context *context, const char *from_name, const char *to_name);
Symbol *find_unique_implementing_class(Context *context, Symbol *interface_symbol, int *candidate_count);
int rxcp_import_name_may_load_namespace(Context *context,
                                        const char *import_name,
                                        const char *namespace_name);
int rxcp_import_name_has_interface_provider(Context *context,
                                            const char *import_name,
                                            const char *interface_fqname);
int rxcp_import_namespace_has_interface_provider(Context *context,
                                                 const char *namespace_name,
                                                 const char *interface_fqname);

/* Set the type of a symbol from imported modules */
void sym_imva(Context *context, Symbol *symbol);

/* Print Unescaped*/
void prt_unex(FILE* output, const char *ptr, int len);

/* Validator AST Tree */
void rxcp_val(Context *context);
void rxcp_bvl(Context *context);

/* Diagnostic Stages */
typedef enum {
    STAGE_RAW,
    STAGE_FIXUP,
    STAGE_SYMBOLS,
    STAGE_FINAL
} DebugStage;

void rxcp_debug_header(const char *stage_name, int iteration);
void rxcp_print_ast_recursive(ASTNode *node, int indent);
void rxcp_print_symbol_table(Scope *scope, int depth);

/* Optimise AST Tree */
void optimise(Context *context);
void mark_const_args(Context *context);
/* Reuse the ordinary constant owner's RXAS operand-form check when a rewrite
 * introduces a constant after final assembler validation. */
int rxcp_constant_substitution_preserves_assembler_forms(Symbol *symbol,
                                                         ValueType replacement_type);

/* Prints errors and returns the number of errors in the AST Tree */
int prnterrs(Context *context);

/* Prints warnings and returns the number of warnings in the AST Tree */
int prntwars(Context *context);

/* Emit Assembler */
void emit(Context *context, FILE *output_file);

/* Internal search exposed function (used in sym module) */
int src_fqfu(Context *context, int only_namespace, char* name, imported_func **func);

/* printf - but returns a malloced buffer with the result */
char* mprintf(const char* format, ...);

/* imported_func factory - returns null if the function is not in an applicable namespace */
imported_func *rximpf_f(Context*  context, char* file_name, char *fqname, char *options, char *type, char *args,
                       char *implementation, char is_variable, char is_task_callable);

/* Free Func Tree and functions */
void fre_ftre(Context *context);

/* Free Class Tree and classes */
void fre_ctre(Context *context);

/* Free an imported_func */
void freimpfc(imported_func *func);

/* Get the list of importable files as a null terminated malloced array */
importable_file **rxfl_lst(Context *context);
const char *rxcp_importable_source_namespace(Context *context, importable_file *file);
int rxcp_importable_module_may_exist(Context *context, const char *namespace_name);

/* Internal project-driver dependency snapshot: zero means written/current. */
int rxcp_project_dependencies(Context *context, const char *path, int check);

/* free the list of importable files */
void rxfl_fre(importable_file **file_list);

/* Returns Argument definition from the ARG Node as a malloced string to be used in meta-data */
/* Node should be an ARG node else the program aborts */
char *meta_narg(ASTNode *node);

/* Static Linked Plugin Support */
struct static_linked_function {
    char *provider_id;
    char *name;
    char *option;
    char *type;
    char *args;
    struct static_linked_function *next;
};
struct static_linked_metadata {
    char *kind;
    char *symbol;
    char *option;
    char *type;
    char *interface_symbol;
    char *owner;
    char *member_kind;
    char *member;
    char *args;
    struct static_linked_metadata *next;
};
extern struct static_linked_function *static_linked_functions;
extern struct static_linked_metadata *static_linked_metadata;
void free_static_linked_functions();

#endif //CREXX_RXCP_CTX_H
