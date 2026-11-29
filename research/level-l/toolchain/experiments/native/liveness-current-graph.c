/* cREXX License (MIT). Private faithful current-algorithm liveness control.
 * Owning algorithms: lib/rxfnsl/analysis/llirgraph.crexx access/readcensus/live.
 * This is C0, not an improved solver: preserve validation, vector-copy duties,
 * ordered linear searches, byte Booleans, and the reverse-RPO bounded ring.
 * Compile with -DLCG_COUNTS=1 only for work-correspondence observations.
 */
#include "liveness-current-graph.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef LCG_COUNTS
#define LCG_COUNTS 0
#endif
/* Keep the frozen per-charge control distinct from the matched block arm. */
#ifndef LCG_BLOCK_CHARGING
#define LCG_BLOCK_CHARGING 0
#endif
#if LCG_BLOCK_CHARGING && LCG_TRUSTED_TRAVERSAL
#define LCG_BUDGET_WINDOW 1
#else
#define LCG_BUDGET_WINDOW 0
#endif
#if LCG_COUNTS
#define COUNT(c, field, amount) ((c)->counts.field += (uint64_t)(amount))
#else
#define COUNT(c, field, amount) ((void)(c))
#endif

static void fault(lcg_context *c, const char *message) {
    if (!c->fault) c->fault = message;
}
void lcg_context_init(lcg_context *c, lcg_int next_identity) {
    memset(c, 0, sizeof(*c)); c->next_identity = next_identity; c->emit_warnings = 1;
}
const char *lcg_status_name(int status) {
    switch (status) {
    case LCG_BUILDING: return "building";
    case LCG_OK: return "ok";
    case LCG_LIMIT: return "limit";
    default: return "invalid";
    }
}
static lcg_int at(const lcg_vec *v, lcg_int i) {
    if (!i) return v->n;
    return i > 0 && i <= v->n ? v->v[i] : 0;
}
static void *cells(lcg_context *c, size_t count, size_t width) {
    void *p;
    if (width && count > SIZE_MAX / width) { fault(c, "native.allocation.overflow"); return NULL; }
    p = calloc(count ? count : 1, width);
    if (!p) fault(c, "native.allocation.failed");
    return p;
}
static int capacity(lcg_context *c, lcg_vec *v, lcg_int n) {
    lcg_int size;
    lcg_int *p;
    if (n < 0 || (uint64_t)n >= SIZE_MAX / sizeof(*p)) { fault(c, "native.vector.size"); return 0; }
    if (n <= v->capacity) return 1;
    size = v->capacity ? v->capacity : 8;
    while (size < n) {
        if (size > INT64_MAX / 2) { size = n; break; }
        size *= 2;
    }
    if ((uint64_t)size >= SIZE_MAX / sizeof(*p)) size = n;
    p = realloc(v->v, ((size_t)size + 1) * sizeof(*p));
    if (!p) { fault(c, "native.allocation.failed"); return 0; }
    memset(p + v->capacity + 1, 0, (size_t)(size - v->capacity) * sizeof(*p));
    p[0] = 0; v->v = p; v->capacity = size;
    COUNT(c, allocation_growths, 1); return 1;
}
int lcg_vec_set(lcg_context *c, lcg_vec *v, lcg_int i, lcg_int value) {
    if (i < 1) { fault(c, "native.vector.index"); return 0; }
    if (!capacity(c, v, i)) return 0;
    v->v[i] = value; if (i > v->n) v->n = i;
    return 1;
}
void lcg_vec_release(lcg_vec *v) { free(v->v); memset(v, 0, sizeof(*v)); }
static int copyvec(lcg_context *c, lcg_vec *to, const lcg_vec *from) {
    COUNT(c, vector_copies, 1); COUNT(c, copied_bytes, (uint64_t)from->n * 8);
    if (!capacity(c, to, from->n)) return 0;
    if (from->n) memcpy(to->v + 1, from->v + 1, (size_t)from->n * sizeof(*to->v));
    to->n = from->n; return 1;
}
static char *textcopy(lcg_context *c, const char *s) {
    size_t n = strlen(s);
    char *p = cells(c, n + 1, 1);
    if (p) memcpy(p, s, n + 1);
    COUNT(c, copied_bytes, n); return p;
}
static int stringset(lcg_context *c, lcg_strings *v, lcg_int i, const char *s) {
    lcg_int n;
    char **p;
    char *copy;
    if (i < 1 || (uint64_t)i >= SIZE_MAX / sizeof(*p)) { fault(c, "native.string.index"); return 0; }
    if (i > v->capacity) {
        n = v->capacity ? v->capacity : 8;
        while (n < i) { if (n > INT64_MAX / 2) { n = i; break; } n *= 2; }
        if ((uint64_t)n >= SIZE_MAX / sizeof(*p)) n = i;
        p = realloc(v->v, ((size_t)n + 1) * sizeof(*p));
        if (!p) { fault(c, "native.allocation.failed"); return 0; }
        memset(p + v->capacity + 1, 0, (size_t)(n - v->capacity) * sizeof(*p));
        p[0] = NULL; v->v = p; v->capacity = n; COUNT(c, allocation_growths, 1);
    }
    copy = textcopy(c, s); if (!copy) return 0;
    free(v->v[i]); v->v[i] = copy; if (i > v->n) v->n = i; return 1;
}
static int warning_slot(lcg_context *c, const char *name, int inherited,
                        lcg_int limit, lcg_int used, lcg_int n, lcg_int width) {
    size_t i, capacity;
    lcg_warning *p;
    for (i=0;i<c->warning_count;i++) if (!strcmp(c->warnings[i].name,name)) return 1;
    if (c->warning_count==c->warning_capacity) {
        capacity=c->warning_capacity ? c->warning_capacity*2 : 8;
        if (capacity<c->warning_capacity || capacity>SIZE_MAX/sizeof(*p)) {
            fault(c,"native.warning.capacity"); return 0;
        }
        p=realloc(c->warnings,capacity*sizeof(*p));
        if (!p) { fault(c,"native.allocation.failed"); return 0; }
        c->warnings=p; c->warning_capacity=capacity;
    }
    p=&c->warnings[c->warning_count]; memset(p,0,sizeof(*p));
    p->name=textcopy(c,name); if (!p->name) return 0;
    p->inherited=inherited; p->limit=limit; p->used=used; p->count=n; p->width=width;
    p->observed=inherited ? 0 : used+n*width; c->warning_count++;
    if (!inherited) {
        c->warnings_emitted++;
        if (c->emit_warnings) fprintf(stderr,
            "LL_RESOURCE_WARNING|phase_metric=%s|threshold=%lld|used=%lld|count=%lld|width=%lld|observed=%lld|basis=owner_allowance|action=continue\n",
            name,(long long)limit,(long long)used,(long long)n,(long long)width,(long long)p->observed);
    }
    return 1;
}
void lcg_context_release(lcg_context *c) {
    size_t i;
    for(i=0;i<c->warning_count;i++) free(c->warnings[i].name);
    free(c->warnings); c->warnings=NULL; c->warning_count=0; c->warning_capacity=0;
}
int lcg_context_inherit_warning(lcg_context *c, const char *name) {
    return warning_slot(c,name,1,0,0,0,1);
}
int lcg_allowance(lcg_context *c, lcg_int value) {
    return value>0 || c->advisory;
}
int lcg_admit(lcg_context *c, const char *metric, lcg_int limit, lcg_int used,
              lcg_int n, lcg_int width) {
    COUNT(c,allowance_checks,1);
    if (used<0 || n<0 || width<1 || n>(INT64_MAX-used)/width) return 0;
    if (used+n*width<=limit) return 1;
    if (!c->advisory) return 0;
    return warning_slot(c,metric,0,limit,used,n,width);
}
/* Mirror the owner's inlined policy guard before the fallback lllimits.admit.
 * Crossings revalidate through the shared policy owner; normal checks do not
 * manufacture warning-inventory lookups. */
static int policyguard(lcg_context *c,lcg_int limit,lcg_int used,lcg_int n,lcg_int width) {
    COUNT(c,allowance_checks,1);
    return used>=0 && n>=0 && width>=1 && n<=(INT64_MAX-used)/width && used+n*width<=limit;
}
static int policycheck(lcg_context *c,const char *metric,lcg_int limit,lcg_int used,lcg_int n,lcg_int width) {
    if(policyguard(c,limit,used,n,width)) return 1;
    return lcg_admit(c,metric,limit,used,n,width);
}
static int bounds(lcg_context *c, lcg_int id, lcg_int n, const char *message) {
    COUNT(c, bounds_checks, 1);
    if (id < 1 || id > n) { fault(c, message); return 0; }
    return 1;
}
int lcg_graph_valid(lcg_graph *g) {
    lcg_context *c;
    if (!g) return 0;
    c = g->context; COUNT(c, owner_checks, 1);
    if (!g->admitted || !g->stamp || !g->stamp->alive || !g->module || !g->module->alive) return 0;
    if (g->module->identity != g->module_identity ||
        (g->module->error && g->module->error[0])) return 0;
    if (g->typed && (!g->edgeprofile || !g->edgeprofile->alive ||
        g->edgeprofile->identity != g->edgeprofile_identity ||
        g->edgeprofile->revision != g->module->identity ||
        (g->edgeprofile->error && g->edgeprofile->error[0]))) return 0;
    return 1;
}
static int grequire(lcg_graph *g) {
    if (!lcg_graph_valid(g)) { fault(g->context, "LL_IR_GRAPH_OWNER: index unavailable, expired or replaced"); return 0; }
    return 1;
}
/* Concrete checked index accessors. Constant call sites remain available to
 * the ordinary optimizing C compiler; there is no simulated VM dispatch. */
#define GRAPH0(name, expression) \
static lcg_int name(lcg_graph *g, lcg_int unused) { \
    (void)unused; COUNT(g->context,graph_calls,1); \
    if(!grequire(g)) return 0; \
    return (expression); \
}
#define GRAPH1(name, maximum, expression) \
static lcg_int name(lcg_graph *g, lcg_int x) { \
    COUNT(g->context,graph_calls,1); \
    if(!grequire(g)||!bounds(g->context,x,(maximum),"LL_IR_GRAPH_ID: entity outside index")) return 0; \
    return (expression); \
}
static lcg_int G_ID(lcg_graph *g,lcg_int unused) {
    (void)unused; COUNT(g->context,graph_calls,1); return g->stamp ? g->stamp->identity : 0;
}
GRAPH0(G_REVISION,g->stamp->revision)
GRAPH0(G_SCHEMA,g->stamp->schema)
GRAPH0(G_FUNCTIONS,g->functions)
#if !LCG_TRUSTED_TRAVERSAL
GRAPH0(G_BLOCKS,g->blocks)
#endif
GRAPH0(G_OPERATIONS,g->operations)
GRAPH0(G_SLOTS,g->slots)
GRAPH0(G_EDGES,g->edgeto.n)
GRAPH0(G_TYPED,g->typed)
#if !LCG_TRUSTED_TRAVERSAL
GRAPH0(G_RPOSIZE,g->rpo.n)
#endif
GRAPH1(G_BLOCKFN,g->blocks,at(&g->blockfn,x))
GRAPH1(G_OPBLOCK,g->operations,at(&g->opblock,x))
GRAPH1(G_OPCODE,g->operations,at(&g->opcode,x))
GRAPH1(G_OPSLOT,g->operations,at(&g->opslot,x))
#if !LCG_TRUSTED_TRAVERSAL
GRAPH1(G_FIRSTOP,g->blocks,at(&g->firstop,x))
#endif
#if !LCG_TRUSTED_TRAVERSAL
GRAPH1(G_LASTOP,g->blocks,at(&g->lastop,x))
#endif
GRAPH1(G_NEXTOP,g->operations,at(&g->nextop,x))
GRAPH1(G_SUCCESSORS,g->blocks,at(&g->succcount,x))
#if !LCG_TRUSTED_TRAVERSAL
GRAPH1(G_PREDECESSORS,g->blocks,at(&g->predcount,x))
#endif
GRAPH1(G_REACHABLE,g->blocks,at(&g->reachable,x))
GRAPH1(G_SLOTFN,g->slots,at(&g->slotfn,x))
#if !LCG_TRUSTED_TRAVERSAL
GRAPH1(G_PINNEDSLOT,g->slots,at(&g->pinned,at(&g->slotfn,x)))
#endif
#if !LCG_TRUSTED_TRAVERSAL
GRAPH1(G_RPO,g->rpo.n,at(&g->rpo,x))
#endif
static lcg_int G_SUCCESSOR(lcg_graph *g,lcg_int b,lcg_int ordinal) {
    COUNT(g->context,graph_calls,1);
    if(!grequire(g)||!bounds(g->context,b,g->blocks,"LL_IR_GRAPH_ID: entity outside index")||
       !bounds(g->context,ordinal,at(&g->succcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->edgeto,at(&g->succstart,b)+ordinal-1);
}
#if !LCG_TRUSTED_TRAVERSAL
static lcg_int G_PREDECESSOR(lcg_graph *g,lcg_int b,lcg_int ordinal) {
    COUNT(g->context,graph_calls,1);
    if(!grequire(g)||!bounds(g->context,b,g->blocks,"LL_IR_GRAPH_ID: entity outside index")||
       !bounds(g->context,ordinal,at(&g->predcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->preds,at(&g->predstart,b)+ordinal-1);
}
#endif
static lcg_int G_EDGEID(lcg_graph *g,lcg_int op,lcg_int ordinal) {
    lcg_int b;
    COUNT(g->context,graph_calls,1);
    if(!grequire(g)||!bounds(g->context,op,g->operations,"LL_IR_GRAPH_ID: entity outside index")) return 0;
    b=at(&g->opblock,op);
    if(at(&g->lastop,b)!=op) { fault(g->context,"LL_IR_EDGE_ID: operation is not a block terminator"); return 0; }
    if(!bounds(g->context,ordinal,at(&g->succcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->succstart,b)+ordinal-1;
}
static int prequire(lcg_graph *g) {
    COUNT(g->context,owner_checks,1);
    if(!g->edgeprofile||!g->edgeprofile->alive||!g->module||!g->module->alive||
       g->module->identity!=g->edgeprofile->revision||
       (g->module->error&&g->module->error[0])||
       (g->edgeprofile->error&&g->edgeprofile->error[0])) {
        fault(g->context,"LL_IR_EDGE_OWNER: profile unavailable or expired"); return 0;
    }
    return 1;
}
static lcg_int G_PROFILEROWS(lcg_graph *g,lcg_int unused) {
    (void)unused; COUNT(g->context,graph_calls,1);
    return prequire(g) ? g->profilecomplete.n : 0;
}
static lcg_int G_PROFILECOMPLETE(lcg_graph *g,lcg_int row) {
    COUNT(g->context,graph_calls,1);
    if(!prequire(g)||!bounds(g->context,row,g->profilecomplete.n,"LL_IR_EDGE_ID: row outside profile")) return 0;
    return at(&g->profilecomplete,row);
}
static lcg_int G_PROFILESOURCE(lcg_graph *g,lcg_int row) {
    COUNT(g->context,graph_calls,1);
    if(!prequire(g)||!bounds(g->context,row,g->profilecomplete.n,"LL_IR_EDGE_ID: row outside profile")) return 0;
    return at(&g->profilesourceop,row);
}
#define G(g,method,x) method((g),(x))
#define SET(c,v,i,value) do { if (!lcg_vec_set((c),&(v),(i),(value))) return; } while (0)
#define SETR(c,v,i,value,result) do { if (!lcg_vec_set((c),&(v),(i),(value))) return (result); } while (0)
static void areject(lcg_access *a, int status, const char *message) {
    if (a->status == LCG_BUILDING) { a->status = status; a->message = message; }
}
static int aspend(lcg_access *a, lcg_int amount) {
    if (a->status != LCG_BUILDING) return 0;
    if (!policycheck(a->context,"ir.access.work",a->worklimit,a->work,amount,1)) {
        areject(a,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.access.work exhausted"); return 0;
    }
    a->work += amount; return 1;
}
static int areserve(lcg_access *a, lcg_int entries, lcg_int count, lcg_int width) {
    if (a->status != LCG_BUILDING) return 0;
    if (count < 0 || width < 1 || !policycheck(a->context,"ir.access.entries",a->entrylimit,a->entries,entries,1)) {
        areject(a,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.access.entries exhausted"); return 0;
    }
    if (!policycheck(a->context,"ir.access.bytes",a->bytelimit,a->bytes,count,width)) {
        areject(a,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.access.bytes exhausted"); return 0;
    }
    a->entries += entries; a->bytes += count * width; return 1;
}
static int aownerlive(lcg_access *a) {
    lcg_graph *g = a->owner;
    COUNT(a->context, owner_checks, 1);
    if (!g || !g->stamp || !g->stamp->alive || !lcg_graph_valid(g)) return 0;
    return G(g,G_ID,0)==a->indexid&&G(g,G_REVISION,0)==a->revision&&G(g,G_SCHEMA,0)==a->schema;
}
void lcg_access_init(lcg_access *a, lcg_graph *g, const char *profile,
                     lcg_int entries, lcg_int bytes, lcg_int work) {
    memset(a,0,sizeof(*a)); a->context = g->context; a->owner = g;
    a->profile = textcopy(a->context,profile);
    if(a->context->identities_exhausted || a->context->next_identity<1) { fault(a->context,"LL_IR_GRAPH: identities exhausted"); return; }
    a->identity=a->context->next_identity;
    if(a->context->next_identity==INT64_MAX) a->context->identities_exhausted=1;
    else a->context->next_identity++;
    a->status = LCG_BUILDING; a->message = ""; a->alive = 1;
    a->entrylimit=entries; a->bytelimit=bytes; a->worklimit=work;
    if (!lcg_allowance(a->context,entries) || !lcg_allowance(a->context,bytes) || !lcg_allowance(a->context,work)) { a->status=LCG_LIMIT; a->message="LL_RESOURCE_LIMIT: ir.access budgets must be positive"; return; }
    if (!profile[0]) { a->status=LCG_INVALID; a->message="LL_IR_ACCESS: profile is empty"; return; }
    if (strcmp(profile,"rxas.cleanup.closed-owned.v1")) { fault(a->context,"native.unsupported.access.profile"); return; }
    if (!g->stamp || !g->stamp->alive) { a->status=LCG_INVALID; a->message="LL_IR_GRAPH_OWNER: access index expired"; return; }
    if (!lcg_graph_valid(g)) { a->status=LCG_INVALID; a->message="LL_IR_GRAPH_OWNER: access index unavailable"; return; }
    a->indexid=G(g,G_ID,0); a->revision=G(g,G_REVISION,0); a->schema=G(g,G_SCHEMA,0);
    a->operations=G(g,G_OPERATIONS,0); a->functions=G(g,G_FUNCTIONS,0);
    a->core=G(g,G_SLOTS,0); a->domains=a->core;
}
typedef struct { unsigned char *data; lcg_int length; } textbinary;
static textbinary textasbinary(lcg_context *c,const char *text) {
    textbinary b={NULL,0};size_t n=strlen(text);
    if(n>INT64_MAX) { fault(c,"native.binary.extent");return b; }
    b.data=cells(c,n,1);if(!b.data) return b;
    if(n) memcpy(b.data,text,n);
    b.length=(lcg_int)n;COUNT(c,copied_bytes,n);return b;
}
static void access_prepare_rows(lcg_access *a,lcg_int profilebytes) {
    lcg_graph *g=a->owner;lcg_context *c=a->context;
    lcg_int f,d,op,slot,i,edge,edges;
    if (!areserve(a,0,profilebytes,1) ||
        !areserve(a,a->operations,a->operations,48)) return;
    { lcg_int left=G(g,G_EDGES,0), right=G(g,G_EDGES,0);
      if (!areserve(a,left,right,24)) return; }
    if (!areserve(a,a->functions,a->functions,24) || !areserve(a,a->core,a->core,32)) return;
    if (!aspend(a,a->operations+a->functions+a->core)) return;
    for(f=1;f<=a->functions;f++) { SET(c,a->pinned,f,0); SET(c,a->fncount,f,0); SET(c,a->fnstart,f,0); }
    edges=G(g,G_EDGES,0);
    for(edge=1;edge<=edges;edge++) { SET(c,a->edgestart,edge,0); SET(c,a->edgecount,edge,0); SET(c,a->edgeknown,edge,0); }
    for(d=1;d<=a->core;d++) { SET(c,a->domainfn,d,G(g,G_SLOTFN,d)); if (!stringset(c,&a->keys,d,"")) return; COUNT(c,domain_visits,1); }
    for(op=1;op<=a->operations;op++) {
        COUNT(c,record_visits,1);
        SET(c,a->known,op,G(g,G_OPCODE,op)<=16); SET(c,a->start,op,a->accessdomain.n+1); SET(c,a->count,op,0);
        SET(c,a->boundarystart,op,0); SET(c,a->boundarycount,op,0); SET(c,a->boundaryknown,op,0);
        if(G(g,G_OPCODE,op)==10) { f=G(g,G_BLOCKFN,G(g,G_OPBLOCK,op)); SET(c,a->pinned,f,1); }
        slot=G(g,G_OPSLOT,op); if(!slot) continue;
        if(G(g,G_OPCODE,op)==3) {
            if(!areserve(a,1,1,16)) return;
            i=a->accessdomain.n+1; SET(c,a->accessdomain,i,slot); SET(c,a->accesskind,i,1); SET(c,a->count,op,1);
            COUNT(c,materialized_rows,1);
        } else {
            if(!areserve(a,2,2,16)) return;
            i=a->accessdomain.n+1; SET(c,a->accessdomain,i,slot); SET(c,a->accesskind,i,4);
            SET(c,a->accessdomain,i+1,slot); SET(c,a->accesskind,i+1,8); SET(c,a->count,op,2);
            COUNT(c,materialized_rows,2);
        }
    }
}
void lcg_access_prepare(lcg_access *a) {
    textbinary profilebits;
    if(a->prepared) return;
    a->prepared=1;if(a->status!=LCG_BUILDING) return;
    if(!aownerlive(a)) { areject(a,LCG_INVALID,"LL_IR_GRAPH_OWNER: access index expired or replaced");return; }
    /* The source's profile-as-binary temporary lives through row preparation,
     * including an ordinary refusal; normal C optimization may elide it. */
    profilebits=textasbinary(a->context,a->profile);
    if(profilebits.data) access_prepare_rows(a,profilebits.length);
    free(profilebits.data);
}
static int amutable(lcg_access *a) {
    if(a->sealed) { fault(a->context,"LL_IR_ACCESS_FROZEN: projection is sealed"); return 0; }
    if(!a->prepared) lcg_access_prepare(a);
    if(a->status!=LCG_BUILDING || a->context->fault) return 0;
    if(!aownerlive(a)) { areject(a,LCG_INVALID,"LL_IR_GRAPH_OWNER: access index expired or replaced"); return 0; }
    return 1;
}
static int canonical_key(const char *key) {
    const unsigned char *p=(const unsigned char *)key;
    static const char prefix[]="owned.cell.";
    if (strncmp(key,prefix,sizeof(prefix)-1)) return 0;
    p+=sizeof(prefix)-1;
    if (*p<'0'||*p>'9') return 0;
    if (*p=='0' && p[1]>='0' && p[1]<='9') return 0;
    while (*p>='0'&&*p<='9') p++;
    if (!*p) return 1;
    if (strncmp((const char *)p,".component.",11)) return 0;
    p+=11; if (*p<'1'||*p>'9') return 0;
    while (*p>='0'&&*p<='9') p++;
    return !*p;
}
lcg_int lcg_access_domain(lcg_access *a, lcg_int f, const char *key) {
    lcg_context *c=a->context;lcg_int d,result=0;size_t i;int reserved=1;textbinary bits;
    static const char prefix[]="core.slot.";
    if(!amutable(a)) return 0;
    for(i=0;i<10;i++) { unsigned char ch=(unsigned char)key[i]; if(ch>='A'&&ch<='Z') ch=(unsigned char)(ch+'a'-'A'); if(ch!=(unsigned char)prefix[i]) { reserved=0; break; } }
    if(f<1||f>a->functions||!key[0]||reserved) { areject(a,LCG_INVALID,"LL_IR_ACCESS_DOMAIN: invalid function, empty or reserved key"); return 0; }
    if (!canonical_key(key)) { fault(c,"native.unsupported.access.domain"); return 0; }
    for(d=a->core+1;d<=a->domains;d++) {
        if(!aspend(a,1)) return 0;
        COUNT(c,linear_probes,1);
        if(at(&a->domainfn,d)==f && !strcmp(a->keys.v[d],key)) return d;
    }
    bits=textasbinary(c,key);if(!bits.data) return 0;
    if(!areserve(a,1,1,32)||!areserve(a,0,bits.length,1)||!aspend(a,1)) goto done;
    a->domains++;
    if(!lcg_vec_set(c,&a->domainfn,a->domains,f)) goto done;
    if(!stringset(c,&a->keys,a->domains,key)) goto done;
    COUNT(c,materialized_rows,1);result=a->domains;
done:
    free(bits.data);return result;
}
static lcg_int validatevectors(lcg_access *a, const lcg_vec *const vectors[4],
                               lcg_int f, int edge) {
    lcg_vec list={0}; lcg_context *c=a->context;
    lcg_int amount=0,kind,i,d,j; int found;
    for(kind=0;kind<4;kind++) {
        if(!copyvec(c,&list,vectors[kind])) goto failed;
        if(!policycheck(c,"ir.access.entries",a->entrylimit,amount,list.n,1)) {
            areject(a,LCG_LIMIT,edge ? "LL_RESOURCE_LIMIT: ir.access edge entries exhausted" : "LL_RESOURCE_LIMIT: ir.access.entries exhausted"); goto failed;
        }
        amount+=list.n;
        for(i=1;i<=list.n;i++) {
            if(!aspend(a,1)) goto failed;
            d=at(&list,i); COUNT(c,domain_visits,1);
            if(d<1||d>a->domains) { areject(a,LCG_INVALID,edge ? "LL_IR_ACCESS_ID: edge domain outside projection" : "LL_IR_ACCESS_ID: domain outside projection"); goto failed; }
            if(at(&a->domainfn,d)!=f) { areject(a,LCG_INVALID,edge ? "LL_IR_ACCESS_DOMAIN: foreign edge domain" : "LL_IR_ACCESS_DOMAIN: foreign function domain"); goto failed; }
            for(j=1;j<i;j++) {
                if(!aspend(a,1)) goto failed;
                COUNT(c,linear_probes,1);
                if(at(&list,j)==d) { areject(a,LCG_INVALID,edge ? "LL_IR_ACCESS: duplicate edge domain" : "LL_IR_ACCESS: duplicate domain in access vector"); goto failed; }
            }
            if(kind!=3) continue;
            found=0;
            for(j=1;j<=vectors[2]->n;j++) {
                if(!aspend(a,1)) goto failed;
                COUNT(c,linear_probes,1);
                if(at(vectors[2],j)==d) { found=1; break; }
            }
            if(!found) { areject(a,LCG_INVALID,edge ? "LL_IR_ACCESS: edge kill is not a possible write" : "LL_IR_ACCESS: kill is not a possible write"); goto failed; }
        }
    }
    lcg_vec_release(&list); return amount;
failed:
    lcg_vec_release(&list); return -1;
}
static int appendrows(lcg_access *a,const lcg_vec *const vectors[4],
                      lcg_vec *domains,lcg_vec *kinds,lcg_vec *counts,lcg_int id) {
    lcg_context *c=a->context; lcg_vec list={0}; lcg_int kind,i,next;
    for(kind=0;kind<4;kind++) {
        if(!copyvec(c,&list,vectors[kind])) goto failed;
        for(i=1;i<=list.n;i++) {
            next=domains->n+1;
            if(!lcg_vec_set(c,domains,next,at(&list,i)) ||
               !lcg_vec_set(c,kinds,next,(lcg_int)1<<kind) ||
               !lcg_vec_set(c,counts,id,at(counts,id)+1)) goto failed;
            COUNT(c,materialized_rows,1);
        }
    }
    lcg_vec_release(&list); return 1;
failed:
    lcg_vec_release(&list); return 0;
}
static void access_put_body(lcg_access *a,lcg_int op,const lcg_vec *reads,
                    const lcg_vec *observations,const lcg_vec *writes,const lcg_vec *kills) {
    const lcg_vec *vectors[4]={reads,observations,writes,kills};
    lcg_graph *g=a->owner; lcg_context *c=a->context; lcg_int f,amount;
    if(!amutable(a)) return;
    if(op<1||op>a->operations) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: operation outside index"); return; }
    if(G(g,G_OPCODE,op)<=16) { areject(a,LCG_INVALID,"LL_IR_ACCESS: core operations are canonical"); return; }
    if(at(&a->known,op)) { areject(a,LCG_INVALID,"LL_IR_ACCESS: duplicate operation description"); return; }
    f=G(g,G_BLOCKFN,G(g,G_OPBLOCK,op));
    amount=validatevectors(a,vectors,f,0); if(amount<0) return;
    if(!areserve(a,amount,amount,16)||!aspend(a,amount)) return;
    SET(c,a->start,op,a->accessdomain.n+1);
    if(!appendrows(a,vectors,&a->accessdomain,&a->accesskind,&a->count,op)) return;
    SET(c,a->known,op,1);
}
static void access_edgeput_body(lcg_access *a,lcg_int op,lcg_int ordinal,const lcg_vec *reads,
                        const lcg_vec *observations,const lcg_vec *writes,const lcg_vec *kills) {
    const lcg_vec *vectors[4]={reads,observations,writes,kills};
    lcg_graph *g=a->owner; lcg_context *c=a->context; lcg_int b,edge,f,amount;
    if(!amutable(a)) return;
    if(op<1||op>a->operations) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: edge operation outside index"); return; }
    b=G(g,G_OPBLOCK,op);
    if(G(g,G_NEXTOP,op)!=0||ordinal<1||ordinal>G(g,G_SUCCESSORS,b)) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: edge is not an actual terminal successor"); return; }
    edge=G_EDGEID(g,op,ordinal);
    if(at(&a->edgeknown,edge)) { areject(a,LCG_INVALID,"LL_IR_ACCESS: duplicate edge description"); return; }
    if(G(g,G_OPCODE,op)<=16 && (writes->n>0||kills->n>0)) { areject(a,LCG_INVALID,"LL_IR_ACCESS: core edge cannot redefine canonical writes"); return; }
    f=G(g,G_BLOCKFN,b); amount=validatevectors(a,vectors,f,1); if(amount<0) return;
    if(!areserve(a,amount,amount,16)||!aspend(a,amount)) return;
    SET(c,a->edgestart,edge,a->edgedomain.n+1);
    if(!appendrows(a,vectors,&a->edgedomain,&a->edgekind,&a->edgecount,edge)) return;
    SET(c,a->edgeknown,edge,1);
}
static void access_boundaryput_body(lcg_access *a,lcg_int op,const lcg_vec *observations) {
    lcg_graph *g=a->owner; lcg_context *c=a->context; lcg_int i,j,d,f;
    if(!amutable(a)) return;
    if(op<1||op>a->operations) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: boundary operation outside index"); return; }
    if(G(g,G_NEXTOP,op)!=0) { areject(a,LCG_INVALID,"LL_IR_ACCESS: boundary source is not terminal"); return; }
    if(at(&a->boundaryknown,op)) { areject(a,LCG_INVALID,"LL_IR_ACCESS: duplicate boundary description"); return; }
    f=G(g,G_BLOCKFN,G(g,G_OPBLOCK,op));
    for(i=1;i<=observations->n;i++) {
        if(!aspend(a,1)) return;
        d=at(observations,i); COUNT(c,domain_visits,1);
        if(d<1||d>a->domains) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: boundary domain outside projection"); return; }
        if(at(&a->domainfn,d)!=f) { areject(a,LCG_INVALID,"LL_IR_ACCESS_DOMAIN: foreign boundary domain"); return; }
        for(j=1;j<i;j++) {
            if(!aspend(a,1)) return;
            COUNT(c,linear_probes,1);
            if(at(observations,j)==d) { areject(a,LCG_INVALID,"LL_IR_ACCESS: duplicate boundary domain"); return; }
        }
    }
    if(!areserve(a,observations->n,observations->n,8)||!aspend(a,observations->n)) return;
    SET(c,a->boundarystart,op,a->boundarydomain.n+1); SET(c,a->boundarycount,op,observations->n); SET(c,a->boundaryknown,op,1);
    for(i=1;i<=observations->n;i++) { SET(c,a->boundarydomain,a->boundarydomain.n+1,at(observations,i)); COUNT(c,materialized_rows,1); }
}
/* A source VALUE vector has a private evaluated entry value. The caller's
 * COPY capture is swapped into its formal by ARG's REGTP_NOTSYM branch; it is
 * one vector copy, not two. These entry copies precede the method body (even a
 * frozen/invalid-body refusal) and are additional to the eight selected-list
 * assignments in put/edgeput. Keep them within this native API boundary. */
void lcg_access_put(lcg_access *a,lcg_int op,const lcg_vec *reads,
                    const lcg_vec *observations,const lcg_vec *writes,const lcg_vec *kills) {
    const lcg_vec *actuals[4]={reads,observations,writes,kills};
    lcg_vec values[4]={{0}}; int i;
    for(i=0;i<4;i++) if(!copyvec(a->context,&values[i],actuals[i])) goto done;
    access_put_body(a,op,&values[0],&values[1],&values[2],&values[3]);
done:
    for(i=0;i<4;i++) lcg_vec_release(&values[i]);
}
void lcg_access_edgeput(lcg_access *a,lcg_int op,lcg_int ordinal,const lcg_vec *reads,
                        const lcg_vec *observations,const lcg_vec *writes,const lcg_vec *kills) {
    const lcg_vec *actuals[4]={reads,observations,writes,kills};
    lcg_vec values[4]={{0}}; int i;
    for(i=0;i<4;i++) if(!copyvec(a->context,&values[i],actuals[i])) goto done;
    access_edgeput_body(a,op,ordinal,&values[0],&values[1],&values[2],&values[3]);
done:
    for(i=0;i<4;i++) lcg_vec_release(&values[i]);
}
void lcg_access_boundaryput(lcg_access *a,lcg_int op,const lcg_vec *observations) {
    lcg_vec value={0};
    if(copyvec(a->context,&value,observations)) access_boundaryput_body(a,op,&value);
    lcg_vec_release(&value);
}
void lcg_access_pincontinuation(lcg_access *a,lcg_int op) {
    if(!amutable(a)) return;
    if(op<1||op>a->operations) { areject(a,LCG_INVALID,"LL_IR_ACCESS_ID: continuation operation outside index"); return; }
    if(!aspend(a,1)) return;
    SET(a->context,a->pinned,G(a->owner,G_BLOCKFN,G(a->owner,G_OPBLOCK,op)),1);
}
int lcg_access_valid(lcg_access *a) {
    if(!a||!a->alive) return 0;
    return a->sealed&&a->status==LCG_OK&&aownerlive(a);
}
int lcg_access_matches(lcg_access *a,lcg_graph *g) { int valid=lcg_access_valid(a); return valid && a->owner==g; }
static int arequire(lcg_access *a) {
    if(!lcg_access_valid(a)) { fault(a->context,"LL_IR_GRAPH_OWNER: access projection unavailable or expired"); return 0; }
    return 1;
}
static int aid(lcg_access *a,lcg_int id,lcg_int n) {
    if(!arequire(a)) return 0;
    return bounds(a->context,id,n,"LL_IR_ACCESS_ID: entity outside projection");
}
int lcg_access_seal(lcg_access *a) {
    lcg_context *c=a->context; lcg_graph *g=a->owner; lcg_int op,d,f,next,row,rows;
    if(a->sealed) return lcg_access_valid(a);
    if(!amutable(a)) { a->sealed=1; return 0; }
    if(a->operations>INT64_MAX-a->functions || a->domains>(INT64_MAX-a->operations-a->functions)/3) { areject(a,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.access.work exhausted"); a->sealed=1; return 0; }
    if(!aspend(a,a->operations+a->functions+a->domains*3)) { a->sealed=1; return 0; }
    if(G(g,G_TYPED,0)) { /* edgeprofile() validates the concrete graph owner. */ if(!grequire(g)) { a->sealed=1; return 0; } }
    if(G(g,G_TYPED,0)) {
        if(!aspend(a,G(g,G_PROFILEROWS,0))) { a->sealed=1; return 0; }
        rows=G(g,G_PROFILEROWS,0);
        for(row=1;row<=rows;row++) {
            COUNT(c,edge_visits,1);
            if(G(g,G_PROFILECOMPLETE,row)) continue;
            op=G(g,G_PROFILESOURCE,row);
            if(!at(&a->boundaryknown,op)) { f=G(g,G_BLOCKFN,G(g,G_OPBLOCK,op)); SETR(c,a->pinned,f,1,0); }
        }
    }
    for(op=1;op<=a->operations;op++) { COUNT(c,record_visits,1); if(!at(&a->known,op)) { f=G(g,G_BLOCKFN,G(g,G_OPBLOCK,op)); SETR(c,a->pinned,f,1,0); } }
    for(d=1;d<=a->domains;d++) { f=at(&a->domainfn,d); SETR(c,a->fncount,f,at(&a->fncount,f)+1,0); COUNT(c,domain_visits,1); }
    next=1;
    for(f=1;f<=a->functions;f++) { SETR(c,a->fnstart,f,next,0); next+=at(&a->fncount,f); SETR(c,a->fncount,f,0,0); }
    for(d=1;d<=a->domains;d++) {
        f=at(&a->domainfn,d); SETR(c,a->members,at(&a->fnstart,f)+at(&a->fncount,f),d,0); SETR(c,a->fncount,f,at(&a->fncount,f)+1,0); COUNT(c,domain_visits,1);
    }
    a->sealed=1; a->status=LCG_OK; return lcg_access_valid(a);
}
int lcg_access_status(lcg_access *a) {
    if(!a->prepared) lcg_access_prepare(a);
    if(a->status==LCG_OK&&!aownerlive(a)) return LCG_INVALID;
    return a->status;
}
const char *lcg_access_message(lcg_access *a) {
    if(!a->prepared) lcg_access_prepare(a);
    if(a->status==LCG_OK&&!aownerlive(a)) return "LL_IR_GRAPH_OWNER: access index expired or replaced";
    return a->message;
}
lcg_int lcg_access_domains(lcg_access *a) { return arequire(a) ? a->domains : 0; }
lcg_int lcg_access_domainfunction(lcg_access *a,lcg_int d) { return aid(a,d,a->domains) ? at(&a->domainfn,d) : 0; }
lcg_int lcg_access_functiondomains(lcg_access *a,lcg_int f) { return aid(a,f,a->functions) ? at(&a->fncount,f) : 0; }
lcg_int lcg_access_functiondomain(lcg_access *a,lcg_int f,lcg_int i) {
    if(!aid(a,f,a->functions)||!aid(a,i,at(&a->fncount,f))) return 0;
    return at(&a->members,at(&a->fnstart,f)+i-1);
}
int lcg_access_complete(lcg_access *a,lcg_int f) { return aid(a,f,a->functions) ? at(&a->pinned,f)==0 : 0; }
lcg_int lcg_access_known(lcg_access *a,lcg_int op) { return aid(a,op,a->operations) ? at(&a->known,op) : 0; }
lcg_int lcg_access_accesses(lcg_access *a,lcg_int op) { return aid(a,op,a->operations) ? at(&a->count,op) : 0; }
lcg_int lcg_access_accessdomain(lcg_access *a,lcg_int op,lcg_int i) {
    if(!aid(a,op,a->operations)||!aid(a,i,at(&a->count,op))) return 0;
    return at(&a->accessdomain,at(&a->start,op)+i-1);
}
lcg_int lcg_access_accesskind(lcg_access *a,lcg_int op,lcg_int i) {
    if(!aid(a,op,a->operations)||!aid(a,i,at(&a->count,op))) return 0;
    return at(&a->accesskind,at(&a->start,op)+i-1);
}
int lcg_access_has(lcg_access *a,lcg_int op,lcg_int d,lcg_int kind) {
    lcg_int i,end;
    if(!aid(a,op,a->operations)||!aid(a,d,a->domains)) return 0;
    if(at(&a->domainfn,d)!=G(a->owner,G_BLOCKFN,G(a->owner,G_OPBLOCK,op))) return 0;
    if(!at(&a->known,op)) return kind!=8;
    end=at(&a->start,op)+at(&a->count,op)-1;
    for(i=at(&a->start,op);i<=end;i++) { COUNT(a->context,linear_probes,1); if(at(&a->accessdomain,i)==d && at(&a->accesskind,i)==kind) return 1; }
    return 0;
}
lcg_int lcg_access_edgeaccesses(lcg_access *a,lcg_int op,lcg_int ordinal) {
    if(!aid(a,op,a->operations)) return 0;
    return at(&a->edgecount,G_EDGEID(a->owner,op,ordinal));
}
lcg_int lcg_access_edgeaccessdomain(lcg_access *a,lcg_int op,lcg_int ordinal,lcg_int i) {
    lcg_int edge;
    if(!aid(a,op,a->operations)) return 0;
    edge=G_EDGEID(a->owner,op,ordinal);
    if(!aid(a,i,at(&a->edgecount,edge))) return 0;
    return at(&a->edgedomain,at(&a->edgestart,edge)+i-1);
}
lcg_int lcg_access_edgeaccesskind(lcg_access *a,lcg_int op,lcg_int ordinal,lcg_int i) {
    lcg_int edge;
    if(!aid(a,op,a->operations)) return 0;
    edge=G_EDGEID(a->owner,op,ordinal);
    if(!aid(a,i,at(&a->edgecount,edge))) return 0;
    return at(&a->edgekind,at(&a->edgestart,edge)+i-1);
}
int lcg_access_edgehas(lcg_access *a,lcg_int op,lcg_int ordinal,lcg_int d,lcg_int kind) {
    lcg_int edge,i,end;COUNT(a->context,solver_edgehas_calls,1);
    if(!aid(a,op,a->operations)||!aid(a,d,a->domains)) return 0;
    edge=G_EDGEID(a->owner,op,ordinal); end=at(&a->edgestart,edge)+at(&a->edgecount,edge)-1;
    for(i=at(&a->edgestart,edge);i<=end;i++) { COUNT(a->context,linear_probes,1); COUNT(a->context,solver_edgehas_probes,1); if(at(&a->edgedomain,i)==d && at(&a->edgekind,i)==kind) return 1; }
    return 0;
}
lcg_int lcg_access_boundaryaccesses(lcg_access *a,lcg_int op) { return aid(a,op,a->operations) ? at(&a->boundarycount,op) : 0; }
lcg_int lcg_access_boundarydomain(lcg_access *a,lcg_int op,lcg_int i) {
    if(!aid(a,op,a->operations)||!aid(a,i,at(&a->boundarycount,op))) return 0;
    return at(&a->boundarydomain,at(&a->boundarystart,op)+i-1);
}
int lcg_access_boundaryobserves(lcg_access *a,lcg_int op,lcg_int d) {
    lcg_int i,end;
    if(!aid(a,op,a->operations)||!aid(a,d,a->domains)) return 0;
    end=at(&a->boundarystart,op)+at(&a->boundarycount,op)-1;
    for(i=at(&a->boundarystart,op);i<=end;i++) { COUNT(a->context,linear_probes,1); if(at(&a->boundarydomain,i)==d) return 1; }
    return 0;
}
void lcg_access_release(lcg_access *a) {
    lcg_int i;
    lcg_vec *vectors[]={&a->domainfn,&a->known,&a->start,&a->count,&a->accessdomain,&a->accesskind,
        &a->pinned,&a->fnstart,&a->fncount,&a->members,&a->edgestart,&a->edgecount,&a->edgeknown,
        &a->edgedomain,&a->edgekind,&a->boundarystart,&a->boundarycount,&a->boundaryknown,&a->boundarydomain};
    size_t j;
    for(j=0;j<sizeof(vectors)/sizeof(*vectors);j++) lcg_vec_release(vectors[j]);
    for(i=1;i<=a->keys.n;i++) free(a->keys.v[i]);
    free(a->keys.v); free(a->profile);
    { lcg_context *context=a->context; memset(a,0,sizeof(*a)); a->context=context; a->status=LCG_INVALID; a->message="LL_IR_GRAPH_OWNER: access projection expired"; }
}
#if LCG_TRUSTED_TRAVERSAL
/* Only census_build/live_run use these private reads, after qualifying their
 * exact sealed graph/projection tuple. No callback, input mutation/rebinding
 * or retained view crosses that synchronous region. Public getters below
 * remain checked. IDs/ordinals still pass the same bounds authority; each
 * paired row reads its domain/kind at one admitted row position. */
#define KGRAPH0(name, expression) \
static lcg_int K_##name(lcg_graph *g,lcg_int unused) { \
    (void)unused;COUNT(g->context,graph_calls,1);return (expression); \
}
#define KGRAPH1(name, maximum, expression) \
static lcg_int K_##name(lcg_graph *g,lcg_int x) { \
    COUNT(g->context,graph_calls,1); \
    if(!bounds(g->context,x,(maximum),"LL_IR_GRAPH_ID: entity outside index")) return 0; \
    return (expression); \
}
KGRAPH0(G_BLOCKS,g->blocks)
KGRAPH0(G_OPERATIONS,g->operations)
KGRAPH0(G_SLOTS,g->slots)
KGRAPH0(G_RPOSIZE,g->rpo.n)
KGRAPH1(G_BLOCKFN,g->blocks,at(&g->blockfn,x))
KGRAPH1(G_OPBLOCK,g->operations,at(&g->opblock,x))
KGRAPH1(G_FIRSTOP,g->blocks,at(&g->firstop,x))
KGRAPH1(G_LASTOP,g->blocks,at(&g->lastop,x))
KGRAPH1(G_NEXTOP,g->operations,at(&g->nextop,x))
KGRAPH1(G_SUCCESSORS,g->blocks,at(&g->succcount,x))
KGRAPH1(G_PREDECESSORS,g->blocks,at(&g->predcount,x))
KGRAPH1(G_REACHABLE,g->blocks,at(&g->reachable,x))
KGRAPH1(G_PINNEDSLOT,g->slots,at(&g->pinned,at(&g->slotfn,x)))
KGRAPH1(G_RPO,g->rpo.n,at(&g->rpo,x))
#undef KGRAPH0
#undef KGRAPH1
static lcg_int K_SUCCESSOR(lcg_graph *g,lcg_int b,lcg_int ordinal) {
    COUNT(g->context,graph_calls,1);
    if(!bounds(g->context,b,g->blocks,"LL_IR_GRAPH_ID: entity outside index")||
       !bounds(g->context,ordinal,at(&g->succcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->edgeto,at(&g->succstart,b)+ordinal-1);
}
static lcg_int K_PREDECESSOR(lcg_graph *g,lcg_int b,lcg_int ordinal) {
    COUNT(g->context,graph_calls,1);
    if(!bounds(g->context,b,g->blocks,"LL_IR_GRAPH_ID: entity outside index")||
       !bounds(g->context,ordinal,at(&g->predcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->preds,at(&g->predstart,b)+ordinal-1);
}
static lcg_int k_edgeid(lcg_graph *g,lcg_int op,lcg_int ordinal) {
    lcg_int b;COUNT(g->context,graph_calls,1);
    if(!bounds(g->context,op,g->operations,"LL_IR_GRAPH_ID: entity outside index")) return 0;
    b=at(&g->opblock,op);
    if(at(&g->lastop,b)!=op) { fault(g->context,"LL_IR_EDGE_ID: operation is not a block terminator");return 0; }
    if(!bounds(g->context,ordinal,at(&g->succcount,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    return at(&g->succstart,b)+ordinal-1;
}
static int k_aid(lcg_access *a,lcg_int id,lcg_int n) {
    return bounds(a->context,id,n,"LL_IR_ACCESS_ID: entity outside projection");
}
static lcg_int K_DOMAINS(lcg_access *a) { return a->domains; }
static lcg_int K_DOMAINFUNCTION(lcg_access *a,lcg_int d) {
    return k_aid(a,d,a->domains) ? at(&a->domainfn,d) : 0;
}
static lcg_int K_FUNCTIONDOMAINS(lcg_access *a,lcg_int f) {
    return k_aid(a,f,a->functions) ? at(&a->fncount,f) : 0;
}
static lcg_int K_FUNCTIONDOMAIN(lcg_access *a,lcg_int f,lcg_int i) {
    if(!k_aid(a,f,a->functions)||!k_aid(a,i,at(&a->fncount,f))) return 0;
    return at(&a->members,at(&a->fnstart,f)+i-1);
}
static int K_COMPLETE(lcg_access *a,lcg_int f) {
    return k_aid(a,f,a->functions) ? at(&a->pinned,f)==0 : 0;
}
static lcg_int K_ACCESSES(lcg_access *a,lcg_int op) {
    return k_aid(a,op,a->operations) ? at(&a->count,op) : 0;
}
static int k_accesspair(lcg_access *a,lcg_int op,lcg_int i,lcg_int *d,lcg_int *kind) {
    lcg_int row;
    if(!k_aid(a,op,a->operations)||!k_aid(a,i,at(&a->count,op))) return 0;
    row=at(&a->start,op)+i-1;*d=at(&a->accessdomain,row);*kind=at(&a->accesskind,row);return 1;
}
static lcg_int K_EDGEACCESSES(lcg_access *a,lcg_int op,lcg_int ordinal) {
    if(!k_aid(a,op,a->operations)) return 0;
    return at(&a->edgecount,k_edgeid(a->owner,op,ordinal));
}
static int k_edgepair(lcg_access *a,lcg_int op,lcg_int ordinal,lcg_int i,lcg_int *d,lcg_int *kind) {
    lcg_int edge,row;
    if(!k_aid(a,op,a->operations)) return 0;
    edge=k_edgeid(a->owner,op,ordinal);
    if(!k_aid(a,i,at(&a->edgecount,edge))) return 0;
    row=at(&a->edgestart,edge)+i-1;*kind=at(&a->edgekind,row);
    if(*kind==1||*kind==2) *d=at(&a->edgedomain,row);
    return 1;
}
static int K_EDGEHAS(lcg_access *a,lcg_int op,lcg_int ordinal,lcg_int d,lcg_int kind) {
    lcg_int edge,i,end;COUNT(a->context,solver_edgehas_calls,1);
    if(!k_aid(a,op,a->operations)||!k_aid(a,d,a->domains)) return 0;
    edge=k_edgeid(a->owner,op,ordinal);end=at(&a->edgestart,edge)+at(&a->edgecount,edge)-1;
    for(i=at(&a->edgestart,edge);i<=end;i++) { COUNT(a->context,linear_probes,1);COUNT(a->context,solver_edgehas_probes,1);if(at(&a->edgedomain,i)==d&&at(&a->edgekind,i)==kind) return 1; }
    return 0;
}
static lcg_int K_BOUNDARYACCESSES(lcg_access *a,lcg_int op) {
    return k_aid(a,op,a->operations) ? at(&a->boundarycount,op) : 0;
}
static lcg_int K_BOUNDARYDOMAIN(lcg_access *a,lcg_int op,lcg_int i) {
    if(!k_aid(a,op,a->operations)||!k_aid(a,i,at(&a->boundarycount,op))) return 0;
    return at(&a->boundarydomain,at(&a->boundarystart,op)+i-1);
}
static int K_BOUNDARYOBSERVES(lcg_access *a,lcg_int op,lcg_int d) {
    lcg_int i,end;
    if(!k_aid(a,op,a->operations)||!k_aid(a,d,a->domains)) return 0;
    end=at(&a->boundarystart,op)+at(&a->boundarycount,op)-1;
    for(i=at(&a->boundarystart,op);i<=end;i++) { COUNT(a->context,linear_probes,1);if(at(&a->boundarydomain,i)==d) return 1; }
    return 0;
}
#define K_G_ID G_ID
#define K_G(g,method,x) K_##method((g),(x))
#define K_LPINNED(l,f) (K_COMPLETE((l)->projection,(f))==0)
#define K_LDOMAINS(l,f) K_FUNCTIONDOMAINS((l)->projection,(f))
#define K_LDOMAIN(l,f,i) K_FUNCTIONDOMAIN((l)->projection,(f),(i))
#else
#define K_G(g,method,x) G(g,method,x)
#define K_LPINNED lpinned
#define K_LDOMAINS ldomains
#define K_LDOMAIN ldomain
#define K_SUCCESSOR G_SUCCESSOR
#define K_PREDECESSOR G_PREDECESSOR
#define K_DOMAINS lcg_access_domains
#define K_DOMAINFUNCTION lcg_access_domainfunction
#define K_FUNCTIONDOMAINS lcg_access_functiondomains
#define K_FUNCTIONDOMAIN lcg_access_functiondomain
#define K_COMPLETE lcg_access_complete
#define K_ACCESSES lcg_access_accesses
#define K_EDGEACCESSES lcg_access_edgeaccesses
#define K_EDGEHAS lcg_access_edgehas
#define K_BOUNDARYACCESSES lcg_access_boundaryaccesses
#define K_BOUNDARYDOMAIN lcg_access_boundarydomain
#define K_BOUNDARYOBSERVES lcg_access_boundaryobserves
#endif

static int cownerlive(lcg_census *s) {
    lcg_graph *g=s->owner; lcg_access *a=s->access;
    COUNT(s->context,owner_checks,1);
    if(!g||!g->stamp||!g->stamp->alive||!a||!a->alive) return 0;
    return lcg_graph_valid(g)&&G(g,G_ID,0)==s->identity&&lcg_access_matches(a,g)&&a->identity==s->accessid;
}
void lcg_census_init(lcg_census *s,lcg_graph *g,lcg_access *a,lcg_int work,lcg_int bytes) {
    memset(s,0,sizeof(*s)); s->context=g->context; s->owner=g; s->access=a;
    s->status=LCG_BUILDING; s->message=""; s->worklimit=work; s->bytelimit=bytes;
    if(!lcg_allowance(s->context,work)||!lcg_allowance(s->context,bytes)) { s->status=LCG_LIMIT; s->message="LL_RESOURCE_LIMIT: ir.readcensus budgets must be positive"; return; }
    if(!g->stamp||!g->stamp->alive||!a||!a->alive) { s->status=LCG_INVALID; s->message="ir.readcensus.owner.expired"; return; }
    if(!lcg_graph_valid(g)||!lcg_access_matches(a,g)) { s->status=LCG_INVALID; s->message="ir.readcensus.owner.unavailable"; return; }
    s->identity=G(g,G_ID,0); s->accessid=a->identity;
}
static int cdebit(lcg_census *s,lcg_int work,lcg_int bytes) {
    int wok=policyguard(s->context,s->worklimit,s->work,work,1);
    int bok=policyguard(s->context,s->bytelimit,s->bytes,bytes,1);
    if(!wok||!bok) {
        if(!lcg_admit(s->context,"ir.readcensus.work",s->worklimit,s->work,work,1)||
           !lcg_admit(s->context,"ir.readcensus.bytes",s->bytelimit,s->bytes,bytes,1)) { s->status=LCG_LIMIT; s->message="LL_RESOURCE_LIMIT: ir.readcensus.work.or.bytes"; return 0; }
    }
    s->work+=work; s->bytes+=bytes; return 1;
}
static int cprepay(lcg_census *s,lcg_int count,lcg_int workwidth,lcg_int bytewidth) {
    if(count<0||workwidth<0||bytewidth<0) { s->status=LCG_INVALID; s->message="ir.readcensus.accounting.invalid"; return 0; }
    if((workwidth>0&&!policycheck(s->context,"ir.readcensus.work",s->worklimit,s->work,count,workwidth)) ||
       (bytewidth>0&&!policycheck(s->context,"ir.readcensus.bytes",s->bytelimit,s->bytes,count,bytewidth))) {
        s->status=LCG_LIMIT; s->message="LL_RESOURCE_LIMIT: ir.readcensus.work.or.bytes"; return 0;
    }
    return cdebit(s,count*workwidth,count*bytewidth);
}
static void census_build(lcg_census *s,const lcg_vec *functions,int scoped) {
    lcg_graph *g=s->owner; lcg_access *a=s->access; lcg_context *c=s->context;
    lcg_int operations,domains,slots,d,op,i,j,n,kind,accesses,boundaries,edgeaccesses,succ,f;
    if(scoped&&s->prepared) {
        if(s->status==LCG_OK) { s->status=LCG_INVALID; s->message="ir.readcensus.scope.closed"; }
        return;
    }
    if(s->prepared||s->status!=LCG_BUILDING) return;
    s->prepared=1;
    if(!cownerlive(s)) { s->status=LCG_INVALID; s->message="ir.readcensus.owner.stale"; return; }
    if(scoped) {
        if(!functions) { s->status=LCG_INVALID; s->message="ir.readcensus.scope.expired"; return; }
        if(functions->n!=G(g,G_FUNCTIONS,0)||(functions->n&&!functions->v)) { s->status=LCG_INVALID; s->message="ir.readcensus.scope.extent"; return; }
    }
    operations=K_G(g,G_OPERATIONS,0); domains=K_DOMAINS(a); slots=K_G(g,G_SLOTS,0);
    if(!cdebit(s,0,128)||!cprepay(s,operations,4,56)||!cprepay(s,domains,2,24)||!cprepay(s,slots,1,0)) return;
    if(scoped&&!cprepay(s,operations,2,0)) return;
    s->queuecap=operations;
    for(d=1;d<=domains;d++) {
        SET(c,s->counts,d,K_COMPLETE(a,K_DOMAINFUNCTION(a,d))==0);
        SET(c,s->readerxor,d,0); SET(c,s->writerhead,d,0); COUNT(c,domain_visits,1);
        if(d<=slots) { if(K_G(g,G_PINNEDSLOT,d)) { SET(c,s->counts,d,1); } }
    }
    for(op=1;op<=operations;op++) {
        COUNT(c,record_visits,1);
        SET(c,s->start,op,s->reads.n+1); SET(c,s->count,op,0); SET(c,s->retired,op,0);
        if(scoped) {
            f=K_G(g,G_BLOCKFN,K_G(g,G_OPBLOCK,op));
            if(at(functions,f)) { SET(c,s->queued,op,1); SET(c,s->queue,s->queue.n+1,op); COUNT(c,queue_pushes,1); }
            else { SET(c,s->queued,op,-1); }
        } else { SET(c,s->queued,op,1); SET(c,s->queue,op,op); COUNT(c,queue_pushes,1); }
        accesses=K_ACCESSES(a,op); if(!cprepay(s,accesses,4,0)) return;
        for(i=1;i<=accesses;i++) {
#if LCG_TRUSTED_TRAVERSAL
            if(!k_accesspair(a,op,i,&d,&kind)) return;
            COUNT(c,domain_visits,1);
#else
            d=lcg_access_accessdomain(a,op,i); kind=lcg_access_accesskind(a,op,i); COUNT(c,domain_visits,1);
#endif
            if(kind==1||kind==2) { SET(c,s->counts,d,at(&s->counts,d)+1); }
            if(kind==1) {
                if(!cdebit(s,5,8)) return;
                SET(c,s->readerxor,d,at(&s->readerxor,d)^op);
                SET(c,s->reads,s->reads.n+1,d); SET(c,s->count,op,at(&s->count,op)+1); COUNT(c,materialized_rows,1);
            }
            if(kind==4) {
                if(!cdebit(s,6,64)) return;
                s->queuecap+=2; n=s->writerop.n+1;
                SET(c,s->writerop,n,op); SET(c,s->writernext,n,at(&s->writerhead,d)); SET(c,s->writerhead,d,n); COUNT(c,materialized_rows,1);
            }
        }
        boundaries=K_BOUNDARYACCESSES(a,op);
        if(!cprepay(s,boundaries,1,0)||!cdebit(s,1,0)) return;
        for(i=1;i<=boundaries;i++) { d=K_BOUNDARYDOMAIN(a,op,i); SET(c,s->counts,d,at(&s->counts,d)+1); COUNT(c,domain_visits,1); }
        if(K_G(g,G_NEXTOP,op)!=0) continue;
        succ=K_G(g,G_SUCCESSORS,K_G(g,G_OPBLOCK,op));
        for(j=1;j<=succ;j++) {
            COUNT(c,edge_visits,1);
            edgeaccesses=K_EDGEACCESSES(a,op,j);
            if(!cprepay(s,edgeaccesses,3,0)||!cdebit(s,1,0)) return;
            for(i=1;i<=edgeaccesses;i++) {
#if LCG_TRUSTED_TRAVERSAL
                if(!k_edgepair(a,op,j,i,&d,&kind)) return;
                if(kind!=1&&kind!=2) continue;
                SET(c,s->counts,d,at(&s->counts,d)+1); COUNT(c,domain_visits,1);
#else
                kind=lcg_access_edgeaccesskind(a,op,j,i); if(kind!=1&&kind!=2) continue;
                d=lcg_access_edgeaccessdomain(a,op,j,i); SET(c,s->counts,d,at(&s->counts,d)+1); COUNT(c,domain_visits,1);
#endif
            }
        }
    }
    s->head=1; s->status=LCG_OK;
}
void lcg_census_build(lcg_census *s) { census_build(s,NULL,0); }
void lcg_census_build_scoped(lcg_census *s,const lcg_vec *functions) { census_build(s,functions,1); }
int lcg_census_valid(lcg_census *s) { lcg_census_build(s); if(s->status!=LCG_OK) return 0; return cownerlive(s); }
int lcg_census_status(lcg_census *s) { lcg_census_build(s); if(s->status==LCG_OK&&!lcg_census_valid(s)) return LCG_INVALID; return s->status; }
const char *lcg_census_message(lcg_census *s) { lcg_census_build(s); if(s->status==LCG_OK&&!cownerlive(s)) return "ir.readcensus.owner.stale"; return s->message; }
int lcg_census_needed(lcg_census *s,lcg_int d) {
    if(!lcg_census_valid(s)||d<1||d>s->counts.n) return 1;
    return at(&s->counts,d)!=0;
}
int lcg_census_neededwithout(lcg_census *s,lcg_int op,lcg_int d) {
    if(!lcg_census_valid(s)||op<1||op>s->retired.n||d<1||d>s->counts.n) return 1;
    if(at(&s->retired,op)) return 1;
    if(!at(&s->counts,d)) return 0;
    if(at(&s->counts,d)==1&&at(&s->readerxor,d)==op) return 0;
    return 1;
}
lcg_int lcg_census_next(lcg_census *s) {
    lcg_int op;
    if(!lcg_census_valid(s)) return 0;
    while(s->head<=s->queue.n) {
        op=at(&s->queue,s->head++); SETR(s->context,s->queued,op,0,0); COUNT(s->context,queue_pops,1);
        if(!at(&s->retired,op)) return op;
    }
    return 0;
}
int lcg_census_retire(lcg_census *s,lcg_int operation) {
    lcg_context *c=s->context; lcg_int i,d,writer,op,end;
    if(!lcg_census_valid(s)||operation<1||operation>s->retired.n) return 0;
    if(at(&s->retired,operation)) return 1;
    SETR(c,s->retired,operation,1,0);
    end=at(&s->start,operation)+at(&s->count,operation)-1;
    for(i=at(&s->start,operation);i<=end;i++) {
        d=at(&s->reads,i); SETR(c,s->counts,d,at(&s->counts,d)-1,0);
        SETR(c,s->readerxor,d,at(&s->readerxor,d)^operation,0); COUNT(c,domain_visits,1);
        if(at(&s->counts,d)>1) continue;
        writer=at(&s->writerhead,d);
        while(writer>0) {
            op=at(&s->writerop,writer); COUNT(c,writer_visits,1);
            if(!at(&s->retired,op)&&!at(&s->queued,op)) {
                if(s->queue.n>=s->queuecap) { s->status=LCG_INVALID; s->message="ir.readcensus.queue.capacity"; return 0; }
                SETR(c,s->queued,op,1,0); SETR(c,s->queue,s->queue.n+1,op,0); COUNT(c,queue_pushes,1);
            }
            writer=at(&s->writernext,writer);
        }
    }
    return 1;
}
void lcg_census_release(lcg_census *s) {
    lcg_vec *vectors[]={&s->counts,&s->readerxor,&s->start,&s->count,&s->reads,&s->writerhead,
        &s->writernext,&s->writerop,&s->retired,&s->queued,&s->queue}; size_t i;
    for(i=0;i<sizeof(vectors)/sizeof(*vectors);i++) lcg_vec_release(vectors[i]);
    memset(s,0,sizeof(*s));
}
static void lreject(lcg_live *l,int status,const char *message) {
    if(l->status==LCG_BUILDING) { l->status=status; l->message=message; }
}
static int lspend(lcg_live *l,lcg_int amount) {
    COUNT(l->context,solver_spend_checks,1);
    if(l->status!=LCG_BUILDING) return 0;
    if(!policycheck(l->context,"ir.live.work",l->worklimit,l->work,amount,1)) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.work exhausted"); return 0; }
    l->work+=amount; return 1;
}
void lcg_live_init(lcg_live *l,lcg_graph *g,lcg_access *a,lcg_int work,lcg_int bytes) {
    memset(l,0,sizeof(*l)); l->context=g->context; l->owner=g; l->projection=a;
    l->status=LCG_BUILDING; l->message=""; l->worklimit=work; l->bytelimit=bytes;
}
static int lpinned(lcg_live *l,lcg_int f) { return lcg_access_complete(l->projection,f)==0; }
#if !LCG_TRUSTED_TRAVERSAL
static lcg_int ldomains(lcg_live *l,lcg_int f) { return lcg_access_functiondomains(l->projection,f); }
static lcg_int ldomain(lcg_live *l,lcg_int f,lcg_int i) { return lcg_access_functiondomain(l->projection,f,i); }
#endif
void lcg_live_run(lcg_live *l) {
    lcg_graph *g=l->owner; lcg_access *a=l->projection; lcg_context *c=l->context;
    lcg_vec pending={0},queued={0},successorids={0},successorcounts={0};
    unsigned char *use=NULL,*kill=NULL;
    lcg_int b,f,offset,i,s,op,p,source,domaincount,terminal=0,successorcount,boundarycount;
    lcg_int successorcapacity=0,growth,j,target,kind,cells_count,head=1,tail=0,waiting=0;
    lcg_int limit,rposize,predecessors;
    size_t cell;
    int pinned,changed,after,before,incoming,edgeuse;
#if LCG_BUDGET_WINDOW
    lcg_int chargefee=1,chargeedge,chargerows,chargestart=0,chargelimit=0;
    lcg_int chargeused=0,chargeamount=0;
    int chargebound=0,chargefast=0,chargewarn=0;
#define LIVE_DOMAIN_DEBIT(amount_) do { \
    lcg_int charge_debit_amount=(amount_); \
    if(chargefast) { chargeused+=charge_debit_amount; l->work=chargeused; } \
    else if(!lspend(l,charge_debit_amount)) goto done; \
} while(0)
#else
#define LIVE_DOMAIN_DEBIT(amount_) do { if(!lspend(l,(amount_))) goto done; } while(0)
#endif
    if(l->status!=LCG_BUILDING || c->fault) return;
    COUNT(c,solver_solve_calls,1);
    if(!lcg_allowance(c,l->worklimit)||!lcg_allowance(c,l->bytelimit)) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live budgets must be positive"); return; }
    if(!g||!g->stamp||!g->stamp->alive) { lreject(l,LCG_INVALID,"LL_IR_GRAPH_OWNER: index expired"); return; }
    if(!lcg_graph_valid(g)) { lreject(l,LCG_INVALID,"LL_IR_GRAPH_OWNER: index unavailable"); return; }
    l->identity=K_G(g,G_ID,0); l->blocks=K_G(g,G_BLOCKS,0); l->slots=K_G(g,G_SLOTS,0);
    if(!a||!a->alive) { lreject(l,LCG_INVALID,"LL_IR_GRAPH_OWNER: access projection expired"); return; }
    if(!lcg_access_matches(a,g)) { lreject(l,LCG_INVALID,"LL_IR_GRAPH_OWNER: access projection unavailable or foreign"); return; }
    l->accessid=a->identity;
    if(!arequire(a)) return;
    l->profile=textcopy(c,a->profile); if(!l->profile) return;
    l->slots=K_DOMAINS(a);
    if(!policycheck(c,"ir.live.bytes",l->bytelimit,0,l->blocks,24)) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.bytes exhausted"); return; }
    l->bytes=l->blocks*24;
    if(l->slots>0) {
        if(l->slots>INT64_MAX/4 || !policycheck(c,"ir.live.bytes",l->bytelimit,l->bytes,l->blocks,l->slots*4)) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.bytes exhausted"); return; }
    }
    cells_count=l->blocks*l->slots; l->bytes+=cells_count*4;
    if(!lspend(l,cells_count*4+l->blocks)) return;
    if((uint64_t)cells_count>SIZE_MAX) { fault(c,"native.live.cells.size"); return; }
    l->cells=(size_t)cells_count;
    l->in=cells(c,l->cells,1); l->out=cells(c,l->cells,1);
    use=cells(c,l->cells,1); kill=cells(c,l->cells,1);
    if(!l->in||!l->out||!use||!kill) goto done;
    COUNT(c,cell_visits,(uint64_t)cells_count*4);
    for(b=1;b<=l->blocks;b++) {
        COUNT(c,solver_initial_blocks,1);
        if(!lcg_vec_set(c,&queued,b,0)) goto done;
        if(!K_G(g,G_REACHABLE,b)) continue;
        f=K_G(g,G_BLOCKFN,b); offset=(b-1)*l->slots;
        if(K_LPINNED(l,f)) {
            limit=K_LDOMAINS(l,f);
            for(i=1;i<=limit;i++) {
                if(!lspend(l,1)) goto done;
                s=K_LDOMAIN(l,f,i); cell=(size_t)(offset+s-1);
                l->in[cell]=1; l->out[cell]=1; use[cell]=1; COUNT(c,cell_visits,1);
            }
        } else {
            op=K_G(g,G_FIRSTOP,b);
            while(op>0) {
                COUNT(c,solver_operations,1);
                if(!lspend(l,1)) goto done;
                COUNT(c,record_visits,1); limit=K_ACCESSES(a,op);
                for(i=1;i<=limit;i++) {
                    COUNT(c,solver_access_rows,1);
                    if(!lspend(l,1)) goto done;
#if LCG_TRUSTED_TRAVERSAL
                    if(!k_accesspair(a,op,i,&s,&kind)) goto done;
                    cell=(size_t)(offset+s-1);
#else
                    s=lcg_access_accessdomain(a,op,i); kind=lcg_access_accesskind(a,op,i); cell=(size_t)(offset+s-1);
#endif
                    if(kind==1||kind==2) { if(!kill[cell]) use[cell]=1; }
                    else if(kind==8) kill[cell]=1;
                    COUNT(c,domain_visits,1);
                }
                op=K_G(g,G_NEXTOP,op);
            }
        }
    }
    rposize=K_G(g,G_RPOSIZE,0);
    for(p=rposize;p>=1;p--) {
        if(!lspend(l,1)) goto done;
        b=K_G(g,G_RPO,p); tail++;
        if(!lcg_vec_set(c,&pending,tail,b)||!lcg_vec_set(c,&queued,b,1)) goto done;
        waiting++; COUNT(c,queue_pushes,1); COUNT(c,solver_queue_initial_pushes,1);
    }
    while(waiting>0) {
        b=at(&pending,head++); if(head>l->blocks) head=1;
        waiting--; if(!lcg_vec_set(c,&queued,b,0)) goto done;
        changed=0; COUNT(c,queue_pops,1); COUNT(c,block_visits,1); COUNT(c,solver_queue_pops,1);
        f=K_G(g,G_BLOCKFN,b); offset=(b-1)*l->slots;
        if(!lspend(l,1)) goto done;
        domaincount=K_LDOMAINS(l,f); pinned=0; successorcount=0; boundarycount=0;
#if LCG_BUDGET_WINDOW
        chargefee=1; chargebound=1; chargefast=0; chargewarn=0;
#endif
        if(domaincount>0) {
            if(!lspend(l,1)) goto done;
            pinned=K_LPINNED(l,f);
            if(!pinned) {
                if(!lspend(l,2)) goto done;
                terminal=K_G(g,G_LASTOP,b); successorcount=K_G(g,G_SUCCESSORS,b);
                if(!lspend(l,1)) goto done;
                boundarycount=K_BOUNDARYACCESSES(a,terminal);
#if LCG_BUDGET_WINDOW
                if(boundarycount<0 || boundarycount>INT64_MAX-1) chargebound=0;
                else chargefee+=boundarycount;
#endif
                if(successorcount>successorcapacity) {
                    growth=successorcount-successorcapacity;
                    if(!policycheck(c,"ir.live.bytes",l->bytelimit,l->bytes,growth,16)) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.bytes exhausted"); goto done; }
                    l->bytes+=growth*16; successorcapacity=successorcount;
                }
                for(j=1;j<=successorcount;j++) {
                    if(!lspend(l,2)) goto done;
                    if(!lcg_vec_set(c,&successorids,j,K_SUCCESSOR(g,b,j)) ||
                       !lcg_vec_set(c,&successorcounts,j,K_EDGEACCESSES(a,terminal,j))) goto done;
                    COUNT(c,edge_visits,1);
#if LCG_BUDGET_WINDOW
                    if(chargebound) {
                        chargerows=at(&successorcounts,j);
                        if(chargerows<0 || chargerows>INT64_MAX/3) chargebound=0;
                        else {
                            chargeedge=chargerows*3;
                            if(chargefee>INT64_MAX-chargeedge-1) chargebound=0;
                            else chargefee+=chargeedge+1;
                        }
                    }
#endif
                }
            }
        }
#if LCG_BUDGET_WINDOW
        if(chargebound && domaincount>0 && chargefee>0 && l->status==LCG_BUILDING) {
            chargestart=l->work; chargelimit=l->worklimit; chargeamount=0;
            if(chargestart>=0) {
                if(chargefee==1) {
                    if(domaincount<=INT64_MAX-chargestart) chargeamount=domaincount;
                } else if(domaincount<=(INT64_MAX-chargestart)/chargefee)
                    chargeamount=domaincount*chargefee;
                if(chargeamount>0) {
                    if(chargelimit>=chargestart && chargeamount<=chargelimit-chargestart)
                        chargefast=1;
                    else if(c->advisory) { chargefast=1; chargewarn=1; }
                    if(chargefast) chargeused=chargestart;
                }
            }
        }
#endif
        for(i=1;i<=domaincount;i++) {
            COUNT(c,solver_domain_visits,1);
            LIVE_DOMAIN_DEBIT(1);
            s=K_LDOMAIN(l,f,i); cell=(size_t)(offset+s-1); after=0; COUNT(c,domain_visits,1);
            if(pinned) after=1;
            else {
                if(boundarycount>0) { LIVE_DOMAIN_DEBIT(boundarycount); after=K_BOUNDARYOBSERVES(a,terminal,s); }
                for(j=1;j<=successorcount;j++) {
                    COUNT(c,solver_successor_domain_visits,1);
                    LIVE_DOMAIN_DEBIT(1);
                    target=at(&successorids,j); incoming=l->in[(size_t)((target-1)*l->slots+s-1)]; COUNT(c,edge_visits,1);
                    if(at(&successorcounts,j)>0) {
                        if(at(&successorcounts,j)>INT64_MAX/3) { lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.work exhausted"); goto done; }
                        LIVE_DOMAIN_DEBIT(at(&successorcounts,j)*3);
                        edgeuse=K_EDGEHAS(a,terminal,j,s,1)||K_EDGEHAS(a,terminal,j,s,2);
                        incoming=edgeuse||(incoming&&!K_EDGEHAS(a,terminal,j,s,8));
                    }
                    after|=incoming;
                }
            }
            before=use[cell]|(after&!kill[cell]); l->out[cell]=(unsigned char)after;
            if(before!=l->in[cell]) { l->in[cell]=(unsigned char)before; changed=1; }
            COUNT(c,cell_visits,1);
        }
#if LCG_BUDGET_WINDOW
        if(chargefast) {
            chargefast=0;
            if(chargewarn) {
                chargewarn=0; chargeamount=chargeused-chargestart;
                if(!lcg_admit(c,"ir.live.work",chargelimit,chargestart,chargeamount,1)) {
                    lreject(l,LCG_LIMIT,"LL_RESOURCE_LIMIT: ir.live.work exhausted"); goto done;
                }
                if(l->status!=LCG_BUILDING) goto done;
            }
        }
#endif
        if(changed) {
            predecessors=K_G(g,G_PREDECESSORS,b);
            for(p=1;p<=predecessors;p++) {
                if(!lspend(l,1)) goto done;
                source=K_PREDECESSOR(g,b,p);
                if(K_G(g,G_REACHABLE,source)&&!at(&queued,source)) {
                    tail++; if(tail>l->blocks) tail=1;
                    if(!lcg_vec_set(c,&pending,tail,source)||!lcg_vec_set(c,&queued,source,1)) goto done;
                    waiting++; COUNT(c,queue_pushes,1); COUNT(c,solver_queue_requeues,1);
                }
            }
        }
        if(c->fault) goto done;
    }
    l->status=LCG_OK;
done:
    free(use); free(kill); lcg_vec_release(&pending); lcg_vec_release(&queued);
    lcg_vec_release(&successorids); lcg_vec_release(&successorcounts);
#undef LIVE_DOMAIN_DEBIT
}
int lcg_live_status(lcg_live *l) { if(l->status==LCG_BUILDING) lcg_live_run(l); return l->status; }
const char *lcg_live_message(lcg_live *l) { if(l->status==LCG_BUILDING) lcg_live_run(l); return l->message; }
int lcg_live_valid(lcg_live *l) {
    lcg_graph *g=l->owner;lcg_access *a=l->projection;
    if(l->status==LCG_BUILDING) lcg_live_run(l);
    if(l->status!=LCG_OK) return 0;
    if(!g||!g->stamp||!g->stamp->alive) return 0;
    if(!lcg_graph_valid(g)||G(g,G_ID,0)!=l->identity) return 0;
    if(!a||!a->alive||!lcg_access_matches(a,g)) return 0;
    if(a->identity!=l->accessid) return 0;
    if(!arequire(a)) return 0;
    return !strcmp(a->profile,l->profile);
}
static int lrequire(lcg_live *l) {
    if(!lcg_live_valid(l)) { fault(l->context,"LL_IR_GRAPH_OWNER: liveness unavailable or expired"); return 0; }
    return 1;
}
int lcg_live_complete(lcg_live *l,lcg_int f) { if(!lrequire(l)) return 0; return !lpinned(l,f); }
static int ldomainstate(lcg_live *l,lcg_int b,lcg_int d,int after) {
    lcg_graph *g=l->owner;
    if(!lrequire(l)||!bounds(l->context,b,l->blocks,"LL_IR_GRAPH_ID: entity outside index")||!bounds(l->context,d,l->slots,"LL_IR_GRAPH_ID: entity outside index")) return 0;
    if(G(g,G_BLOCKFN,b)!=lcg_access_domainfunction(l->projection,d)) return 0;
    if(lpinned(l,lcg_access_domainfunction(l->projection,d))) return 1;
    return (after ? l->out : l->in)[(size_t)((b-1)*l->slots+d-1)];
}
int lcg_live_domainin(lcg_live *l,lcg_int b,lcg_int d) { return ldomainstate(l,b,d,0); }
int lcg_live_domainout(lcg_live *l,lcg_int b,lcg_int d) { return ldomainstate(l,b,d,1); }
int lcg_live_domainpoint(lcg_live *l,lcg_int op,lcg_int d,int after) {
    lcg_graph *g=l->owner; lcg_access *a=l->projection; lcg_int b,current,querywork=0,amount,i,kind,limit; int killed;
    if(!lrequire(l)) return 0;
    b=G(g,G_OPBLOCK,op);
    if(!bounds(l->context,d,l->slots,"LL_IR_GRAPH_ID: entity outside index")) return 0;
    if(G(g,G_BLOCKFN,b)!=lcg_access_domainfunction(a,d)) return 0;
    if(lpinned(l,lcg_access_domainfunction(a,d))) return 1;
    if(!G(g,G_REACHABLE,b)) return 0;
    current=op; if(after) current=G(g,G_NEXTOP,current);
    while(current>0) {
        amount=lcg_access_accesses(a,current);
        if(amount==INT64_MAX) { fault(l->context,"LL_RESOURCE_LIMIT: ir.live.query work exhausted"); return 1; }
        amount++;
        if(!policycheck(l->context,"ir.live.query.work",l->worklimit,querywork,amount,1)) { fault(l->context,"LL_RESOURCE_LIMIT: ir.live.query work exhausted"); return 1; }
        querywork+=amount; killed=0; limit=lcg_access_accesses(a,current); COUNT(l->context,record_visits,1);
        for(i=1;i<=limit;i++) {
            COUNT(l->context,linear_probes,1);
            if(lcg_access_accessdomain(a,current,i)!=d) continue;
            kind=lcg_access_accesskind(a,current,i);
            if(kind==1||kind==2) return 1;
            if(kind==8) killed=1;
        }
        if(killed) return 0;
        current=G(g,G_NEXTOP,current);
    }
    return lcg_live_domainout(l,b,d);
}
int lcg_live_domainedge(lcg_live *l,lcg_int op,lcg_int ordinal,lcg_int d) {
    lcg_graph *g=l->owner; lcg_access *a=l->projection; lcg_int b,target,count;int incoming;
    if(!lrequire(l)) return 0;
    if(!bounds(l->context,op,G(g,G_OPERATIONS,0),"LL_IR_GRAPH_ID: entity outside index")||!bounds(l->context,d,l->slots,"LL_IR_GRAPH_ID: entity outside index")) return 0;
    b=G(g,G_OPBLOCK,op);
    if(G(g,G_NEXTOP,op)!=0) { fault(l->context,"LL_IR_EDGE_ID: liveness edge source is not terminal"); return 0; }
    if(!bounds(l->context,ordinal,G(g,G_SUCCESSORS,b),"LL_IR_GRAPH_ID: entity outside index")) return 0;
    if(G(g,G_BLOCKFN,b)!=lcg_access_domainfunction(a,d)) return 0;
    if(lpinned(l,lcg_access_domainfunction(a,d))) return 1;
    if(!G(g,G_REACHABLE,b)) return 0;
    target=G_SUCCESSOR(g,b,ordinal); incoming=lcg_live_domainin(l,target,d);
    count=lcg_access_edgeaccesses(a,op,ordinal);
    /* Three source calls in the successful inline guard, a fourth on fallback. */
    COUNT(l->context,allowance_checks,1);
    if(count>=0) {
        count=lcg_access_edgeaccesses(a,op,ordinal);
        if(count<=(INT64_MAX-1)/3) {
            count=lcg_access_edgeaccesses(a,op,ordinal);
            if(1+count*3<=l->worklimit) goto edge_admitted;
        }
    }
    if(!lcg_admit(l->context,"ir.live.edge.work",l->worklimit,1,lcg_access_edgeaccesses(a,op,ordinal),3)) {
        fault(l->context,"LL_RESOURCE_LIMIT: ir.live.edge query work exhausted"); return 0;
    }
edge_admitted:
    return lcg_access_edgehas(a,op,ordinal,d,1)||lcg_access_edgehas(a,op,ordinal,d,2)||
           (incoming&&!lcg_access_edgehas(a,op,ordinal,d,8));
}
void lcg_live_release(lcg_live *l) {
    free(l->profile); free(l->in); free(l->out); memset(l,0,sizeof(*l));
}
/* Native packet safety is checked once, before the selected pass. The Rexx
 * index has already passed its own construction/schema checks at this point.
 * No opcode meaning is introduced here: the core ordinal checks above are
 * copied from access.prepare(), not a native opcode policy catalogue. */
static int table(const lcg_vec *v,lcg_int n) {
    return n>=0 && v->n==n && (!n||v->v);
}
static int range(lcg_int value,lcg_int maximum) { return value>=1&&value<=maximum; }
int lcg_graph_admit(lcg_graph *g) {
    lcg_context *c=g->context; lcg_int b,op,d,i,j,n,predn,start,count,first,last,current,visits;
    lcg_vec seen={0}; int ok=0;
    const lcg_vec *blocktables[]={&g->blockfn,&g->firstop,&g->lastop,&g->succstart,&g->succcount,
        &g->predstart,&g->predcount,&g->reachable};
    const lcg_vec *optables[]={&g->opblock,&g->opcode,&g->opslot,&g->nextop};
    size_t k;
    g->admitted=0;
    if(g->functions<0||g->blocks<0||g->operations<0||g->slots<0||
       !g->stamp||!g->module||!g->stamp->alive||!g->module->alive||
       g->stamp->revision!=g->module_identity || (g->typed!=0&&g->typed!=1)) goto invalid;
    for(k=0;k<sizeof(blocktables)/sizeof(*blocktables);k++) if(!table(blocktables[k],g->blocks)) goto invalid;
    for(k=0;k<sizeof(optables)/sizeof(*optables);k++) if(!table(optables[k],g->operations)) goto invalid;
    if(!table(&g->slotfn,g->slots)||!table(&g->pinned,g->functions)||
       g->edgeto.n<0||!table(&g->edgeto,g->edgeto.n)||
       !table(&g->preds,g->edgeto.n)||g->rpo.n<0||g->rpo.n>g->blocks||!table(&g->rpo,g->rpo.n)) goto invalid;
    for(i=1;i<=g->functions;i++) if(at(&g->pinned,i)!=0&&at(&g->pinned,i)!=1) goto invalid;
    for(d=1;d<=g->slots;d++) if(!range(at(&g->slotfn,d),g->functions)) goto invalid;
    for(op=1;op<=g->operations;op++) {
        if(!range(at(&g->opblock,op),g->blocks)||at(&g->opcode,op)<1||
           at(&g->opslot,op)<0||at(&g->opslot,op)>g->slots||
           at(&g->nextop,op)<0||at(&g->nextop,op)>g->operations) goto invalid;
        if(at(&g->opslot,op)>0 && at(&g->slotfn,at(&g->opslot,op))!=at(&g->blockfn,at(&g->opblock,op))) goto invalid;
    }
    n=0; predn=0;
    for(b=1;b<=g->blocks;b++) {
        if(!range(at(&g->blockfn,b),g->functions) ||
           (at(&g->reachable,b)!=0&&at(&g->reachable,b)!=1)) goto invalid;
        first=at(&g->firstop,b); last=at(&g->lastop,b);
        if(!range(first,g->operations)||!range(last,g->operations)) goto invalid;
        current=first; visits=0;
        while(current) {
            if(!range(current,g->operations)||at(&g->opblock,current)!=b||at(&seen,current)) goto invalid;
            if(!lcg_vec_set(c,&seen,current,1)) goto done;
            visits++; if(visits>g->operations) goto invalid;
            if(current==last) { if(at(&g->nextop,current)!=0) goto invalid; break; }
            current=at(&g->nextop,current);
        }
        if(!current) goto invalid;
        count=at(&g->succcount,b); start=at(&g->succstart,b);
        if(count<0||start<1||start-1>g->edgeto.n||count>g->edgeto.n-(start-1)) goto invalid;
        if(start!=n+1) goto invalid;
        n+=count;
        for(j=0;j<count;j++) {
            i=at(&g->edgeto,start+j);
            if(!range(i,g->blocks)||at(&g->blockfn,i)!=at(&g->blockfn,b)) goto invalid;
        }
        count=at(&g->predcount,b); start=at(&g->predstart,b);
        if(count<0||start<1||start-1>g->preds.n||count>g->preds.n-(start-1)) goto invalid;
        if(start!=predn+1) goto invalid;
        predn+=count;
        for(j=0;j<count;j++) {
            i=at(&g->preds,start+j);
            if(!range(i,g->blocks)||at(&g->blockfn,i)!=at(&g->blockfn,b)) goto invalid;
        }
    }
    if(n!=g->edgeto.n||predn!=g->edgeto.n) goto invalid;
    for(op=1;op<=g->operations;op++) if(!at(&seen,op)) goto invalid;
    lcg_vec_release(&seen);
    for(i=1;i<=g->rpo.n;i++) {
        b=at(&g->rpo,i);
        if(!range(b,g->blocks)||!at(&g->reachable,b)||at(&seen,b)) goto invalid;
        if(!lcg_vec_set(c,&seen,b,1)) goto done;
    }
    for(b=1;b<=g->blocks;b++) if((at(&g->reachable,b)!=0)!=(at(&seen,b)!=0)) goto invalid;
    lcg_vec_release(&seen);
    /* index.run appends successors in ascending source-block/ordinal order,
     * pushes each edge at its target's incoming head, then flattens that
     * chain. Its predecessor vector must therefore equal the reverse append
     * sequence, including each parallel edge. Check once at packet admission. */
    for(b=g->blocks;b>=1;b--) {
        for(j=at(&g->succcount,b);j>=1;j--) {
            d=at(&g->edgeto,at(&g->succstart,b)+j-1);
            i=at(&seen,d);
            if(i>=at(&g->predcount,d)||at(&g->preds,at(&g->predstart,d)+i)!=b) goto invalid;
            if(!lcg_vec_set(c,&seen,d,i+1)) goto done;
        }
    }
    for(b=1;b<=g->blocks;b++) if(at(&seen,b)!=at(&g->predcount,b)) goto invalid;

    if(g->typed) {
        if(!g->edgeprofile||g->profilecomplete.n<0||!table(&g->profilecomplete,g->profilecomplete.n)||
           !table(&g->profilesourceop,g->profilecomplete.n)) goto invalid;
        for(i=1;i<=g->profilecomplete.n;i++) {
            op=at(&g->profilesourceop,i);
            if(!range(op,g->operations)|| (at(&g->profilecomplete,i)!=0&&at(&g->profilecomplete,i)!=1)) goto invalid;
        }
    } else if(g->profilecomplete.n||g->profilesourceop.n) goto invalid;
    g->admitted=1; ok=1; goto done;
invalid:
    fault(c,"native.graph.packet.invalid");
done:
    lcg_vec_release(&seen); return ok;
}

int lcg_access_spend(lcg_access *a,lcg_int amount) { return aspend(a,amount); }

int lcg_graph_require(lcg_graph *g) { return grequire(g); }
lcg_int lcg_graph_opcode(lcg_graph *g,lcg_int op) { return G_OPCODE(g,op); }
