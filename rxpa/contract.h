/* cREXX License (MIT). RXPA registration records, owned until emission ends. */
#ifndef CREXX_RXPA_CONTRACT_H
#define CREXX_RXPA_CONTRACT_H
#include <stdio.h>
#include "crexxpa.h"

typedef enum { DECL_CLASS, DECL_INTERFACE, DECL_IMPLEMENTS, DECL_MEMBER,
               DECL_ATTRIBUTE, DECL_PROC } declaration_kind;

typedef struct declaration {
    declaration_kind kind;
    char *name;    /* Qualified procedure, class, interface or member owner. */
    char *option;  /* Header/procedure option or member kind. */
    char *member;  /* Short member name or implemented interface. */
    char *type;
    char *args;
    int slot;
    struct declaration *next;
} declaration;

/* One provider is initialized synchronously per host invocation. The RXPA
 * callbacks have no user-data parameter. Only registration services are set. */
int rxpa_contract_capture(void (*initialize)(rxpa_initctxptr));
void rxpa_contract_clear(void);
const declaration *rxpa_contract_declarations(void);
int rxpa_contract_write_rxas(FILE *out, const char *provider);
int rxpa_contract_write_rxbin(FILE *out, const char *provider);

#endif
