/* cREXX License (MIT). RXAS terminals shared by the hand-written scanner
 * and the emitter. The parity test checks these IDs against rxasgrmr.y's
 * generated header, which is never an input to rxas-boot. */
#ifndef CREXX_RXAS_TOKENS_H
#define CREXX_RXAS_TOKENS_H

#define ERROR                            1
#define ANYTHING                         2
#define EOS                              3
#define NEWLINE                          4
#define KW_JTABLE                        5
#define KW_JCASE                         6
#define KW_LINE                          7
#define KW_TASK                          8
#define KW_GLOBALS                       9
#define EQUAL                           10
#define INT                             11
#define GREG                            12
#define KW_EXPOSE                       13
#define ID                              14
#define AREG                            15
#define RREG                            16
#define KW_META                         17
#define STRING                          18
#define FUNC                            19
#define HEX                             20
#define KW_CLASS                        21
#define KW_ATTR                         22
#define KW_INTERFACE                    23
#define KW_IMPLEMENTS                   24
#define KW_MEMBER                       25
#define KW_CONST                        26
#define COMMA                           27
#define KW_LOCALS                       28
#define LABEL                           29
#define KW_SRCSTEP                      30
#define KW_TRACEEVENT                   31
#define FLOAT                           32
#define CHAR                            33
#define DECIMAL                         34
#endif
