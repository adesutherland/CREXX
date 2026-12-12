/* cREXX License (MIT). Capture plugin registration without invoking procedures. */
#include "contract.h"
#include "rxcontract.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static declaration *first, *last;
static int failed;

static char *copy_field(const char *value) {
    size_t length = strlen(value);
    char *copy = malloc(length + 1);
    if (copy) memcpy(copy, value, length + 1);
    return copy;
}

static void report(const char *name, const char *field, const char *message) {
    fprintf(stderr, "rxpa-contract: %s: %s: %s\n", name ? name : "(unnamed)", field, message);
    failed = 1;
}

static void invalid(const char *name, rx_contract_error error) {
    fprintf(stderr, "rxpa-contract: %s: %s at offset %zu: %s\n",
            name ? name : "(unnamed)", error.field, error.offset, error.message);
    failed = 1;
}

static void save(declaration_kind kind, const char *name, const char *option,
                 const char *member, const char *type, const char *args, int slot) {
    declaration *d = calloc(1, sizeof(*d));
    if (d) {
        if (last) last->next = d;
        else first = d;
        last = d;
        d->kind = kind;
        d->slot = slot;
        d->name = copy_field(name);
        d->option = copy_field(option);
        d->member = copy_field(member);
        d->type = copy_field(type);
        d->args = copy_field(args);
        if (d->name && d->option && d->member && d->type && d->args) return;
    }
    report(name, "registration", "out of memory");
}

static int header(const char *name, int is_interface) {
    const char *dot = name ? strrchr(name, '.') : NULL;
    char *ns = copy_field(name ? name : "");
    rx_contract_class_header parsed;
    rx_contract_error error;
    int ok;
    if (!ns) { report(name, "header", "out of memory"); return 0; }
    ns[dot ? (size_t)(dot - name) : 0] = 0;
    ok = rx_contract_parse_class_header(ns, dot ? dot + 1 : name,
                                        is_interface, &parsed, &error);
    if (!ok) invalid(name, error);
    free(ns);
    rx_contract_class_header_free(&parsed);
    return ok;
}

static void add_header(declaration_kind kind, char *name, char *option, char *type) {
    rx_contract_type parsed;
    rx_contract_error error;
    if (failed || !header(name, kind == DECL_INTERFACE)) return;
    if (!type || !option) { report(name, "header", "missing option or type"); return; }
    if (!rx_contract_parse_type(type, strlen(type), &parsed, &error)) invalid(name, error);
    else save(kind, name, option, "", type, "", 0);
    rx_contract_type_free(&parsed);
}

static void add_class(char *name, char *option, char *type) {
    add_header(DECL_CLASS, name, option, type);
}
static void add_interface(char *name, char *option, char *type) {
    add_header(DECL_INTERFACE, name, option, type);
}
static void add_implements(char *name, char *interface_name) {
    if (!failed && header(name, 0) && header(interface_name, 1))
        save(DECL_IMPLEMENTS, name, "", interface_name, "", "", 0);
}

static int callable(rx_contract_callable_kind kind, const char *name, const char *type,
                    const char *args) {
    rx_contract_error error;
    rx_contract_callable parsed;
    int ok = rx_contract_parse_callable(kind, name, type, args, 0, &parsed, &error);
    if (!ok) invalid(name, error);
    rx_contract_callable_free(&parsed);
    return ok;
}

/* RXPA accepts all-whitespace zero-argument lists. Their canonical RXAS
 * spelling is empty, as required by the binutils semantic graph writer. */
static const char *argument_field(const char *args) {
    if (!args || !args[strspn(args, " \r\n\t\f\v")]) return "";
    return args;
}

static void add_proc(rxpa_libfunc func, char *name, char *option, char *type, char *args) {
    (void)func;
    if (failed || !callable(RX_CONTRACT_PROCEDURE, name, type, args)) return;
    if (!option) { report(name, "procedure", "missing option"); return; }
    save(DECL_PROC, name, option, "", type && *type ? type : ".void", argument_field(args), 0);
}

static void add_attribute(char *owner, char *member, char *type, char *args) {
    rx_contract_attribute parsed;
    rx_contract_error error;
    const char *p = args;
    int slot = 0;
    if (!p || !*p) { report(owner, "attribute", "missing slot"); return; }
    for (; *p; ++p) {
        int digit = *p - '0';
        if (digit < 0 || digit > 9 || slot > (INT_MAX - digit) / 10) {
            report(owner, "attribute", "invalid slot"); return;
        }
        slot = slot * 10 + digit;
    }
    if (!rx_contract_parse_attribute(member, type, slot, NULL, &parsed, &error))
        invalid(owner, error);
    else save(DECL_ATTRIBUTE, owner, "b", member, type, "", slot);
    rx_contract_attribute_free(&parsed);
}

static void add_member(char *owner, char *kind, char *member, char *type, char *args) {
    rx_contract_callable_kind callable_kind;
    if (failed || !header(owner, 0)) return;
    if (!kind) { report(owner, "member", "missing kind"); return; }
    if (!strcmp(kind, "attribute")) { add_attribute(owner, member, type, args); return; }
    if (!strcmp(kind, "factory")) callable_kind = RX_CONTRACT_FACTORY;
    else if (!strcmp(kind, "method") || !strcmp(kind, "final method") ||
             !strcmp(kind, "method final")) callable_kind = RX_CONTRACT_METHOD;
    else { report(owner, "unsupported member kind", kind); return; }
    if (callable(callable_kind, member, type, args))
        save(DECL_MEMBER, owner, kind, member, type && *type ? type : ".void", argument_field(args), 0);
}

int rxpa_contract_capture(void (*initialize)(rxpa_initctxptr)) {
    rxpa_initctx services = {0};
    services.addfunc = add_proc;
    services.addclass = add_class;
    services.addinterface = add_interface;
    services.addimplements = add_implements;
    services.addmember = add_member;
    initialize(&services);
    return !failed;
}

const declaration *rxpa_contract_declarations(void) { return first; }

void rxpa_contract_clear(void) {
    while (first) {
        declaration *d = first;
        first = d->next;
        free(d->name); free(d->option); free(d->member); free(d->type); free(d->args);
        free(d);
    }
    last = NULL;
    failed = 0;
}
