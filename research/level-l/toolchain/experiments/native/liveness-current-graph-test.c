/* cREXX License (MIT). Independent behavioral control for the private C0 graph.
 * No target/catalogue decoder or native result supplies the expected cells.
 * This is a normal correctness control, not a performance measurement.
 */
#include "liveness-current-graph.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

#ifndef LCG_COUNTS
#define LCG_COUNTS 0
#endif
#ifndef LCG_BLOCK_CHARGING
#define LCG_BLOCK_CHARGING 0
#endif
#define CAP INT64_C(1000000)
#define PROFILE "rxas.cleanup.closed-owned.v1"

typedef struct {
    lcg_context context;
    lcg_stamp module, index;
    lcg_graph graph;
    lcg_access access;
    lcg_census census;
    lcg_live live;
} fixture;

#define REQUIRE(expression) do { \
    if (!(expression)) { \
        fprintf(stderr,"liveness-current-graph-test:%d: %s\n",__LINE__,#expression); \
        goto done; \
    } \
} while (0)

static int load(lcg_context *c, lcg_vec *v, const lcg_int *values, size_t n) {
    size_t i;
    for (i=0;i<n;i++) if (!lcg_vec_set(c,v,(lcg_int)i+1,values[i])) return 0;
    return 1;
}
#define ROWS(field, ...) do { \
    const lcg_int values[]={__VA_ARGS__}; \
    if (!load(&f->context,&f->graph.field,values,sizeof(values)/sizeof(values[0]))) return 0; \
} while (0)

/* b1: op1 -> op2, with successors b2 and b3; b2: op3 -> b1;
 * b3: op4 -> boundary. This is a real backedge, not repeated acyclic input.
 * RPO [b1,b3,b2] makes reverse-RPO visit b2 before its backedge demand is known.
 */
static int initialise(fixture *f) {
    memset(f,0,sizeof(*f));
    lcg_context_init(&f->context,31);
    f->module=(lcg_stamp){1,11,0,1,""};
    f->index=(lcg_stamp){1,21,11,1,""};
    f->graph.context=&f->context;
    f->graph.stamp=&f->index; f->graph.module=&f->module;
    f->graph.module_identity=11;
    f->graph.functions=1; f->graph.blocks=3; f->graph.operations=4;
    ROWS(blockfn,1,1,1);
    ROWS(opblock,1,1,2,3);
    ROWS(opcode,17,17,17,17);
    ROWS(opslot,0,0,0,0);
    ROWS(firstop,1,3,4); ROWS(lastop,2,3,4); ROWS(nextop,2,0,0,0);
    ROWS(succstart,1,3,4); ROWS(succcount,2,1,0); ROWS(edgeto,2,3,1);
    ROWS(predstart,1,2,3); ROWS(predcount,1,1,1); ROWS(preds,2,1,1);
    ROWS(reachable,1,1,1); ROWS(rpo,1,3,2); ROWS(pinned,0);
    return lcg_graph_admit(&f->graph) && !f->context.fault;
}

static void release(fixture *f) {
    lcg_vec *vectors[]={&f->graph.blockfn,&f->graph.opblock,&f->graph.opcode,
        &f->graph.opslot,&f->graph.firstop,&f->graph.lastop,&f->graph.nextop,
        &f->graph.succstart,&f->graph.succcount,&f->graph.edgeto,
        &f->graph.predstart,&f->graph.predcount,&f->graph.preds,
        &f->graph.reachable,&f->graph.rpo,&f->graph.slotfn,&f->graph.pinned,
        &f->graph.profilecomplete,&f->graph.profilesourceop};
    size_t i;
    lcg_live_release(&f->live); lcg_census_release(&f->census);
    lcg_access_release(&f->access);
    f->index.alive=0; f->module.alive=0;
    for (i=0;i<sizeof(vectors)/sizeof(vectors[0]);i++) lcg_vec_release(vectors[i]);
    lcg_context_release(&f->context);
}

/* d: op1 writes/kills its old value, then op2 reads the new value.
 * e: first successor reads it; the sibling writes/kills it before b3's
 * boundary observation. Neither the sibling kill nor retirement of ordinary
 * reads may erase the other edge/boundary's permanent roots.
 */
static int project(fixture *f) {
    lcg_vec empty={0},d={0},e={0};
    int ok=0;
    lcg_access_init(&f->access,&f->graph,PROFILE,CAP,CAP,CAP);
    if (lcg_access_domain(&f->access,1,"owned.cell.0")!=1 ||
        lcg_access_domain(&f->access,1,"owned.cell.1")!=2 ||
        !lcg_vec_set(&f->context,&d,1,1) || !lcg_vec_set(&f->context,&e,1,2)) goto done;
    lcg_access_put(&f->access,1,&empty,&empty,&d,&d);
    lcg_access_put(&f->access,2,&d,&empty,&empty,&empty);
    lcg_access_put(&f->access,3,&empty,&empty,&empty,&empty);
    lcg_access_put(&f->access,4,&empty,&empty,&empty,&empty);
    lcg_access_edgeput(&f->access,2,1,&e,&empty,&empty,&empty);
    lcg_access_edgeput(&f->access,2,2,&empty,&empty,&e,&e);
    lcg_access_edgeput(&f->access,3,1,&empty,&empty,&empty,&empty);
    lcg_access_boundaryput(&f->access,4,&e);
    ok=lcg_access_seal(&f->access) && !f->context.fault;
    /* VALUE arguments must leave caller vectors untouched. */
    ok=ok && d.n==1 && d.v[1]==1 && e.n==1 && e.v[1]==2 && empty.n==0;
done:
    lcg_vec_release(&d); lcg_vec_release(&e);
    return ok;
}

/* Independent two-function queue oracle: f1 has writer1/read2 plus a
 * permanent boundary root; f2 has only empty row3 and no domains. Selecting
 * either function preserves full counts. The selected writer wakes, while
 * an excluded writer never wakes even if an outside reader is retired.
 * Fees: base12+domains4+scope6+access8+writer6+reader5+boundary1+rows3=45;
 * bytes128+3*56+2*24+64+8=416. Unscoped construction omits scope6.
 */
static int initialise_scoped(fixture *f) {
    memset(f,0,sizeof(*f));
    lcg_context_init(&f->context,31);
    f->module=(lcg_stamp){1,11,0,1,""}; f->index=(lcg_stamp){1,21,11,1,""};
    f->graph.context=&f->context; f->graph.stamp=&f->index; f->graph.module=&f->module;
    f->graph.module_identity=11; f->graph.functions=2; f->graph.blocks=2; f->graph.operations=3;
    ROWS(blockfn,1,2); ROWS(opblock,1,1,2); ROWS(opcode,17,17,17); ROWS(opslot,0,0,0);
    ROWS(firstop,1,3); ROWS(lastop,2,3); ROWS(nextop,2,0,0);
    ROWS(succstart,1,1); ROWS(succcount,0,0); ROWS(predstart,1,1); ROWS(predcount,0,0);
    ROWS(reachable,1,1); ROWS(rpo,1,2); ROWS(pinned,0,0);
    return lcg_graph_admit(&f->graph) && !f->context.fault;
}
static int scoped_queue(void) {
    fixture storage={0},*f=&storage;
    lcg_census plain={0},zero={0},limited={0},invalid={0};
    lcg_vec empty={0},first={0},permanent={0},selected={0},zeromask={0},badmask={0};
    int ok=0; lcg_int op;
    REQUIRE(initialise_scoped(f));
    lcg_access_init(&f->access,&f->graph,PROFILE,CAP,CAP,CAP);
    REQUIRE(lcg_access_domain(&f->access,1,"owned.cell.0")==1);
    REQUIRE(lcg_access_domain(&f->access,1,"owned.cell.1")==2);
    REQUIRE(lcg_vec_set(&f->context,&first,1,1));
    REQUIRE(lcg_vec_set(&f->context,&permanent,1,2));
    lcg_access_put(&f->access,1,&empty,&empty,&first,&empty);
    lcg_access_put(&f->access,2,&first,&empty,&empty,&empty);
    lcg_access_put(&f->access,3,&empty,&empty,&empty,&empty);
    lcg_access_boundaryput(&f->access,2,&permanent);
    lcg_access_boundaryput(&f->access,3,&empty);
    REQUIRE(lcg_access_seal(&f->access));
    REQUIRE(lcg_access_functiondomains(&f->access,2)==0);
    REQUIRE(lcg_vec_set(&f->context,&selected,2,0)&&lcg_vec_set(&f->context,&selected,1,1));
    REQUIRE(lcg_vec_set(&f->context,&zeromask,2,1));
    lcg_census_init(&plain,&f->graph,&f->access,CAP,CAP); lcg_census_build(&plain);
    lcg_census_init(&f->census,&f->graph,&f->access,45,416); lcg_census_build_scoped(&f->census,&selected);
    lcg_census_init(&zero,&f->graph,&f->access,CAP,CAP); lcg_census_build_scoped(&zero,&zeromask);
    REQUIRE(lcg_census_valid(&plain)&&lcg_census_valid(&f->census)&&lcg_census_valid(&zero));
    REQUIRE(plain.work==39&&f->census.work==45&&zero.work==45&&f->census.bytes==416);
    REQUIRE(f->census.counts.v[1]==1&&f->census.counts.v[2]==1&&zero.counts.v[1]==1&&zero.counts.v[2]==1);
    REQUIRE(f->census.readerxor.v[1]==2&&zero.readerxor.v[1]==2&&f->census.readerxor.v[2]==0&&zero.readerxor.v[2]==0);
    for(op=1;op<=3;op++) REQUIRE(lcg_census_next(&plain)==op);
    REQUIRE(lcg_census_next(&plain)==0);
    REQUIRE(lcg_census_next(&f->census)==1&&lcg_census_next(&f->census)==2&&lcg_census_next(&f->census)==0);
    REQUIRE(lcg_census_next(&zero)==3&&lcg_census_next(&zero)==0);
    REQUIRE(f->census.queued.v[3]==-1&&zero.queued.v[1]==-1&&zero.queued.v[2]==-1);
    REQUIRE(lcg_census_retire(&plain,2)&&lcg_census_retire(&f->census,2)&&lcg_census_retire(&zero,2));
    REQUIRE(lcg_census_next(&plain)==1&&lcg_census_next(&f->census)==1&&lcg_census_next(&zero)==0);
    REQUIRE(!lcg_census_needed(&zero,1)&&lcg_census_needed(&zero,2));
    REQUIRE(lcg_census_next(&f->census)==0&&f->census.counts.v[2]==1);
    lcg_census_init(&limited,&f->graph,&f->access,44,416); lcg_census_build_scoped(&limited,&selected);
    REQUIRE(lcg_census_status(&limited)==LCG_LIMIT&&limited.work==44&&limited.bytes==416);
    REQUIRE(lcg_vec_set(&f->context,&badmask,1,1));
    lcg_census_init(&invalid,&f->graph,&f->access,CAP,CAP); lcg_census_build_scoped(&invalid,&badmask);
    REQUIRE(lcg_census_status(&invalid)==LCG_INVALID&&!strcmp(invalid.message,"ir.readcensus.scope.extent"));
    lcg_census_build_scoped(&plain,&selected);
    REQUIRE(lcg_census_status(&plain)==LCG_INVALID&&!strcmp(plain.message,"ir.readcensus.scope.closed"));
    f->index.identity++;
    REQUIRE(!lcg_census_valid(&f->census)&&!f->context.fault);
    ok=1;
done:
    lcg_census_release(&plain); lcg_census_release(&zero); lcg_census_release(&limited); lcg_census_release(&invalid);
    lcg_vec_release(&first); lcg_vec_release(&permanent); lcg_vec_release(&selected); lcg_vec_release(&zeromask); lcg_vec_release(&badmask);
    release(f); return ok;
}

static int cells_and_retirement(void) {
    fixture f={0}; int ok=0; lcg_int b,op;
#if LCG_COUNTS
    uint64_t copies,pops,visits;
#endif
    REQUIRE(initialise(&f));
#if LCG_COUNTS
    copies=f.context.counts.vector_copies;
#endif
    REQUIRE(project(&f));
    REQUIRE(lcg_access_complete(&f.access,1));
    REQUIRE(lcg_access_domains(&f.access)==2);
#if LCG_COUNTS
    /* Seven put/edgeput calls each capture 4 values and select 8 lists;
     * one boundaryput captures 1 value. Import copies are outside this delta. */
    REQUIRE(f.context.counts.vector_copies-copies==85);
#endif
    lcg_census_init(&f.census,&f.graph,&f.access,CAP,CAP);
    lcg_census_build(&f.census);
    REQUIRE(lcg_census_valid(&f.census));
    REQUIRE(f.census.work==60 && f.census.bytes==472);
    REQUIRE(f.census.counts.v[1]==1 && f.census.readerxor.v[1]==2);
    REQUIRE(f.census.counts.v[2]==2 && f.census.readerxor.v[2]==0);
    REQUIRE(!lcg_census_neededwithout(&f.census,2,1));
    REQUIRE(lcg_census_neededwithout(&f.census,1,1));
    REQUIRE(lcg_census_neededwithout(&f.census,2,2));
#if LCG_COUNTS
    pops=f.context.counts.queue_pops; visits=f.context.counts.block_visits;
#endif
    lcg_live_init(&f.live,&f.graph,&f.access,CAP,CAP);
    lcg_live_run(&f.live);
    REQUIRE(lcg_live_valid(&f.live) && lcg_live_complete(&f.live,1));
    REQUIRE(f.live.work==137 && f.live.bytes==128);
#if LCG_COUNTS
    REQUIRE(f.context.counts.queue_pops-pops==5);
    REQUIRE(f.context.counts.block_visits-visits==5);
#endif
    for (b=1;b<=3;b++) {
        REQUIRE(lcg_live_domainin(&f.live,b,1)==0);
        REQUIRE(lcg_live_domainout(&f.live,b,1)==0);
        REQUIRE(lcg_live_domainin(&f.live,b,2)==1);
        REQUIRE(lcg_live_domainout(&f.live,b,2)==1);
    }
    REQUIRE(lcg_live_domainpoint(&f.live,1,1,0)==0);
    REQUIRE(lcg_live_domainpoint(&f.live,1,1,1)==1);
    REQUIRE(lcg_live_domainpoint(&f.live,2,1,0)==1);
    REQUIRE(lcg_live_domainpoint(&f.live,2,1,1)==0);
    REQUIRE(lcg_live_domainedge(&f.live,2,1,2)==1);
    REQUIRE(lcg_live_domainedge(&f.live,2,2,2)==0);
    REQUIRE(lcg_live_domainedge(&f.live,3,1,2)==1);
    REQUIRE(lcg_live_domainedge(&f.live,2,1,1)==0);
    REQUIRE(lcg_live_domainedge(&f.live,2,2,1)==0);
    for (op=1;op<=4;op++) REQUIRE(lcg_census_next(&f.census)==op);
    REQUIRE(lcg_census_next(&f.census)==0);
    REQUIRE(lcg_census_retire(&f.census,2));
    REQUIRE(!lcg_census_needed(&f.census,1));
    REQUIRE(lcg_census_next(&f.census)==1);
    REQUIRE(lcg_census_next(&f.census)==0);
    REQUIRE(lcg_census_retire(&f.census,4));
    REQUIRE(f.census.counts.v[2]==2 && lcg_census_needed(&f.census,2));
    REQUIRE(!f.context.fault);
    /* Same graph storage, replaced identity: every bound analysis is stale. */
    f.index.identity++;
    REQUIRE(lcg_graph_valid(&f.graph));
    REQUIRE(!lcg_access_valid(&f.access));
    REQUIRE(!lcg_census_valid(&f.census));
    REQUIRE(!lcg_live_valid(&f.live));
    REQUIRE(!f.context.fault);
    ok=1;
done:
    release(&f); return ok;
}

static int sealed_mutation(void) {
    fixture f={0}; lcg_vec empty={0}; int ok=0;
    lcg_int work,bytes,entries;
#if LCG_COUNTS
    uint64_t copies;
#endif
    REQUIRE(initialise(&f) && project(&f));
    work=f.access.work; bytes=f.access.bytes; entries=f.access.entries;
#if LCG_COUNTS
    copies=f.context.counts.vector_copies;
#endif
    lcg_access_put(&f.access,1,&empty,&empty,&empty,&empty);
    REQUIRE(f.context.fault && !strcmp(f.context.fault,"LL_IR_ACCESS_FROZEN: projection is sealed"));
    REQUIRE(f.access.work==work && f.access.bytes==bytes && f.access.entries==entries);
    REQUIRE(f.access.sealed && f.access.status==LCG_OK);
#if LCG_COUNTS
    REQUIRE(f.context.counts.vector_copies-copies==4);
#endif
    ok=1;
done:
    release(&f); return ok;
}

/* Same independent two-block/core-slot graph as target-proof-observer.
 * entry reads both slots, then its edge observes second; done's boundary
 * observes first. Core LOAD=3, JUMP=5, RETURN=7 are llir's canonical codes.
 * The expected 53 work and 80 bytes are derived from the fee schedule, not
 * obtained from another engine. */
static int initialise_budget(fixture *f) {
    lcg_vec empty={0},first={0},second={0}; int ok=0;
    memset(f,0,sizeof(*f)); lcg_context_init(&f->context,31);
    f->module=(lcg_stamp){1,11,0,1,""}; f->index=(lcg_stamp){1,21,11,1,""};
    f->graph.context=&f->context; f->graph.stamp=&f->index;
    f->graph.module=&f->module; f->graph.module_identity=11;
    f->graph.functions=1; f->graph.blocks=2; f->graph.operations=4; f->graph.slots=2;
    ROWS(blockfn,1,1); ROWS(opblock,1,1,1,2);
    ROWS(opcode,3,3,5,7); ROWS(opslot,1,2,0,0); ROWS(slotfn,1,1);
    ROWS(firstop,1,4); ROWS(lastop,3,4); ROWS(nextop,2,3,0,0);
    ROWS(succstart,1,2); ROWS(succcount,1,0); ROWS(edgeto,2);
    ROWS(predstart,1,1); ROWS(predcount,0,1); ROWS(preds,1);
    ROWS(reachable,1,1); ROWS(rpo,1,2); ROWS(pinned,0);
    if(!lcg_graph_admit(&f->graph) || f->context.fault) goto done;
    lcg_access_init(&f->access,&f->graph,PROFILE,CAP,CAP,CAP);
    if(!lcg_vec_set(&f->context,&first,1,1) || !lcg_vec_set(&f->context,&second,1,2)) goto done;
    lcg_access_edgeput(&f->access,3,1,&empty,&second,&empty,&empty);
    lcg_access_boundaryput(&f->access,4,&first);
    ok=lcg_access_seal(&f->access) && !f->context.fault;
done:
    lcg_vec_release(&first); lcg_vec_release(&second); return ok;
}

static int budget_facts(lcg_live *live) {
    return lcg_live_valid(live) && live->work==53 && live->bytes==80 &&
        lcg_live_domainin(live,1,1)==1 && lcg_live_domainout(live,1,1)==1 &&
        lcg_live_domainin(live,1,2)==1 && lcg_live_domainout(live,1,2)==1 &&
        lcg_live_domainin(live,2,1)==1 && lcg_live_domainout(live,2,1)==1 &&
        lcg_live_domainin(live,2,2)==0 && lcg_live_domainout(live,2,2)==0;
}

static int projected_budget_windows(void) {
    fixture f={0}; int ok=0; uint64_t warnings;
    REQUIRE(initialise_budget(&f));
    lcg_live_init(&f.live,&f.graph,&f.access,CAP,CAP); lcg_live_run(&f.live);
    REQUIRE(budget_facts(&f.live));
    lcg_live_release(&f.live);
    lcg_live_init(&f.live,&f.graph,&f.access,53,CAP); lcg_live_run(&f.live);
    REQUIRE(budget_facts(&f.live));
    lcg_live_release(&f.live);
    lcg_live_init(&f.live,&f.graph,&f.access,52,CAP); lcg_live_run(&f.live);
    REQUIRE(f.live.status==LCG_LIMIT && !lcg_live_valid(&f.live));
    REQUIRE(f.live.work==50 && f.live.bytes==80);
    lcg_live_release(&f.live);
    lcg_live_init(&f.live,&f.graph,&f.access,CAP,79); lcg_live_run(&f.live);
    REQUIRE(f.live.status==LCG_LIMIT && f.live.work==41 && f.live.bytes==64);
    lcg_live_release(&f.live);

    f.context.advisory=1; f.context.emit_warnings=0;
    lcg_live_init(&f.live,&f.graph,&f.access,52,CAP); lcg_live_run(&f.live);
    REQUIRE(budget_facts(&f.live));
    REQUIRE(f.context.warning_count==1 && f.context.warnings_emitted==1);
    REQUIRE(!strcmp(f.context.warnings[0].name,"ir.live.work"));
    REQUIRE(f.context.warnings[0].limit==52 && f.context.warnings[0].width==1 &&
        f.context.warnings[0].observed==53);
#if LCG_BLOCK_CHARGING && LCG_TRUSTED_TRAVERSAL
    REQUIRE(f.context.warnings[0].used==43 && f.context.warnings[0].count==10);
#else
    REQUIRE(f.context.warnings[0].used==50 && f.context.warnings[0].count==3);
#endif
    lcg_live_release(&f.live);
    lcg_live_init(&f.live,&f.graph,&f.access,52,CAP); lcg_live_run(&f.live);
    REQUIRE(budget_facts(&f.live));
    REQUIRE(f.context.warning_count==1 && f.context.warnings_emitted==1);
    lcg_live_release(&f.live);

    /* Fresh request inventory, same immutable graph: arithmetic overflow is
     * a hard refusal even under advisory policy, never a warning/fast grant. */
    lcg_context_release(&f.context); warnings=f.context.warnings_emitted;
    lcg_live_init(&f.live,&f.graph,&f.access,INT64_MAX,CAP);
    f.live.work=INT64_MAX-43; lcg_live_run(&f.live);
    REQUIRE(f.live.status==LCG_LIMIT && f.live.work==INT64_MAX);
    REQUIRE(!strcmp(f.live.message,"LL_RESOURCE_LIMIT: ir.live.work exhausted"));
    REQUIRE(f.context.warning_count==0 && f.context.warnings_emitted==warnings);
    REQUIRE(!f.context.fault);
    ok=1;
done:
    release(&f); return ok;
}

static int strict_partial_ledgers(void) {
    fixture f={0}; int ok=0;
    REQUIRE(initialise(&f));
    /* Profile's 28 bytes commit; the following 192-byte operation reserve
     * refuses atomically, retaining neither its four entries nor its bytes. */
    lcg_access_init(&f.access,&f.graph,PROFILE,CAP,219,CAP);
    lcg_access_prepare(&f.access);
    REQUIRE(lcg_access_status(&f.access)==LCG_LIMIT);
    REQUIRE(f.access.entries==0 && f.access.bytes==28 && f.access.work==0);
    REQUIRE(!f.context.fault);
    lcg_access_release(&f.access);
    /* All preparation reservations precede its initial five work units. */
    lcg_access_init(&f.access,&f.graph,PROFILE,CAP,CAP,1);
    lcg_access_prepare(&f.access);
    REQUIRE(lcg_access_status(&f.access)==LCG_LIMIT);
    REQUIRE(f.access.entries==8 && f.access.bytes==316 && f.access.work==0);
    REQUIRE(!f.context.fault);
    REQUIRE(projected_budget_windows());
    ok=1;
done:
    release(&f); return ok;
}

static int advisory_negative_balances(void) {
    fixture f={0}; int ok=0;
    REQUIRE(initialise(&f));
    f.context.advisory=1; f.context.emit_warnings=0;
    lcg_access_init(&f.access,&f.graph,PROFILE,-1,-1,-1);
    REQUIRE(lcg_access_domain(&f.access,1,"owned.cell.0")==1);
    REQUIRE(lcg_access_domain(&f.access,1,"owned.cell.1")==2);
    REQUIRE(f.access.entrylimit==-1 && f.access.bytelimit==-1 && f.access.worklimit==-1);
    REQUIRE(f.access.entries==10 && f.access.bytes==404 && f.access.work==8);
    REQUIRE(f.context.warning_count==3 && f.context.warnings_emitted==3);
    REQUIRE(!strcmp(f.context.warnings[0].name,"ir.access.entries"));
    REQUIRE(!strcmp(f.context.warnings[1].name,"ir.access.bytes"));
    REQUIRE(!strcmp(f.context.warnings[2].name,"ir.access.work"));
    REQUIRE(f.context.warnings[0].limit==-1 && f.context.warnings[0].observed==0);
    REQUIRE(f.context.warnings[1].limit==-1 && f.context.warnings[1].observed==28);
    REQUIRE(f.context.warnings[2].limit==-1 && f.context.warnings[2].observed==5);
    REQUIRE(!lcg_admit(&f.context,"test.overflow",-1,INT64_MAX,1,1));
    REQUIRE(f.context.warning_count==3 && !f.context.fault);
    ok=1;
done:
    release(&f); return ok;
}

static int malformed_reverse_transpose(void) {
    fixture f={0}; int ok=0;
    REQUIRE(initialise(&f));
    /* Every ID remains in range and in the same function. This alters the
     * actual incoming relation, so range-only admission would wrongly pass. */
    REQUIRE(lcg_vec_set(&f.context,&f.graph.preds,2,2));
    REQUIRE(!lcg_graph_admit(&f.graph));
    REQUIRE(!f.graph.admitted && f.context.fault &&
            !strcmp(f.context.fault,"native.graph.packet.invalid"));
    ok=1;
done:
    release(&f); return ok;
}

int main(void) {
    int failures=0;
    failures+=!cells_and_retirement();
    failures+=!scoped_queue();
    failures+=!sealed_mutation();
    failures+=!strict_partial_ledgers();
    failures+=!advisory_negative_balances();
    failures+=!malformed_reverse_transpose();
    printf("LIVENESS_CURRENT_GRAPH|checks=6|failures=%d\n",failures);
    return failures ? 1 : 0;
}
