/* Contract exporter fixture. Select one invalid callback per fresh invocation
 * so the expected diagnostic identifies the independently malformed field. */
#include "crexxpa.h"
#include <stdlib.h>
#include <string.h>

RXPA_PLUGIN_PROCESS_REENTRANT
PROCEDURE(probe) { RETURNINT(1); }

LOADFUNCS
    const char *invalid = getenv("CREXX_RXPA_CONTRACT_FIXTURE");
    char local_name[] = "probe.first";
    if (invalid && !strcmp(invalid, "header")) ADDCLASS("probe.1bad");
    else if (invalid && !strcmp(invalid, "header_type")) ADDCLASSX("probe.t", "b", ".");
    else if (invalid && !strcmp(invalid, "implements")) ADDIMPLEMENTS("probe.box", "probe.1bad");
    else if (invalid && !strcmp(invalid, "return")) ADDPROC(probe, "probe.f", "b", ".", "");
    else if (invalid && !strcmp(invalid, "args")) ADDPROC(probe, "probe.f", "b", ".int", "x=.");
    else if (invalid && !strcmp(invalid, "member")) ADDMEMBER("probe.box", "factory", "make", ".int", "x=.");
    else if (invalid && !strcmp(invalid, "kind")) ADDMEMBER("probe.box", "other", "f", ".int", "");
    else if (invalid && !strcmp(invalid, "slot")) ADDMEMBER("probe.box", "attribute", "field", ".int", "-1");
    else if (invalid && !strcmp(invalid, "type")) ADDMEMBER("probe.box", "attribute", "field", ".void", "1");
    else {
        ADDCLASS("probe.box");
        ADDMEMBER("probe.box", "attribute", "field", ".int", "1");
        ADDPROC(probe, local_name, "b", ".int", " ");
        memcpy(local_name, "probe.later", sizeof(local_name));
        ADDPROC(probe, "probe.default", "b", ".string", "value=\"a\\b\"");
    }
ENDLOADFUNCS
