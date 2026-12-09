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
 * rxvmplugin.h
 *
 * This file defines the plugin framework for the CREXX VM. It is used to define the plugin interface for the VM.
 *
 * Created by Adrian Sutherland on 15/09/2024.
 */
#ifndef CREXX_RXVMPLUGIN_H
#define CREXX_RXVMPLUGIN_H

#include "rxvalue.h" /* For register `value` */
#include "rxsignal.h"

/* Enum for the different types of plugins */
typedef enum rxvm_plugin_type {
    RXVM_PLUGIN_UNDEFINED = 0, // Undefined Plugin Type
    RXVM_PLUGIN_DECIMAL = 1, // Decimal Plugin
    RXVM_PLUGIN_UNICODE = 2, // Unicode Plugin
    RXVM_PLUGIN_MAX = 3 // Maximum value for the enum
} rxvm_plugin_type;

/* Base information block for all rxvm plugins - this is extended for each plugin type */
typedef struct rxvm_plugin rxvm_plugin;
struct rxvm_plugin {
    rxvm_plugin_type type; // Type of the plugin
    char *name; // Name of the plugin
    char *version; // Version of the plugin
    char *description; // Description of the plugin

    int signal_number; // Signal number of last operation
    char *signal_string; // Signal string (this is a pointer to a static buffer or NULL)

    void *private_context; // Private context for the plugin
    void (*free)(rxvm_plugin *plugin); // Function to free the plugin
    int (*set_option)(rxvm_plugin *plugin, char *option, char *value); // Function to set an option for the plugin
    int (*get_option)(rxvm_plugin *plugin, char *option, char **value); // Function to get an option for the plugin
};

/* Information block for rxvmplugin plugins with all the function pointers for rxvmplugin maths operations  */
typedef struct decplugin decplugin;
struct decplugin {
    rxvm_plugin base; // Base plugin information
    /* Host-owned read-only numeric values. Its address has no provider-visible
     * identity; synchronization must not retain it in another location. */
    numeric_context *num_context;

    // Functions provided by the framework
    // Function number_to_simple_format as defined in rxvmplugin_framework.h
    void (*number_to_simple_format)(const char *input, char *output);
    // Function to create formated output from coefficient and exponent values
    void (*format_number_components)(numeric_context* num_context, value *coefficient_value, value *exponent_value, value *formatted_output_value);
    /* Tightly coupled host service: allocate/resize the co-allocated decimal
     * header and payload in the register owner's allocator family. */
    void *(*reserve_decimal)(value *number, size_t size);
    /* Host-owned temporary value services keep plugin-created string sidecars
     * in the same allocator family as VM registers. */
    void *(*reserve_string)(value *string, size_t size);
    void (*release_value_storage)(value *value_storage);

    // Functions provided by the plugin
    /* ABI 3: update only private cached effective numeric values, using the
     * documented defaults for a null context. Non-signalling and non-reentrant:
     * total for valid contexts; no allocation/resource operations, I/O,
     * abnormal exit, diagnostics, VM/native/host callbacks, register/value access,
     * context mutation, pointer-identity observation or visible call count/order.
     * Other decimal operations preserve the synchronized effective configuration
     * between sync calls, including after temporary internal adjustments.
     * The host may omit a sync when effective numeric settings are unchanged. */
    void (*syncNumericContext)(decplugin *plugin);
    size_t (*getDigits)(decplugin *plugin); // Get the number of digits in the rxvmplugin context (maybe smaller than num_context->digits)
    /* Size a conversion buffer for both the active context and, when supplied,
     * the stored value. Values can legitimately cross a numeric-context
     * boundary with more digits than the callee's current precision. */
    size_t (*getRequiredStringSize)(decplugin *plugin, const value *number);
    void (*decimalFromString)(decplugin *plugin, value *result, const char *input); // Convert a string to a rxvmplugin number
    void (*decimalToString)(decplugin *plugin, const value *input, char *result); // Convert a rxvmplugin number to a string
    /* Total for every rxinteger; clears stale plugin diagnostics. Allocation
     * failure follows the VM panic-on-OOM convention. */
    void (*decimalFromInt)(decplugin *plugin, value *result, const rxinteger input);
    void (*decimalToInt)(decplugin *plugin, const value *input, rxinteger *result); // Convert a rxvmplugin number to an int
    void (*decimalFromDouble)(decplugin *plugin, value *result, const double input); // Convert a double to a rxvmplugin number
    void (*decimalToDouble)(decplugin *plugin, const value *input, double *result); // Convert a rxvmplugin number to a double
    void (*decimalExtract)(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal); // Extract the decimal components from a float

    void (*decimalAdd)(decplugin *plugin, value *result, const value *op1, const value *op2); // Add two rxvmplugin numbers
    void (*decimalSub)(decplugin *plugin, value *result, const value *op1, const value *op2); // Subtract two rxvmplugin numbers
    void (*decimalMul)(decplugin *plugin, value *result, const value *op1, const value *op2); // Multiply two rxvmplugin numbers
    void (*decimalDiv)(decplugin *plugin, value *result, const value *op1, const value *op2); // Divide two rxvmplugin numbers
    void (*decimalPow)(decplugin *plugin, value *result, const value *op1, const value *op2); // Raise one rxvmplugin number to the power of another
    void (*decimalNeg)(decplugin *plugin, value *result, const value *op1); // Negate a rxvmplugin number
    int (*decimalCompare)(decplugin *plugin, const value *op1, const value *op2); // Compare two rxvmplugin numbers
    int (*decimalCompareString)(decplugin *plugin, const value *op1, const char *op2); // Compare an rxvmplugin number to a string representation of a number
    int (*decimalIsZero)(decplugin *plugin, const value *op1); // Check if a rxvmplugin number is zero
    void (*decimalTruncate)(decplugin *plugin, value *result, const value *op1); // Truncate a rxvmplugin number to an integer value
    void (*decimalRound)(decplugin *plugin, value *result, const value *op1); // Round a rxvmplugin number to the nearest integer
};

/* Information block for unicode plugins */
typedef struct uniplugin uniplugin;
struct uniplugin {
    rxvm_plugin base; // Base plugin information

    /* Break functions */
    void (*unicodeGraphemeBreak)(uniplugin *plugin, value *result, const value *string); // Grapheme break
    void (*unicodeWordBreak)(uniplugin *plugin, value *result, const value *string); // Word break
    void (*unicodeSentenceBreak)(uniplugin *plugin, value *result, const value *string); // Sentence break

    /* Grapheme Type */
    void (*unicodeIsAlpha)(uniplugin *plugin, value *result, const value *string); // Check if a string is alphabetic
    void (*unicodeIsDigit)(uniplugin *plugin, value *result, const value *string); // Check if a string is numeric
    void (*unicodeIsSpace)(uniplugin *plugin, value *result, const value *string); // Check if a string is whitespace
    void (*unicodeIsPrint)(uniplugin *plugin, value *result, const value *string); // Check if a string is printable
    void (*unicodeIsUpper)(uniplugin *plugin, value *result, const value *string); // Check if a string is uppercase
    void (*unicodeIsLower)(uniplugin *plugin, value *result, const value *string); // Check if a string is lowercase

    /* Normalization functions */
    void (*unicodeNFC)(uniplugin *plugin, value *result, const value *string); // Normalize a string to NFC
    void (*unicodeNFD)(uniplugin *plugin, value *result, const value *string); // Normalize a string to NFD
    void (*unicodeNFKC)(uniplugin *plugin, value *result, const value *string); // Normalize a string to NFKC
    void (*unicodeNFKD)(uniplugin *plugin, value *result, const value *string); // Normalize a string to NFKD

    /* Conversion functions */
    void (*unicodeToUpper)(uniplugin *plugin, value *result, const value *string); // Convert a string to uppercase
    void (*unicodeToLower)(uniplugin *plugin, value *result, const value *string); // Convert a string to lowercase
    void (*unicodeToTitle)(uniplugin *plugin, value *result, const value *string); // Convert a string to title case
    void (*unicodeToSentence)(uniplugin *plugin, value *result, const value *string); // Convert a string to sentence case
};

/* typedef for factory functions which return a rxvm plugin structure */
typedef rxvm_plugin *(*rxvm_plugin_factory)();

/* typedef for the function used to register a rxvm plugin factory */
typedef void (*register_rxvmplugin_factory)(char* factory_name, rxvm_plugin_factory factory);

/* Legacy Unicode factory registration; decimal factories require ABI 3 below. */
void register_rxvmplugin(char* factory_name, rxvm_plugin_factory factory);

/* Decimal ABI 3 is an explicit semantic opt-in, not a decplugin layout change.
 * Old generic registration remains available for Unicode, never decimal. */
#define RXVM_DECIMAL_PLUGIN_ABI_V3 3u
#define RXVM_DECIMAL_SYNC_CONTRACT_V1 1u
#define RXVM_DECIMAL_SYNC_CONTRACT_NAME "value-only-nonreentrant.v1"
#define RXVMPLUGIN_LOAD_INCOMPATIBLE (-4)
typedef struct rxvm_decimal_registration_v3 {
    size_t struct_size;
    unsigned int abi_version;
    rxvm_plugin_type type;
    unsigned int sync_contract;
    const char *factory_name;
    rxvm_plugin_factory factory;
} rxvm_decimal_registration_v3;
typedef int (*register_rxvm_decimal_factory_v3)(
        const rxvm_decimal_registration_v3 *registration);
int register_rxvm_decimal_plugin_v3(const rxvm_decimal_registration_v3 *registration);

// These are designed to force the expansion of macros before concatenation
// and be compatible with both GCC and MSVC
#define CONCATENATE(a, b) a##b
#define EXPAND_AND_CONCATENATE(a, b) CONCATENATE(a, b)
#define STRINGIFY(x) #x
#define EXPAND_AND_STRINGIFY(x) STRINGIFY(x)
// Create a function name starting with _register_rxvm_plugin
#define UNIQUE_VMINIT_FUNCTION_NAME(plugin_id) EXPAND_AND_CONCATENATE(plugin_id, _register_rxvm_plugin)

// tyoedef for an initializer function - void f(void)
typedef void (*initializer_function)();

#ifndef CREXX_STATIC_DECIMAL_PLUGIN_ID
#define CREXX_STATIC_DECIMAL_PLUGIN_ID decnumber
#endif

// Macro to manually call a plugin initializer which has been compiled with MANUAL_INIT
// This is used to manually call the initializer for a statically linked plugin without
// the need for linker 'magic'
#define CALL_PLUGIN_INITIALIZER(plugin_id) \
    void UNIQUE_VMINIT_FUNCTION_NAME(plugin_id)(void); \
    UNIQUE_VMINIT_FUNCTION_NAME(plugin_id)();

// RXVM_PLUGIN must have a value if we are building a plugin
#ifdef RXVM_PLUGIN

// Are we building a statically linked library or a dll?
#ifdef BUILD_DLL

// The plugin is being built as a DLL

// INITIALIZER is defined to be a simple function
#define INITIALIZER(f) \
    void _register_rxvm_plugin(register_rxvmplugin_factory register_func); \
    void _register_rxvm_plugin(register_rxvmplugin_factory register_func) {register_func(EXPAND_AND_STRINGIFY(RXVM_PLUGIN),f);}

// Define EXPORT appropriately for windows
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
// Define EXPORT For OSX
#elif __APPLE__
#define EXPORT __attribute__((visibility("default")))
// Define EXPORT for Linux
#else
#define EXPORT
#endif
#define REGISTER_PLUGIN(factory) EXPORT INITIALIZER(factory)

#define REGISTER_DECIMAL_PLUGIN(factory) \
    EXPORT int _register_rxvm_decimal_plugin_v3(register_rxvm_decimal_factory_v3 register_func); \
    EXPORT int _register_rxvm_decimal_plugin_v3(register_rxvm_decimal_factory_v3 register_func) { \
        const rxvm_decimal_registration_v3 registration = { \
            sizeof(rxvm_decimal_registration_v3), RXVM_DECIMAL_PLUGIN_ABI_V3, \
            RXVM_PLUGIN_DECIMAL, RXVM_DECIMAL_SYNC_CONTRACT_V1, \
            EXPAND_AND_STRINGIFY(RXVM_PLUGIN), factory }; \
        return register_func(&registration); \
    }

#else

// Else Static build

#ifdef MANUAL_PLUGIN_LINK
// Need to manually call the initializer via macro CALL_PLUGIN_INITIALIZER(plugin_id)
#define INITIALIZER(factory,f,plugin_name,register_func) \
    void f(void) {register_func(plugin_name,factory);}

#else

// With thanks to this Initializer/finalizer sample for MSVC and GCC/Clang. 2010-2016 Joe Lowe. Released into the public domain.
#ifdef __cplusplus
#define INITIALIZER(factory,f,plugin_name,register_func) \
        static void f(void); \
        struct f##_t_ { f##_t_(void) { f(); } }; static f##_t_ f##_; \
        static void f(void) {register_func(plugin_name,factory);}
#elif defined(_MSC_VER)
#pragma section(".CRT$XCU",read)
#define INITIALIZER2_(factory,f,p,plugin_name,register_func) \
        static void f(void); \
        __declspec(allocate(".CRT$XCU")) void (*f##_)(void) = f; \
        __pragma(comment(linker,"/include:" p #f "_")) \
        static void f(void) {register_func(plugin_name,factory);}
#ifdef _WIN64
#define INITIALIZER(factory,f,plugin_name,register_func) INITIALIZER2_(factory,f,"",plugin_name,register_func)
#else
#define INITIALIZER(factory,f,plugin_name,register_func) INITIALIZER2_(factory,f,"_",plugin_name,register_func)
#endif

#else // Not _MSC_VER -> GCC/Clang

#define INITIALIZER(factory,f,plugin_name,register_func) \
    static void f(void) __attribute__((constructor)); \
    static void f(void) {register_func(plugin_name,factory);}

#endif // _MSC_VER

#endif // MANUAL_INIT

// Define the REGISTER_PLUGIN macro
#define REGISTER_PLUGIN(factory) INITIALIZER(factory, UNIQUE_VMINIT_FUNCTION_NAME(RXVM_PLUGIN),EXPAND_AND_STRINGIFY(RXVM_PLUGIN),register_rxvmplugin)

#define RXVM_REGISTER_DECIMAL_FACTORY_V3(name,factory) do { \
    const rxvm_decimal_registration_v3 registration = { \
        sizeof(rxvm_decimal_registration_v3), RXVM_DECIMAL_PLUGIN_ABI_V3, \
        RXVM_PLUGIN_DECIMAL, RXVM_DECIMAL_SYNC_CONTRACT_V1, name, factory }; \
    (void)register_rxvm_decimal_plugin_v3(&registration); \
} while (0)
#define REGISTER_DECIMAL_PLUGIN(factory) INITIALIZER(factory, UNIQUE_VMINIT_FUNCTION_NAME(RXVM_PLUGIN),EXPAND_AND_STRINGIFY(RXVM_PLUGIN),RXVM_REGISTER_DECIMAL_FACTORY_V3)

#endif // BUILD_DLL
#endif // RXVM_PLUGIN

#endif // CREXX_RXVMPLUGIN_H
