/* cREXX License (MIT). Immediate emission for the bootstrap assembler. */
#include "rxas_boot.h"

void rxasquev(Assembler_Context *context, Assembler_Token *instruction,
              Assembler_Token *const *operands, size_t count) {
    promote_floats_to_decimalsv(instruction, operands, count);
    rxasgenv(context, instruction, operands, count);
}

void flushopt(Assembler_Context *context) {
    /* The shared emitter marks procedure boundaries even without a queue. */
    (void)context;
}

/* Keep debug token names available without Lemon's tracing tables. */
const char *rxas_tpn(int type) {
#define TOKEN(name) [name] = #name
    static const char *const names[] = {
        TOKEN(ERROR), TOKEN(ANYTHING), TOKEN(EOS), TOKEN(NEWLINE),
        TOKEN(KW_JTABLE), TOKEN(KW_JCASE), TOKEN(KW_LINE), TOKEN(KW_TASK),
        TOKEN(KW_GLOBALS), TOKEN(EQUAL), TOKEN(INT), TOKEN(GREG),
        TOKEN(KW_EXPOSE), TOKEN(ID), TOKEN(AREG), TOKEN(RREG),
        TOKEN(KW_META), TOKEN(STRING), TOKEN(FUNC), TOKEN(HEX),
        TOKEN(KW_CLASS), TOKEN(KW_ATTR), TOKEN(KW_INTERFACE), TOKEN(KW_IMPLEMENTS),
        TOKEN(KW_MEMBER), TOKEN(KW_CONST), TOKEN(COMMA), TOKEN(KW_LOCALS),
        TOKEN(LABEL), TOKEN(KW_SRCSTEP), TOKEN(KW_TRACEEVENT), TOKEN(FLOAT),
        TOKEN(CHAR), TOKEN(DECIMAL)
    };
#undef TOKEN
    return type > 0 && (size_t)type < sizeof(names) / sizeof(*names) ? names[type] : "?";
}
