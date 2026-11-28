/* cREXX License (MIT). Runtime-file current-liveness comparison control.
 * Packet-only mode qualifies capture independently of the full native port.
 */
#define _POSIX_C_SOURCE 200809L
#include "liveness-current.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#ifndef LC_PACKET_ONLY
#define LC_PACKET_ONLY 0
#endif
static int problem(lc_state *s) {
    fprintf(stderr,"LIVENESS_CURRENT_REFUSED|reason=%s\n",s->error?s->error:(s->context.fault?s->context.fault:"unavailable")); return 3;
}
static int same_file(const char *a,const char *b) {
    struct stat x,y;
    return !strcmp(a,b)||(!stat(a,&x)&&!stat(b,&y)&&x.st_dev==y.st_dev&&x.st_ino==y.st_ino);
}
static int usage(void) {
    fputs("usage: liveness-current-direct --inspect INPUT | --roundtrip INPUT OUTPUT | --run PRE EXPECTED_POST [ITERATIONS]\n",stderr); return 2;
}
#if !LC_PACKET_ONLY
static uint64_t now(clockid_t clock) {
    struct timespec t;
    if(clock_gettime(clock,&t)) { perror("liveness clock"); exit(3); }
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
static int run(const char *pre,const char *post,unsigned iterations) {
    lc_state expected={0}; if(!lc_packet_read(&expected,post)){int rc=problem(&expected);lc_state_release(&expected);return rc;}
    uint64_t elapsed[6]={0}; lc_counts counts={0}; lcg_counts graphcounts={0};
    size_t bytes=0; uint64_t cells=0; lcg_int site=0,accessrows=0; char scope[96]={0};
    uint64_t batch=now(CLOCK_MONOTONIC);
    for(unsigned k=0;k<iterations;k++) {
        lc_state state={0}; uint64_t start=now(CLOCK_PROCESS_CPUTIME_ID),mark;
        if(!lc_packet_read(&state,pre)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[0]+=mark-start;start=mark;
        if(!lc_state_bind(&state)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[1]+=mark-start;start=mark;
        state.returned=lc_current_run(&state);
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[2]+=mark-start;start=mark;
        if(state.error||state.context.fault){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
        if(!lc_state_export(&state)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[3]+=mark-start;start=mark;
        const char *difference=NULL;
        if(!lc_snapshot_equal(&state.data,&expected.data,&difference)) {
            fprintf(stderr,"LIVENESS_CURRENT_MISMATCH|field=%s\n",difference?difference:"unknown");
            lc_state_release(&state);lc_state_release(&expected);return 4;
        }
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[4]+=mark-start;start=mark;
        if(!k){counts=state.counts;graphcounts=state.context.counts;bytes=state.imported_bytes;cells=state.imported_cells;site=state.data._site;accessrows=state.data._request._access._accessdomain.n+state.data._request._access._edgedomain.n+state.data._request._access._boundarydomain.n;snprintf(scope,sizeof(scope),"%s",state.data._scope?state.data._scope:"");}
        lc_state_release(&state); elapsed[5]+=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    }
    batch=now(CLOCK_MONOTONIC)-batch;
    printf("LIVENESS_CURRENT|site=%" PRId64 "|scope=%s|iterations=%u|counts=%d|algorithm=%s|counter.scope=owner|time.scope=mean|import.bytes=%zu|import.cells=%" PRIu64,site,scope,iterations,LC_COUNTS,LC_BINDING_DEMAND?"binding-demand":"current",bytes,cells);
    static const char *names[]={"import.cpu.us","admission.cpu.us","pass.cpu.us","export.cpu.us","check.cpu.us","release.cpu.us"};
    for(unsigned i=0;i<6;i++)printf("|%s=%.3f",names[i],(double)elapsed[i]/iterations/1000.0);
    printf("|boundary.wall.us=%.3f|boundary.scope=file-backed-control",(double)batch/iterations/1000.0);
#define FIELD(name) printf("|" #name "=%" PRIu64,counts.name)
    FIELD(module_prepare);FIELD(record_require);FIELD(table_get);FIELD(table_bounds);FIELD(attributes);FIELD(schema_probes);FIELD(operand_decodes);FIELD(operand_probes);FIELD(catalog_fields);FIELD(catalog_rowbytes);FIELD(catalog_words);FIELD(catalog_scanbytes);FIELD(profile_getters);FIELD(cfg_getters);FIELD(frame_getters);FIELD(helper_calls);FIELD(vector_copies);FIELD(logical_copies);FIELD(logical_copybytes);FIELD(source_visits);FIELD(set_probes);FIELD(discard_hits);FIELD(discard_misses);FIELD(settle_calls);FIELD(charge_calls);FIELD(utf8_validations);FIELD(utf8_bytes);FIELD(utf8_chars);
#undef FIELD
#define FIELD(name) printf("|graph." #name "=%" PRIu64,graphcounts.name)
    FIELD(graph_calls);FIELD(owner_checks);FIELD(bounds_checks);FIELD(allowance_checks);FIELD(record_visits);FIELD(edge_visits);FIELD(domain_visits);FIELD(linear_probes);FIELD(vector_copies);FIELD(copied_bytes);FIELD(materialized_rows);FIELD(allocation_growths);FIELD(queue_pushes);FIELD(queue_pops);FIELD(writer_visits);FIELD(block_visits);FIELD(cell_visits);
#undef FIELD
    printf("|access.rows=%" PRId64 "|failures=0\n",accessrows);lc_state_release(&expected);return 0;
}
#endif
int main(int argc,char **argv) {
    if(argc==3&&!strcmp(argv[1],"--inspect")) {
        lc_state state={0};if(!lc_packet_read(&state,argv[2])){int rc=problem(&state);lc_state_release(&state);return rc;}
        lcg_int loaded=0,kind2=0,kind2domains=0;
        const lc_request *request=&state.data._request;
        for(lcg_int f=1;f<=request->_frames.n;f++) {
            const lc_frame *frame=&request->_frames.v[f];
            for(lcg_int i=1;i<=frame->_kind.n;i++)if(frame->_kind.v[i]==2) {
                kind2++;
                if(frame->_allowed&&i<=frame->_domain.n&&frame->_domain.v[i]>0)kind2domains++;
            }
        }
        printf("LIVENESS_CAPTURE_VIEWS|kind2.cells=%" PRId64 "|kind2.domains=%" PRId64 "\n",kind2,kind2domains);
        const lc_cohort *cohort=&state.data._request._profile._linkedproviders._owner;
        for(lcg_int i=1;i<=cohort->_loaded.n;i++)if(cohort->_loaded.v[i]==2)loaded++;
        printf("LIVENESS_CAPTURE_ROWS|access.rows=%" PRId64 "\n",state.data._request._access._accessdomain.n+state.data._request._access._edgedomain.n+state.data._request._access._boundarydomain.n);
        printf("LIVENESS_CAPTURE_PROVIDER|loaded.cells=%" PRId64 "|loaded.units=%" PRId64 "|root.identity=%" PRId64 "\n",cohort->_loaded.n,loaded,cohort->_rootidentity);
        printf("LIVENESS_CAPTURE|site=%" PRId64 "|scope=%s|returned=%" PRId64 "|bytes=%zu|cells=%" PRIu64 "|records=%" PRId64 "|frames=%" PRId64 "|actions=%" PRId64 "|discard.ready.cells=%" PRId64 "|bindings=%" PRId64 "|failures=0\n",state.data._site,state.data._scope?state.data._scope:"",state.data._returned,state.imported_bytes,state.imported_cells,state.data._request._current._records.n,state.data._request._frames.n,state.data._request._profile._acts.n,state.data._request._discardready.n,state.data._bindings.n);
        lc_state_release(&state);return 0;
    }
    if(argc==4&&!strcmp(argv[1],"--roundtrip")) {
        if(same_file(argv[2],argv[3]))return usage();
        lc_state state={0};if(!lc_packet_read(&state,argv[2])){int rc=problem(&state);lc_state_release(&state);return rc;}
        int ok=lc_packet_write(&state.data,argv[3]);lc_state_release(&state);
        if(!ok){fputs("LIVENESS_CURRENT_REFUSED|reason=packet.write.failed\n",stderr);return 3;}
        puts("LIVENESS_CAPTURE_ROUNDTRIP|failures=0");return 0;
    }
#if !LC_PACKET_ONLY
    if((argc==4||argc==5)&&!strcmp(argv[1],"--run")) {
        unsigned iterations=1;
        if(argc==5){char *end=NULL;errno=0;unsigned long value=strtoul(argv[4],&end,10);if(errno||!end||*end||value<1||value>4096)return usage();iterations=(unsigned)value;}
        return run(argv[2],argv[3],iterations);
    }
#endif
    return usage();
}
