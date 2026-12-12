/* cREXX License (MIT). RXAS text spelling of the captured registration table. */
#include "contract.h"

static void quoted_bytes(FILE *out, const char *value) {
    const unsigned char *p = (const unsigned char *)value;
    for (; *p; ++p) {
        if (*p == '"' || *p == '\\') fputc('\\', out);
        if (*p < 32 || *p == 127) fprintf(out, "\\x%02x", *p);
        else fputc(*p, out);
    }
}
static void quoted(FILE *out, const char *value) {
    fputc('"', out);
    quoted_bytes(out, value);
    fputc('"', out);
}
static void field(FILE *out, const char *value) {
    fputc(' ', out);
    quoted(out, value);
}

static void write_metadata(FILE *out, const declaration *d) {
    fputs(".meta ", out);
    if (d->kind == DECL_ATTRIBUTE) {
        fputc('"', out); quoted_bytes(out, d->name); fputc('.', out);
        quoted_bytes(out, d->member); fputc('"', out);
    } else quoted(out, d->name);
    fputc('=', out);
    if (d->kind == DECL_IMPLEMENTS) {
        quoted(out, d->member);
        fputs(" .implements\n", out);
        return;
    }
    quoted(out, d->option);
    if (d->kind == DECL_MEMBER) field(out, d->member);
    field(out, d->type);
    switch (d->kind) {
        case DECL_CLASS: fputs(" .class\n", out); break;
        case DECL_INTERFACE: fputs(" .interface\n", out); break;
        case DECL_ATTRIBUTE: fprintf(out, " .attr %d\n", d->slot); break;
        case DECL_MEMBER: field(out, d->args); fputs(" .member\n", out); break;
        case DECL_PROC:
            fprintf(out, " %s()", d->name);
            field(out, d->args);
            fputc('\n', out);
            break;
        case DECL_IMPLEMENTS: break;
    }
}

int rxpa_contract_write_rxas(FILE *out, const char *provider) {
    const declaration *d;
    fputs("/* RXAS 1.0 */\n.globals=0\n", out);
    for (d = rxpa_contract_declarations(); d; d = d->next)
        if (d->kind != DECL_PROC) write_metadata(out, d);
    for (d = rxpa_contract_declarations(); d; d = d->next) {
        if (d->kind != DECL_PROC) continue;
        fprintf(out, "%s() .expose=%s\n", d->name, d->name);
        write_metadata(out, d);
        fputs(".meta ", out);
        quoted(out, d->name);
        fputs("=\".provider\" ", out);
        quoted(out, provider);
        fputc('\n', out);
    }
    return !ferror(out);
}
