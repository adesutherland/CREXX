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

/* REXX Assembler Header */
#ifndef CREXX_RXSA_H
#define CREXX_RXSA_H

#include <stddef.h>
#include <stdio.h>
#include "platform.h"
#include "rxbin.h"

typedef struct Assembler_Token Assembler_Token;
typedef struct Assembler_Error Assembler_Error;
struct avl_tree_node;

typedef struct Assembler_Context {
    char *file_name;
    char *output_file_name;
    char *location;
    char *buff;
    char *buff_end;
    char *top, *cursor, *linestart;
    int optimise; /* Source compatibility. Native assembly emits directly. */
    int line;
    int token_counter;
    Assembler_Token* token_head;
    Assembler_Token* token_tail;
    Assembler_Token* synth_token_head;
    Assembler_Error* error_tail;
    int severity;
    bin_space binary;
    size_t inst_buffer_size;
    size_t const_buffer_size;
    int current_locals;
    int proc_head; /* int because we need -1 */
    int proc_tail;
    int expose_head;
    int expose_tail;
    int meta_head;
    int meta_tail;
    struct avl_tree_node *string_constants_tree;
    struct avl_tree_node *decimal_constants_tree;
    struct avl_tree_node *float_constants_tree;
    struct avl_tree_node *binary_constants_tree;
    struct avl_tree_node *constant_aliases_tree;
    struct avl_tree_node *proc_constants_tree;
    struct avl_tree_node *label_constants_tree;
    struct avl_tree_node *extern_constants_tree;
    struct rxas_jump_table *jump_tables;
    char *extern_regs;
    char *current_proc_name;
    FILE *traceFile;
    int debug_mode;
    int quiet;
    Assembler_Token *last_label_token;
    uint32_t next_line_step_id;
    Assembler_Token *last_line_file;
} Assembler_Context;

/* Assembler_Token Functions */
struct Assembler_Token {
    int token_type;
    int token_number;
    int token_subtype;
    Assembler_Token *token_next;
    Assembler_Token *token_prev;
    size_t line, column, length;
    char* token_source;
    char synthetic;
    union {
        rxinteger integer;
        unsigned char string[1]; // Stores the string, binary (as hex) or decimal (as a string)
        unsigned char character;
        double real;
        void *pointer;
    } token_value;
};

/* Token Factory */
Assembler_Token* rxast_f(Assembler_Context* context, int type);

/* Free Token */
void rxasf_t(Assembler_Context* context);

/* Print Token */
void rxasp_t(Assembler_Token* token);

/* Get Assembler_Token Type Name */
const char* rxas_tpn(int type);

Assembler_Token* rxas_tint(Assembler_Context* context, Assembler_Token *from_token, rxinteger value);
Assembler_Token* rxas_tstr(Assembler_Context* context, Assembler_Token *from_token, const char *str);

/* Scanner */
int rx_scan(Assembler_Context* s, char *buff_end);

/* Error Functions */
#define MAX_ERROR_LENGTH 250
struct Assembler_Error {
    int line;
    int column;
    int severity;
    char message[MAX_ERROR_LENGTH];
    Assembler_Error *prev_error;
    Assembler_Error *next_error;
};

/* Error Factory */
Assembler_Error* rxaserrf(Assembler_Context* context, int line, int column,
                          int severity, char *message);
/* Print Error */
void rxasperr(Assembler_Context* context);

/* Free Error */
void rxasfrer(Assembler_Context* context);

/* Add Error after a token */
void rxaseaft(Assembler_Context* context, Assembler_Token* after_token, char* message);

/* Add Error at a token */
void rxaserat(Assembler_Context* context, Assembler_Token* after_token, char* message);

/* Main Assembler Function
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->file_name
 *   scanner->output_file_name
 *   scanner->location
 */
int rxasmble(Assembler_Context *scanner);

/* Init Assembler Context from Buffer
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->file_name (nominal)
 *   scanner->output_file_name
 *   scanner->location
 *   scanner->buff
 *   scanner->buff_end
 */
int rxasinbf(Assembler_Context *scanner);

/* Init Assembler Context from File
 * Returns: 0 on success, -1 on an error
 * scanner should be clear with the following set:
 *   scanner->debug_mode
 *   scanner->traceFile
 *   scanner->file_name (nominal)
 *   scanner->output_file_name
 *   scanner->location
 *
 *  file_name_includes_type_extension should be set to true if the filename in the Assmebler_Context
 *  already has the ".rxas" extention (otherwise it is added)
*/
int rxasinfl(Assembler_Context *scanner, int file_name_includes_type_extension);

/* Parse & Process Assembler Function
 * Returns: scanner->severity
 * scanner has to have been initiated
 */
int rxaspars(Assembler_Context *scanner);

/* Output rxbin Function
 * Returns: 0 on success, otherwise an error
 * scanner has to have been initiated and parsed and scanner->output_file_name set
 */
int rxasoutf(Assembler_Context *scanner);

/* Clear and Free Assembler Context */
void rxasclrc(Assembler_Context *scanner);

#endif //CREXX_RXSA_H
