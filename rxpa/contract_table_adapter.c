/* cREXX License (MIT). Host adapter for a statically linked DECL_ONLY table. */
#include "crexxpa.h"

extern void rxpa_contract_table_init(rxpa_initctxptr services);

RXPA_EXTERN_C EXPORT void _initfuncs(rxpa_initctxptr services) {
    rxpa_contract_table_init(services);
}
