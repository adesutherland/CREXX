/* cREXX License (MIT). Private optional research RXPA boundary. */
#include <stdlib.h>
#include "crexxpa.h"
#include "ownership-bulk.h"

#ifndef DECL_ONLY
RXPA_PLUGIN_PROCESS_REENTRANT

PROCEDURE(solve)
{
    const void *request; size_t bytes = 0, output_bytes = 0;
    void *output = NULL; int status;
    if (NUM_ARGS != 1)
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"RPERFOWNERSHIP.SOLVE expects one binary request")
    request = GETNATIVEPAYLOAD(ARG0,&bytes,NULL,NULL);
    status = ownership_bulk_process(request,bytes,&output,&output_bytes);
    if (status == OWNERSHIP_INVALID)
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"RPERFOWNERSHIP.SOLVE refused the packet projection")
    if (status != OWNERSHIP_OK)
        RETURNSIGNAL(SIGNAL_FAILURE,"RPERFOWNERSHIP.SOLVE could not construct its result")
    /* Import and solve are complete before publication, including aliased input.
     * The existing setter has no reused-destination OOM atomicity guarantee;
     * consumers stage a fresh result before committing last-good output. */
    status = SETNATIVEPAYLOAD(RETURN,output,output_bytes,NULL,0u);
    free(output);
    if (status != 0)
        RETURNSIGNAL(SIGNAL_FAILURE,"RPERFOWNERSHIP.SOLVE could not publish its result")
    RESETSIGNAL
}
PROCEDURE(capabilities)
{
    void *output = NULL; size_t bytes = 0; int status;
    (void)_arg;
    if (NUM_ARGS != 0)
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"RPERFOWNERSHIP.CAPABILITIES expects no arguments")
    if (ownership_bulk_capabilities(&output,&bytes) != OWNERSHIP_OK)
        RETURNSIGNAL(SIGNAL_FAILURE,"RPERFOWNERSHIP.CAPABILITIES allocation failed")
    status = SETNATIVEPAYLOAD(RETURN,output,bytes,NULL,0u); free(output);
    if (status != 0)
        RETURNSIGNAL(SIGNAL_FAILURE,"RPERFOWNERSHIP.CAPABILITIES publication failed")
    RESETSIGNAL
}
#endif

LOADFUNCS
    ADDPROC(solve,"rperfownership.solve","b",".binary","request=.binary");
    ADDPROC(capabilities,"rperfownership.capabilities","b",".binary","");
ENDLOADFUNCS
