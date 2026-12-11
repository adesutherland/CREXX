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
#ifndef LCG_COUNTS
#define LCG_COUNTS 0
#endif
static int problem(lc_state *s) {
    fprintf(stderr,"LIVENESS_CURRENT_REFUSED|reason=%s\n",s->error?s->error:(s->context.fault?s->context.fault:"unavailable")); return 3;
}
static int same_file(const char *a,const char *b) {
    struct stat x,y;
    return !strcmp(a,b)||(!stat(a,&x)&&!stat(b,&y)&&x.st_dev==y.st_dev&&x.st_ino==y.st_ino);
}
static int usage(void) {
    fputs("usage: liveness-current-direct --inspect INPUT | --roundtrip INPUT OUTPUT | --run PRE EXPECTED_POST [ITERATIONS]",stderr);
#if LC_TYPED_CATALOG
    fputs(" --catalog DESCRIPTOR.bin",stderr);
#endif
#if LCG_TRUSTED_TRAVERSAL && !LC_PACKET_ONLY
    fputs(" | --solve READY EXPECTED_POST [ITERATIONS]",stderr);
#endif
    fputc('\n',stderr);return 2;
}
#if !LC_PACKET_ONLY
static uint64_t now(clockid_t clock) {
    struct timespec t;
    if(clock_gettime(clock,&t)) { perror("liveness clock"); exit(3); }
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
static int runowners(const char *pre,const char *post,unsigned iterations,const lc_typed_catalog *typed) {
    lc_state expected={0}; if(!lc_packet_read(&expected,post)){int rc=problem(&expected);lc_state_release(&expected);return rc;}
    uint64_t elapsed[6]={0}; lc_counts counts={0}; lcg_counts graphcounts={0};
#if LC_PHASE_TIMERS
    uint64_t phase_ns[5]={0};unsigned phase_completed=0;
#endif
    size_t bytes=0; uint64_t cells=0; lcg_int site=0,accessrows=0; char scope[96]={0};
    uint64_t batch=now(CLOCK_MONOTONIC);
    for(unsigned k=0;k<iterations;k++) {
        lc_state state={0}; uint64_t start=now(CLOCK_PROCESS_CPUTIME_ID),mark;
        if(!lc_packet_read(&state,pre)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[0]+=mark-start;start=mark;
        state.typed_catalog=typed;
        if(!lc_state_bind(&state)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
#if LC_TYPED_CATALOG
        if(!lc_typed_catalog_admit(&state)){int rc=problem(&state);lc_state_release(&state);lc_state_release(&expected);return rc;}
#endif
        mark=now(CLOCK_PROCESS_CPUTIME_ID);elapsed[1]+=mark-start;start=mark;
        state.returned=lc_current_run(&state);
#if LC_PHASE_TIMERS
        for(unsigned i=0;i<5;i++) phase_ns[i]+=state.phase_ns[i];
        phase_completed+=state.phase_completed;
#endif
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
    printf("LIVENESS_CURRENT|site=%" PRId64 "|scope=%s|iterations=%u|counts=%d|algorithm=%s|counter.scope=owner|time.scope=mean|import.bytes=%zu|import.cells=%" PRIu64,site,scope,iterations,LC_COUNTS,LCG_TRUSTED_TRAVERSAL?"trusted-traversal+typed-catalog+binding-demand":LC_TYPED_CATALOG?"typed-catalog+binding-demand":LC_BINDING_DEMAND?"binding-demand":"current",bytes,cells);
    static const char *names[]={"import.cpu.us","admission.cpu.us","pass.cpu.us","export.cpu.us","check.cpu.us","release.cpu.us"};
    for(unsigned i=0;i<6;i++)printf("|%s=%.3f",names[i],(double)elapsed[i]/iterations/1000.0);
    printf("|boundary.wall.us=%.3f|boundary.scope=file-backed-control",(double)batch/iterations/1000.0);
#define FIELD(name) printf("|" #name "=%" PRIu64,counts.name)
    FIELD(module_prepare);FIELD(record_require);FIELD(table_get);FIELD(table_bounds);FIELD(attributes);FIELD(schema_probes);FIELD(operand_decodes);FIELD(operand_probes);FIELD(catalog_fields);FIELD(catalog_rowbytes);FIELD(catalog_words);FIELD(catalog_scanbytes);FIELD(profile_getters);FIELD(cfg_getters);FIELD(frame_getters);FIELD(helper_calls);FIELD(vector_copies);FIELD(logical_copies);FIELD(logical_copybytes);FIELD(source_visits);FIELD(set_probes);FIELD(discard_hits);FIELD(discard_misses);FIELD(settle_calls);FIELD(charge_calls);FIELD(utf8_validations);FIELD(utf8_bytes);FIELD(utf8_chars);FIELD(typed_queries);FIELD(descriptor_reads);FIELD(descriptor_bytes);FIELD(typed_stringbytes);
#undef FIELD
#define FIELD(name) printf("|graph." #name "=%" PRIu64,graphcounts.name)
    FIELD(graph_calls);FIELD(owner_checks);FIELD(bounds_checks);FIELD(allowance_checks);FIELD(record_visits);FIELD(edge_visits);FIELD(domain_visits);FIELD(linear_probes);FIELD(vector_copies);FIELD(copied_bytes);FIELD(materialized_rows);FIELD(allocation_growths);FIELD(queue_pushes);FIELD(queue_pops);FIELD(writer_visits);FIELD(block_visits);FIELD(cell_visits);
#undef FIELD
    printf("|access.rows=%" PRId64 "|failures=0\n",accessrows);
#if LC_PHASE_TIMERS
    {
        static const char *groups[]={"metadata-census","discard-settle","access-seal","readcensus","live-settle"};
        printf("LIVENESS_PHASES|site=%" PRId64 "|iterations=%u|time.scope=mean|clock.scope=process-cpu|clock.reads.per.owner=6|completed=%u|diagnostic=1",site,iterations,phase_completed);
        for(unsigned i=0;i<5;i++) printf("|%s.cpu.us=%.3f",groups[i],(double)phase_ns[i]/iterations/1000.0);
        fputc('\n',stdout);
    }
#endif
    lc_state_release(&expected);return 0;
}
#if LCG_TRUSTED_TRAVERSAL
/* Same prepared-input/fresh-result job as the private Rexx control. The raw
 * full oracle and input checks are outside the ordinary outer-clock batch. */
static int solver_remaining(lc_state *s,lcg_int limit,lcg_int used,lcg_int *grant) {
    if(used<0||limit<INT64_MIN+used) return lc_reject(s,"solver.remaining.underflow");
    *grant=limit-used;return 1;
}
static int solver_live_equal(lc_state *s,const lcg_live *actual,const lc_live *expected) {
    if(!expected->_capture_present||expected->_projected!=1||expected->_observing||
       expected->_observerrun||expected->_observerrevision||expected->_observersession||
       (expected->_observerscope&&*expected->_observerscope)) return lc_reject(s,"solver.expected.mode");
#define SAME(name) if(actual->name!=expected->_##name) return lc_reject(s,"solver.result." #name)
    SAME(identity);SAME(accessid);SAME(work);SAME(bytes);SAME(worklimit);SAME(bytelimit);SAME(blocks);SAME(slots);
#undef SAME
    if(strcmp(lcg_status_name(actual->status),expected->_status)||
       strcmp(actual->message,expected->_message)||strcmp(actual->profile,expected->_profile)) return lc_reject(s,"solver.result.text");
    if(actual->cells!=expected->_in.n||actual->cells!=expected->_out.n||
       (actual->cells&&(memcmp(actual->in,expected->_in.p,actual->cells)||memcmp(actual->out,expected->_out.p,actual->cells))))
        return lc_reject(s,"solver.result.cells");
    return 1;
}
static int solver_check_once(lc_state *s,const lc_live *expected,lcg_int work,lcg_int bytes) {
    lcg_live owner={0};int ok=0;
    if(!lcg_graph_require(&s->graph)) goto done;
    lcg_live_init(&owner,&s->graph,&s->access,work,bytes);
    lcg_live_run(&owner);
    if(s->context.fault||!lcg_live_valid(&owner)) { lc_reject(s,"solver.correctness.unavailable");goto done; }
    ok=solver_live_equal(s,&owner,expected);
done:
    lcg_live_release(&owner);return ok;
}
static int solver_once(lc_state *s,lcg_int work,lcg_int bytes,unsigned iteration,
                       uint64_t *digest,lcg_int *worksum,lcg_int *bytesum) {
    lcg_live owner={0};int ok=0;size_t cell;unsigned sample;
    /* index.accessliveness performs this entry require in the Rexx arm. */
    if(!lcg_graph_require(&s->graph)) goto done;
    lcg_live_init(&owner,&s->graph,&s->access,work,bytes);
    lcg_live_run(&owner);
    if(s->context.fault||lcg_live_status(&owner)!=LCG_OK||!owner.cells) { lc_reject(s,"solver.batch.unavailable");goto done; }
    cell=(iteration-1)%owner.cells;sample=owner.in[cell]+2u*owner.out[cell];
    *digest=(UINT64_C(131)*(*digest)+sample+1)%UINT64_C(1000000007);
    if(owner.work<0||owner.bytes<0||owner.work>INT64_MAX/4096||owner.bytes>INT64_MAX/4096||
       *worksum>INT64_MAX-owner.work||*bytesum>INT64_MAX-owner.bytes) {
        lc_reject(s,"solver.receipt.overflow");goto done;
    }
    *worksum+=owner.work;*bytesum+=owner.bytes;ok=1;
done:
    lcg_live_release(&owner);return ok;
}
static int solveprepared(const char *ready,const char *post,unsigned iterations) {
    lc_state state={0},pristine={0},expected={0};int rc=3;const char *difference=NULL;
    uint64_t start,ready_ns,expected_ns,admit_ns,check_ns,final_ns,release_ns;
    uint64_t batch_cpu=0,batch_wall=0,digest=0,wanted=0;lcg_counts counts={0};
    lcg_int work=0,bytes=0,worksum=0,bytesum=0,site=0,blocks=0,domains=0,edge_rows=0;
    size_t cell_count=0;char scope[96]={0};
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    if(!lc_packet_read(&state,ready)||!lc_packet_read(&pristine,ready)) goto refused;
    ready_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    if(!lc_packet_read(&expected,post)) { problem(&expected);goto done; }
    expected_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    if(!lc_state_bind_prepared(&state)||!lc_prepared_input_equal(&state.data,&expected.data,&difference)||
       !solver_remaining(&state,state.data._request._worklimit,state.data._request._work,&work)||
       !solver_remaining(&state,state.data._request._bytelimit,state.data._request._bytes,&bytes)) goto refused;
    admit_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    const lc_live *answer=&expected.data._request._live;
    if(answer->_work<0||answer->_bytes<0||answer->_work>INT64_MAX/4096||answer->_bytes>INT64_MAX/4096||
       answer->_work>INT64_MAX/(lcg_int)iterations||answer->_bytes>INT64_MAX/(lcg_int)iterations||!answer->_in.n||answer->_in.n!=answer->_out.n) {
        lc_reject(&state,"solver.expected.receipt.extent");goto refused;
    }
    cell_count=answer->_in.n;
    for(size_t i=0;i<cell_count;i++) if(answer->_in.p[i]>1||answer->_out.p[i]>1) {
        lc_reject(&state,"solver.expected.nonboolean");goto refused;
    }
    for(unsigned k=1;k<=iterations;k++) {
        size_t cell=(k-1)%cell_count;unsigned sample=answer->_in.p[cell]+2u*answer->_out.p[cell];
        wanted=(UINT64_C(131)*wanted+sample+1)%UINT64_C(1000000007);
    }
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    if(!solver_check_once(&state,answer,work,bytes)||!lc_state_prepared_unchanged(&state)||
       !lc_snapshot_equal(&state.data,&pristine.data,&difference)) goto refused;
    check_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    site=state.data._site;blocks=state.graph.blocks;domains=state.access.domains;
    edge_rows=state.access.edgedomain.n;snprintf(scope,sizeof(scope),"%s",state.data._scope?state.data._scope:"");
    memset(&state.context.counts,0,sizeof(state.context.counts));
    batch_wall=now(CLOCK_MONOTONIC);batch_cpu=now(CLOCK_PROCESS_CPUTIME_ID);
    for(unsigned k=1;k<=iterations;k++) if(!solver_once(&state,work,bytes,k,&digest,&worksum,&bytesum)) goto refused;
    batch_cpu=now(CLOCK_PROCESS_CPUTIME_ID)-batch_cpu;batch_wall=now(CLOCK_MONOTONIC)-batch_wall;
    counts=state.context.counts;
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    if(digest!=wanted||worksum!=answer->_work*(lcg_int)iterations||bytesum!=answer->_bytes*(lcg_int)iterations) {
        lc_reject(&state,"solver.receipt.mismatch");goto refused;
    }
    if(!solver_check_once(&state,answer,work,bytes)||!lc_state_prepared_unchanged(&state)||
       !lc_snapshot_equal(&state.data,&pristine.data,&difference)) goto refused;
    final_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    start=now(CLOCK_PROCESS_CPUTIME_ID);
    lc_state_release(&state);lc_state_release(&pristine);lc_state_release(&expected);
    release_ns=now(CLOCK_PROCESS_CPUTIME_ID)-start;
    printf("LIVENESS_SOLVER_SETUP|site=%" PRId64 "|ready.import.cpu.us=%.3f|ready.import.reads=2|expected.import.cpu.us=%.3f|admission.cpu.us=%.3f|warmup.check.cpu.us=%.3f|final.check.cpu.us=%.3f|prepared.release.cpu.us=%.3f|setup.scope=once-outside-batch\n",
           site,ready_ns/1000.0,expected_ns/1000.0,admit_ns/1000.0,check_ns/1000.0,final_ns/1000.0,release_ns/1000.0);
    printf("LIVENESS_SOLVER|site=%" PRId64 "|scope=%s|iterations=%u|counts=%d|input=reused-prepared|result=fresh|algorithm=trusted-traversal|clock.reads.in.loop=0|time.scope=batch-and-owner-mean|batch.cpu.us=%.3f|batch.wall.us=%.3f|owner.cpu.us=%.3f|owner.wall.us=%.3f|blocks=%" PRId64 "|domains=%" PRId64 "|cells=%zu|edge.rows=%" PRId64 "|work.limit=%" PRId64 "|byte.limit=%" PRId64 "|work.sum=%" PRId64 "|bytes.sum=%" PRId64 "|digest=%" PRIu64 "|counter.scope=batch",
           site,scope,iterations,LCG_COUNTS,batch_cpu/1000.0,batch_wall/1000.0,batch_cpu/(double)iterations/1000.0,batch_wall/(double)iterations/1000.0,blocks,domains,cell_count,edge_rows,work,bytes,worksum,bytesum,digest);
#define FIELD(name) printf("|graph." #name "=%" PRIu64,counts.name)
    FIELD(graph_calls);FIELD(owner_checks);FIELD(bounds_checks);FIELD(allowance_checks);FIELD(record_visits);FIELD(edge_visits);FIELD(domain_visits);FIELD(linear_probes);FIELD(vector_copies);FIELD(copied_bytes);FIELD(materialized_rows);FIELD(allocation_growths);FIELD(queue_pushes);FIELD(queue_pops);FIELD(writer_visits);FIELD(block_visits);FIELD(cell_visits);
#undef FIELD
    puts("|full.state.checks=2|prepared.unchanged=1|failures=0");
#if LCG_COUNTS
    printf("LIVENESS_SOLVER_WORK|site=%" PRId64 "|iterations=%u|counter.scope=batch",site,iterations);
#define FIELD(name) printf("|" #name "=%" PRIu64,counts.solver_##name)
    FIELD(solve_calls);FIELD(spend_checks);FIELD(initial_blocks);FIELD(operations);FIELD(access_rows);FIELD(queue_initial_pushes);FIELD(queue_pops);FIELD(domain_visits);FIELD(successor_domain_visits);FIELD(queue_requeues);FIELD(edgehas_calls);FIELD(edgehas_probes);
#undef FIELD
    puts("|failures=0");
#endif
    return 0;
refused:
    if(difference) fprintf(stderr,"LIVENESS_SOLVER_MISMATCH|field=%s\n",difference);
    problem(&state);
done:
    lc_state_release(&state);lc_state_release(&pristine);lc_state_release(&expected);return rc;
}
#endif

static int run(const char *pre,const char *post,unsigned iterations,const char *catalog_path) {
#if LC_TYPED_CATALOG
    lc_typed_catalog typed={0};uint64_t start=now(CLOCK_PROCESS_CPUTIME_ID);int rc;
    if(!catalog_path||!lc_typed_catalog_read(&typed,catalog_path)) {
        fprintf(stderr,"LIVENESS_CURRENT_REFUSED|reason=%s\n",typed.error?typed.error:"native.current.typed.path");
        lc_typed_catalog_release(&typed);return 3;
    }
    printf("LIVENESS_TYPED_INPUT|bytes=%zu|load.cpu.us=%.3f|load.scope=once|lifetime=immutable-shared\n",typed.bytes.n,(double)(now(CLOCK_PROCESS_CPUTIME_ID)-start)/1000.0);
    rc=runowners(pre,post,iterations,&typed);lc_typed_catalog_release(&typed);return rc;
#else
    (void)catalog_path;return runowners(pre,post,iterations,NULL);
#endif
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
#if LCG_TRUSTED_TRAVERSAL
    if((argc==4||argc==5)&&!strcmp(argv[1],"--solve")) {
        unsigned iterations=1;
        if(argc==5) {
            char *end=NULL;errno=0;unsigned long value=strtoul(argv[4],&end,10);
            const unsigned long maximum=1048576UL;
            if(errno||!end||*end||value<1||value>maximum) return usage();
            iterations=(unsigned)value;
        }
        return solveprepared(argv[2],argv[3],iterations);
    }
#endif
    {
        const char *catalog_path=NULL;int runargc=argc;
#if LC_TYPED_CATALOG
        if(argc>=6&&!strcmp(argv[argc-2],"--catalog")) { catalog_path=argv[argc-1];runargc-=2; }
        else if(argc>1&&!strcmp(argv[1],"--run")) return usage();
#endif
        if((runargc==4||runargc==5)&&!strcmp(argv[1],"--run")) {
            unsigned iterations=1;
            if(runargc==5){char *end=NULL;errno=0;unsigned long value=strtoul(argv[4],&end,10);if(errno||!end||*end||value<1||value>4096)return usage();iterations=(unsigned)value;}
            return run(argv[2],argv[3],iterations,catalog_path);
        }
    }
#endif
    return usage();
}
