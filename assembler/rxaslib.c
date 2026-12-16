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

//
// Created by Adrian Sutherland on 09/08/2022.
//
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "rxas.h"
#include "rxasassm.h"
#include "rxbin.h"
#include "rxdefs.h"
#ifdef RXAS_BOOT
#include "rxas_boot.h"
#endif

/* Main Assembler Function
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->optimise
 *   scanner->file_name
 *   scanner->output_file_name
 *   scanner->location
 */
int rxasmble(Assembler_Context *scanner) {
    /* Opening and Assemble file */
    if (scanner->debug_mode) printf("Assembling %s\n", scanner->file_name);
    if (rxasinfl(scanner, has_any_extension(scanner->file_name))) return -1;

    /* Parse & Process */
    rxaspars(scanner);
    if (scanner->debug_mode) printf("Assembler Complete\n");

    /* Print Errors */
    rxasperr(scanner);

    /* Output rxbin */
    if (rxasoutf(scanner)) {
        rxasclrc(scanner);
        return -1;
    }

    /* That's it */
    if (scanner->debug_mode) printf("Assembling complete\n");

    rxasclrc(scanner);

    return 0;
}

/* Init Assembler Context from Buffer
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->optimise
 *   scanner->file_name (nominal)
 *   scanner->output_file_name
 *   scanner->location
 *   scanner->buff
 *   scanner->buff_end
 */
int rxasinbf(Assembler_Context *scanner) {
#ifndef RXAS_BOOT
    size_t optimiser_queue_count;
    size_t optimiser_queue_bytes;
#endif
    char detail[256];

    /* Initialize scanner */
    scanner->top = scanner->buff;
    scanner->cursor = scanner->buff;
    scanner->linestart = scanner->buff;
    scanner->line = 1;
    scanner->token_head = 0;
    scanner->token_tail = 0;
    scanner->synth_token_head = 0;
    scanner->token_counter = 0;
    scanner->error_tail = 0;
    scanner->severity = 0;
#ifdef RXAS_BOOT
    scanner->optimise = 0;
#else
    optimiser_queue_count = OPTIMISER_TARGET_MAX_QUEUE_SIZE +
                            OPTIMISER_QUEUE_EXTRA_BUFFER_SIZE;
    optimiser_queue_bytes = sizeof(instruction_queue) * optimiser_queue_count;
    scanner->optimiser_queue = calloc(optimiser_queue_count,
                                      sizeof(instruction_queue));
    if (!scanner->optimiser_queue) {
        snprintf(detail, sizeof(detail), "input=%s; queue_items=%llu",
                 scanner->file_name ? scanner->file_name : "(none)",
                 (unsigned long long)optimiser_queue_count);
        RX_PANIC_OOM("calloc rxas optimiser queue", optimiser_queue_bytes, detail);
    }
    scanner->optimiser_queue_items = 0;
    scanner->procedure_queue = 0;
    scanner->procedure_queue_items = 0;
    scanner->procedure_queue_capacity = 0;
    scanner->optimiser_counter = 0;
#endif

    scanner->binary.globals = 0;
    scanner->binary.const_size = 0;
    scanner->binary.inst_size = 0;

    scanner->inst_buffer_size = 1024;
    scanner->binary.binary = malloc(scanner->inst_buffer_size * sizeof(bin_code));
    if (!scanner->binary.binary) {
        snprintf(detail, sizeof(detail), "input=%s; inst_buffer=%llu",
                 scanner->file_name ? scanner->file_name : "(none)",
                 (unsigned long long)scanner->inst_buffer_size);
        RX_PANIC_OOM("malloc rxas instruction buffer",
                     scanner->inst_buffer_size * sizeof(bin_code), detail);
    }
    memset(scanner->binary.binary,0,scanner->inst_buffer_size * sizeof(bin_code));

    scanner->const_buffer_size = sizeof(unsigned char) * 1024;
    scanner->binary.const_pool = malloc(scanner->const_buffer_size);
    if (!scanner->binary.const_pool) {
        snprintf(detail, sizeof(detail), "input=%s; const_buffer=%llu",
                 scanner->file_name ? scanner->file_name : "(none)",
                 (unsigned long long)scanner->const_buffer_size);
        RX_PANIC_OOM("malloc rxas constant pool", scanner->const_buffer_size, detail);
    }
    memset(scanner->binary.const_pool,0,scanner->const_buffer_size);

    scanner->string_constants_tree = 0;
    scanner->decimal_constants_tree = 0;
    scanner->float_constants_tree = 0;
    scanner->binary_constants_tree = 0;
    scanner->constant_aliases_tree = 0;
    scanner->proc_constants_tree = 0;
    scanner->label_constants_tree = 0;
    scanner->extern_constants_tree = 0;
    scanner->jump_tables = 0;
    scanner->extern_regs = 0;
    scanner->current_proc_name = 0;
    scanner->last_label_token = 0;
    scanner->next_line_step_id = 0;
    scanner->last_line_file = 0;
    scanner->proc_head = -1;
    scanner->proc_tail = -1;
    scanner->expose_head = -1;
    scanner->expose_tail = -1;
    scanner->meta_head = -1;
    scanner->meta_tail = -1;

#ifndef RXAS_BOOT
    /* Create parser and set up tracing */
    scanner->parser = RxasmAlloc(malloc);
    if (!scanner->parser) {
        snprintf(detail, sizeof(detail), "input=%s",
                 scanner->file_name ? scanner->file_name : "(none)");
        RX_PANIC_OOM("malloc rxas parser", RX_OOM_UNKNOWN_SIZE, detail);
    }
#ifndef NDEBUG
    if (scanner->debug_mode && scanner->traceFile) RxasmTrace(scanner->traceFile, "parser >> ");
#endif
#endif
    return 0;
}

/* Init Assembler Context from File
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->optimise
 *   scanner->file_name (nominal)
 *   scanner->output_file_name
 *   scanner->location
 *
 *  file_name_includes_type_extension should be set to true if the filename in the Assembler_Context
 *  already has the ".rxas" extension (otherwise it is added)
 */
int rxasinfl(Assembler_Context *scanner, int file_name_includes_type_extension) {
    FILE *fp;
    size_t bytes;

    /* Open input file */
    if (file_name_includes_type_extension) fp = openfile(scanner->file_name, "", scanner->location, "r");
    else fp = openfile(scanner->file_name, "rxas", scanner->location, "r");
    if (fp == NULL) {
        if (!scanner->quiet) fprintf(stderr, "Can't open input file %s\n", scanner->file_name);
        return -1;
    }

    scanner->buff = file2buf(fp, &bytes);
    if (fclose(fp) != 0) {
        free(scanner->buff);
        scanner->buff = NULL;
    }
    if (scanner->buff == NULL) {
        if (!scanner->quiet) fprintf(stderr, "Can't read input file %s\n", scanner->file_name);
        return -1;
    }
    /* Pointer to the end of the buffer */
    scanner->buff_end = (char*) (((char*)scanner->buff) + bytes);

    return rxasinbf(scanner);
}

/* Parse & Process Assembler Function
 * Returns: scanner->severity
 * scanner has to have been initiated
 */
int rxaspars(Assembler_Context *scanner) {
    int token_type;
    Assembler_Token *token;
#ifdef RXAS_BOOT
    enum rxas_boot_section section = RXAS_HEADER;
    Assembler_Token *first = NULL;
#endif

    /* Parse & Process */
    while((token_type = rx_scan(scanner, scanner->buff_end))) {
        // Skip Scanner Errors
        if (token_type < 0) {
            rxaserrf(scanner, scanner->line, 0, 1, "Scanner Error");
            continue;
        }
        if (token_type == ERROR) {
            rxaserrf(scanner, scanner->line, 0, 1, "Illegal Character");
            continue;
        }
        if (scanner->debug_mode) printf("DEBUG: Token %d (%s) at line %zu\n", token_type, rxas_tpn(token_type), (size_t)scanner->line);
#ifdef RXAS_BOOT
        /* As in the generated parser, EOS supplies a final newline even
         * when the source lacks one. A physical blank line counts as a
         * procedure instruction. Recover at the next newline on error. */
        token = rxast_f(scanner, token_type == EOS ? NEWLINE : token_type);
        if (token_type == EOS) token->token_subtype = EOS;
        if (!first) first = token;
        if (token->token_type == NEWLINE) {
            rxas_boot_line(scanner, &section, first);
            first = NULL;
        }
        if (token_type == EOS) {
            if (section == RXAS_PROCEDURE_START)
                rxaserrf(scanner, 0, 0, 1, "Error unexpected parse failure (1)");
            break;
        }
#else
        // EOS Special Processing
        if(token_type == EOS) {
            // Send a NEWLINE
            token = rxast_f(scanner, NEWLINE);
            Rxasm(scanner->parser, NEWLINE, token, scanner);

            // Send EOS
            token = rxast_f(scanner, token_type);
            Rxasm(scanner->parser, token_type, token, scanner);

            // Send a null
            Rxasm(scanner->parser, 0, NULL, scanner);
            break;
        }
        // Setup and parse token
        token = rxast_f(scanner, token_type);
        Rxasm(scanner->parser, token_type, token, scanner);
#endif
    }

    /* Flush the Keyhole Optimiser Queue */
    flushopt(scanner);

    /* Backpatch and check references */
    backptch(scanner);

    return scanner->severity;
}

/* Output rxbin Function
 * Returns: 0 on success, otherwise an error
 * scanner has to have been initiated and parsed and scanner->output_file_name set
 */
int rxasoutf(Assembler_Context *scanner) {
    platform_output output;
    FILE *outFile;
    bin_space *pgm;
    module_file module;

    if (scanner->severity == 0) {
        /* Output File */
        char *effective_output_file_name = scanner->output_file_name;
        char *allocated_output_file_name = 0;
        if (effective_output_file_name == 0) {
            allocated_output_file_name = strip_rightmost_extension_if(scanner->file_name, "rxas");
            effective_output_file_name = allocated_output_file_name;
        }

        if (scanner->debug_mode) printf("Writing to %s\n", effective_output_file_name);

        outFile = platform_output_open(&output, effective_output_file_name, "rxbin", scanner->location);
        if (outFile == NULL) {
            fprintf(stderr, "Can't open output file: %s\n", effective_output_file_name);
            if (allocated_output_file_name) free(allocated_output_file_name);
            return -1;
        }

        init_module(&module);
        pgm = &(scanner->binary);
        module.header.name_size = strlen(scanner->file_name) + 1;
        module.header.description_size = strlen(scanner->file_name) + 1;
        module.header.instruction_size = pgm->inst_size;
        module.header.constant_size = pgm->const_size;
        module.header.globals = pgm->globals;
        module.header.meta_head  = scanner->meta_head;
        module.header.proc_head  = scanner->proc_head;
        module.header.expose_head  = scanner->expose_head;
        module.name = scanner->file_name;
        module.description = scanner->file_name;
        module.instructions = pgm->binary;
        module.constant = pgm->const_pool;
        if (write_module(&module,outFile) != 0) {
            fprintf(stderr, "Can't write RXBIN 008 output %s: %s\n",
                    effective_output_file_name,
                    rxbin_last_error() ? rxbin_last_error() : "unknown RXBIN error");
            platform_output_finish(&output, 0);
            if (allocated_output_file_name) free(allocated_output_file_name);
            return -1;
        }
        if (platform_output_finish(&output, 1) != 0) {
            fprintf(stderr, "Can't finish output file: %s\n", effective_output_file_name);
            if (allocated_output_file_name) free(allocated_output_file_name);
            return -1;
        }
        if (allocated_output_file_name) free(allocated_output_file_name);
    }
    else {
        fprintf(stderr, "Errors in assembler can't generate output file: %s\n", scanner->output_file_name);
        return -1;
    }

    return 0;
}

/* Clear and Free Assembler Context */
void rxasclrc(Assembler_Context *scanner) {
#ifndef RXAS_BOOT
    size_t i;
#endif
    /* Deallocate Binary */
    if (scanner->binary.binary) free(scanner->binary.binary);
    if (scanner->binary.const_pool) free(scanner->binary.const_pool);

#ifndef RXAS_BOOT
    /* Free Optimiser Queue */
    if (scanner->optimiser_queue) {
        for (i = 0; i < scanner->optimiser_queue_items; i++) {
            rxas_free_queue_item(&scanner->optimiser_queue[i]);
        }
        free(scanner->optimiser_queue);
    }
    if (scanner->procedure_queue) {
        for (i = 0; i < scanner->procedure_queue_items; i++) {
            rxas_free_queue_item(&scanner->procedure_queue[i]);
        }
        free(scanner->procedure_queue);
    }
#endif

    /* Free Assembler Work Data */
    freeasbl(scanner);

#ifndef RXAS_BOOT
    /* Deallocate parser */
    if (scanner->parser) RxasmFree(scanner->parser, free);
#endif

    /* Deallocate Tokens */
    rxasf_t(scanner);

    /* Deallocate Error */
    rxasfrer(scanner);

    /* Free Binary Buffer */
    if (scanner->buff) free(scanner->buff);

    /* Zero Context */
    memset(scanner, 0, sizeof(Assembler_Context));
}
