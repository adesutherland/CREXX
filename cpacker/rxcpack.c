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

/*
 * rxcpack tool to convert rxbin files (or any binary file) into a c file
 * that can be linked to a C exe.
 *
 * This is based on the public domain bin2c by Serge Fukanchik.
 * See https://github.com/gwilymk/bin2c
 */

#include "crexx_build_identity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "platform.h"

#define NAME_BUFFER_SIZE 256
#define GLOBAL_SYMBOL "rx__pg"

static void help() {
    printf("cREXX rxcpack. Tool to convert rxbin files (or any binary file) into a c file\n"
                        "              that can be linked to a C exe\n"
                        "Version : %s\n"
                        "Usage   : rxcpack [options] input_file_1 input_file_2 ... input_file_n\n"
                        "                           (.rxbin is appended to input file names)\n"
                        "Options :\n"
                        "  -h                  Help Message\n"
                        "  -c                  Copyright & License Details\n"
                        "  -v, --version       Version\n"
                        "  -o output_file      C Output File (.c is appended unless --c-array output ends in .c/.h)\n"
                        "  --c-array symbol    Emit const 8-byte-aligned XIP byte array with custom symbol name\n", crexx_build_display);
}

static void license() {
    char *message =
            CREXX_LICENSE_TEXT "\n"
            "NOTE - This tool is based on the public domain bin2c by Serge Fukanchik.\n"
            "       See https://github.com/gwilymk/bin2c\n"
            "       Thank you Serge :-)\n";

    printf("%s",message);
}

static void error_and_exit(char* message) {
    fprintf(stderr, "ERROR: %s - try \"rxcpack -h\"\n", message);
    exit(2);
}

int main(int argc, char *argv[])
{
    char *buf;
    size_t i, file_size, j = 0, a;
    long file_size_long;
    char need_comma = 0;
    char n_input[NAME_BUFFER_SIZE], n_output[NAME_BUFFER_SIZE];
    FILE *f_input, *f_output;
    char *output_file_name = 0;
    const char *custom_symbol = 0;

    platform_install_signal_handlers();

    /* Parse arguments  */
    for (i = 1; i < (size_t)argc && argv[i][0] == '-'; i++) {
        const char *option = strcmp(argv[i], "--version") == 0 ? "-v" : argv[i];
        if (strcmp(option, "--c-array") == 0) {
            i++;
            if (i >= (size_t)argc || !argv[i][0]) {
                error_and_exit("Missing symbol name after --c-array");
            }
            custom_symbol = argv[i];
            continue;
        }
        if (strncmp(option, "--c-array=", 10) == 0) {
            if (!option[10]) {
                error_and_exit("Missing symbol name after --c-array=");
            }
            custom_symbol = option + 10;
            continue;
        }
        if (strlen(option) > 2) {
            error_and_exit("Invalid argument");
        }
        switch (toupper((unsigned char)option[1])) {
            case '-':
                break;

            case 'O': /* Output File */
                i++;
                if (i >= (size_t)argc) {
                    error_and_exit("Missing output file after -o");
                }
                output_file_name = argv[i];
                break;

            case 'V': /* Version */
                printf("%s\n", crexx_build_display);
                exit(0);

            case 'H': /* Help */
            case '?':
                help();
                exit(0);

            case 'C': /* License */
                license();
                exit(0);

            default:
                error_and_exit("Invalid argument");
        }
    }

    if (i == (size_t)argc) {
        error_and_exit("Missing input source file");
    }

    if (output_file_name) {
        size_t olen = strlen(output_file_name);
        if (custom_symbol && olen >= 2u &&
            (strcmp(output_file_name + olen - 2u, ".c") == 0 ||
             strcmp(output_file_name + olen - 2u, ".h") == 0)) {
            snprintf(n_output, NAME_BUFFER_SIZE, "%s", output_file_name);
        } else {
            snprintf(n_output, NAME_BUFFER_SIZE, "%s.c", output_file_name);
        }
    } else {
        snprintf(n_output, NAME_BUFFER_SIZE, "%s.c", argv[i]);
    }
    f_output = fopen(n_output, "w");
    if (f_output == NULL) {
        fprintf(stderr, "%s: can't open %s for writing\n", argv[0], n_output);
        return 2;
    }
    fprintf(f_output,
            "/* Auto-generated rxbin file(s) converted to an 8-byte-aligned C array - %s */\n\n"
            "#include <stddef.h>\n\n"
            "#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L\n"
            "#define RXCPACK_ALIGN8 _Alignas(8)\n"
            "#elif defined(__GNUC__) || defined(__clang__)\n"
            "#define RXCPACK_ALIGN8 __attribute__((aligned(8)))\n"
            "#elif defined(_MSC_VER)\n"
            "#define RXCPACK_ALIGN8 __declspec(align(8))\n"
            "#else\n"
            "#define RXCPACK_ALIGN8\n"
            "#endif\n\n",
            n_output);
    if (custom_symbol) {
        fprintf(f_output, "RXCPACK_ALIGN8 const unsigned char %s[] = {", custom_symbol);
    } else {
        fprintf(f_output, "RXCPACK_ALIGN8 char %s[] = {", GLOBAL_SYMBOL);
    }

    for (a = i; a < (size_t)argc; a++) {
        size_t alen = strlen(argv[a]);
        if (alen >= 6u && strcmp(argv[a] + alen - 6u, ".rxbin") == 0) {
            snprintf(n_input, NAME_BUFFER_SIZE, "%s", argv[a]);
        } else {
            snprintf(n_input, NAME_BUFFER_SIZE, "%s.rxbin", argv[a]);
        }
        f_input = fopen(n_input, "rb");
        if (f_input == NULL) {
            fprintf(stderr, "%s: can't open %s for reading\n", argv[0], n_input);
            return 2;
        }

        // Get the file length
        if (fseek(f_input, 0, SEEK_END) != 0) {
            fprintf(stderr, "%s: can't seek %s\n", argv[0], n_input);
            fclose(f_input);
            fclose(f_output);
            return 2;
        }
        file_size_long = ftell(f_input);
        if (file_size_long < 0) {
            fprintf(stderr, "%s: can't determine size of %s\n", argv[0], n_input);
            fclose(f_input);
            fclose(f_output);
            return 2;
        }
        file_size = (size_t)file_size_long;
        if (fseek(f_input, 0, SEEK_SET) != 0) {
            fprintf(stderr, "%s: can't rewind %s\n", argv[0], n_input);
            fclose(f_input);
            fclose(f_output);
            return 2;
        }

        buf = (char *) malloc(file_size ? file_size : 1);
        assert(buf);

        if (file_size && fread(buf, 1, file_size, f_input) != file_size) {
            fprintf(stderr, "%s: can't read %s\n", argv[0], n_input);
            free(buf);
            fclose(f_input);
            fclose(f_output);
            return 2;
        }
        fclose(f_input);

        for (i = 0; i < file_size; ++i) {
            if (need_comma) fprintf(f_output, ", ");
            else need_comma = 1;

            if ((j % 11) == 0) fprintf(f_output, "\n\t");
            fprintf(f_output, "0x%.2x", buf[i] & 0xff);

            j++;
        }
        free(buf);
    }

    fprintf(f_output, "\n};\n\n");
    if (custom_symbol) {
        fprintf(f_output, "const size_t %s_len = %zu;\n", custom_symbol, j);
        fprintf(f_output, "size_t %s_l = %zu;\n", custom_symbol, j);
    } else {
        fprintf(f_output, "size_t %s_l = %zu;\n", GLOBAL_SYMBOL, j);
    }
    fclose(f_output);

    return 0;
}
