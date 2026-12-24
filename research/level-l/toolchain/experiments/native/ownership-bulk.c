/* cREXX License (MIT). Checked packet boundary around the shared kernel. */
#include "ownership-bulk.h"
#include <stdlib.h>
#include <string.h>

uint64_t ownership_read_word(const unsigned char *data, size_t word) {
    uint64_t value = 0; unsigned int b;
    for (b = 0; b < 8; b++) value |= (uint64_t)data[word * 8 + b] << (b * 8);
    return value;
}
void ownership_write_word(unsigned char *data, size_t word, uint64_t value) {
    unsigned int b;
    for (b = 0; b < 8; b++) data[word * 8 + b] = (unsigned char)(value >> (b * 8));
}
static int admitted(const unsigned char *data, size_t bytes, uint64_t h[16]) {
    unsigned char seen[3 * 4096 + 1] = {0};
    uint64_t r, f, bank, index, exposed = 0, owned = 0, words, edges, deps;
    size_t pos;
    if (!data || bytes < 16u * 8u || bytes % 8u) return 0;
    for (r = 0; r < 16; r++) h[r] = ownership_read_word(data, (size_t)r);
    if (h[0] != OWNERSHIP_REQUEST_MAGIC || h[1] != 1 || h[2] != 16 || h[6] != 1 ||
        !h[4] || !h[5] || !h[7] || h[8] < 1 || h[8] > 4096 || h[9] < 1 ||
        h[9] > h[8] + 1 || h[13] > 1 || h[14] > 1 || h[15] > 1) return 0;
    for (r = 1; r < 16; r++) if (h[r] > INT64_MAX) return 0;
    /* Bound each term before addition/multiplication and before any row read. */
    if (h[10] > 4*h[9] || h[11] > 4*h[9] || h[12] > 4*h[9]) return 0;
    edges = h[10] + h[11] + h[12];
    if (edges + h[9] > 4*h[9]) return 0;
    words = 16 + 7*h[9] + 2*edges;
    if (h[3] != words || words != bytes / 8u) return 0;
    for (r = 0; r < h[9]; r++) {
        pos = 16u + (size_t)r * 7u;
        bank = ownership_read_word(data,pos); index = ownership_read_word(data,pos+1);
        if (bank < 1 || bank > 3 || (bank == 3 ? index != 0 : index >= h[8])) return 0;
        if (seen[(bank-1)*h[8]+index]) return 0;
        seen[(bank-1)*h[8]+index] = 1;
        if (bank == 1) owned++;
        if (bank == 3 && ++exposed > 1) return 0;
        for (f = 0; f < FACETS; f++) if (ownership_read_word(data,pos+2+(size_t)f) > 2) return 0;
        if (bank != 1 && (ownership_read_word(data,pos+2+V) != 2 ||
                         ownership_read_word(data,pos+2+C) != 2)) return 0;
    }
    deps = 7*h[10] + 2*h[9] + exposed*(1+3*owned) + h[11] + h[12];
    if (deps > 16*h[9]+16) return 0;
    pos = 16u + (size_t)h[9]*7u;
    for (; pos < (size_t)words; pos++) {
        r = ownership_read_word(data,pos);
        if (r < 1 || r > h[9]) return 0;
    }
    return 1;
}
static void import_edges(Kernel *k, const unsigned char *data, size_t *pos, int kind, int rows) {
    int e, d, s, dr, sr;
    for (e = 0; e < rows && !k->error; e++) {
        d = (int)ownership_read_word(data,(*pos)++); s = (int)ownership_read_word(data,(*pos)++);
        dr = ownership_rootnode(k,k->bank[d],k->index[d]);
        sr = ownership_rootnode(k,k->bank[s],k->index[s]);
        ownership_task(k,kind,dr,sr);
    }
}
int ownership_bulk_process(const void *request, size_t bytes, void **reply, size_t *reply_bytes) {
    const unsigned char *data = request;
    unsigned char *output = NULL;
    Kernel k = {0}; uint64_t h[16], counters[17];
    size_t pos, words; int r, f, status;
    if (!reply || !reply_bytes) return OWNERSHIP_INVALID;
    *reply = NULL; *reply_bytes = 0;
    if (!admitted(data,bytes,h)) return OWNERSHIP_INVALID;
    k.size = (int)h[8]; k.roots = (int)h[9]; k.worklist = (int)h[13];
    k.dense = (int)h[14]; k.counts = (int)h[15]; k.phase = 1;
    k.bank = ownership_cells(&k,k.roots+1,sizeof(int));
    k.index = ownership_cells(&k,k.roots+1,sizeof(int));
    k.owned = ownership_cells(&k,k.roots+1,sizeof(int));
    k.state = ownership_cells(&k,k.roots*FACETS+1,sizeof(int));
    if (k.dense) k.map = ownership_cells(&k,k.size*3+1,sizeof(int));
    if (k.error) goto done;
    for (r = 1; r <= k.roots; r++) {
        pos = 16u + (size_t)(r-1)*7u;
        (void)ownership_rootnode(&k,(int)ownership_read_word(data,pos),(int)ownership_read_word(data,pos+1));
        for (f = 0; f < FACETS; f++) k.state[ownership_cell(r,f)] = (int)ownership_read_word(data,pos+2+(size_t)f);
    }
    k.phase = 2; k.tasks = ownership_cells(&k,k.roots*4+1,sizeof(Task));
    if (k.error) goto done;
    pos = 16u + (size_t)k.roots*7u;
    import_edges(&k,data,&pos,ALIAS,(int)h[10]); k.alias_count = k.task_count;
    for (r = 1; r <= k.roots; r++) ownership_task(&k,NODE,r,0);
    import_edges(&k,data,&pos,PAYLOAD,(int)h[11]); k.payload_count = (int)h[11];
    import_edges(&k,data,&pos,COPY,(int)h[12]); k.copy_count = (int)h[12];
    ownership_dependencies(&k); ownership_closure(&k);
    if (k.error) goto done;
    words = 16u + 17u + (size_t)k.roots*FACETS;
    output = ownership_cells(&k,words,8);
    if (k.error) goto done;
    ownership_write_word(output,0,OWNERSHIP_REPLY_MAGIC);
    ownership_write_word(output,1,1); ownership_write_word(output,2,16); ownership_write_word(output,3,words);
    for (r = 4; r <= 7; r++) ownership_write_word(output,(size_t)r,h[r]);
    ownership_write_word(output,8,(uint64_t)k.roots); ownership_write_word(output,9,(uint64_t)k.task_count);
    ownership_write_word(output,10,(uint64_t)k.dep_count);
    for (r = 11; r <= 13; r++) ownership_write_word(output,(size_t)r,h[r-1]);
    ownership_write_word(output,14,17);
    ownership_write_word(output,15,(uint64_t)(k.worklist+2*k.dense+4*k.counts));
    for (r = 1; r <= k.roots; r++) for (f = 0; f < FACETS; f++) {
        ownership_write_word(output,33u+(size_t)(r-1)*FACETS+(size_t)f,(uint64_t)ownership_at(&k,r,f));
        if (k.counts) k.snapshot_cells++;
    }
    counters[0]=k.census_probes; counters[1]=k.edge_probes; counters[2]=k.root_lookups; counters[3]=k.root_creates;
    counters[4]=k.node_apps; counters[5]=k.alias_apps; counters[6]=k.payload_apps; counters[7]=k.copy_apps;
    counters[8]=k.exposed_probes; counters[9]=k.changes; counters[10]=k.sweeps; counters[11]=k.pushes;
    counters[12]=k.pops; counters[13]=k.dedups; counters[14]=k.dep_visits; counters[15]=k.snapshot_cells; counters[16]=k.dependency_arcs;
    for (r = 0; r < 17; r++) ownership_write_word(output,16u+(size_t)r,counters[r]);
    *reply = output; *reply_bytes = words*8u; output = NULL;
done:
    status = k.error; free(output); ownership_release(&k); return status;
}
int ownership_bulk_capabilities(void **reply, size_t *reply_bytes) {
    static const uint64_t values[] = {OWNERSHIP_CAPS_MAGIC,1,16,16,17,5,4096,4097,4,16,16,3,3,1,0,0};
    unsigned char *data; size_t i;
    if (!reply || !reply_bytes) return OWNERSHIP_INVALID;
    *reply = NULL; *reply_bytes = 0; data = calloc(16,8);
    if (!data) return OWNERSHIP_NOMEM;
    for (i = 0; i < 16; i++) ownership_write_word(data,i,values[i]);
    *reply = data; *reply_bytes = 16*8; return OWNERSHIP_OK;
}
