/* cREXX License (MIT). Direct control using the identical RXPA packet boundary. */
#define _POSIX_C_SOURCE 200809L
#include "ownership-bulk-fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint64_t now_ns(void) {
    struct timespec t; if(clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (uint64_t)t.tv_sec*1000000000+(uint64_t)t.tv_nsec;
}
static int number(const char *s) { char *end; long n=strtol(s,&end,10);return !*s || *end || n<0 || n>4096 ? -1 : (int)n; }
static int direct_call(const void *packet,size_t bytes,void **reply,size_t *reply_bytes,int matched) {
    void *captured=NULL,*native=NULL,*published=NULL;size_t native_bytes=0;int status;
    if(!matched) return ownership_bulk_process(packet,bytes,reply,reply_bytes);
    *reply=NULL;*reply_bytes=0;
    captured=malloc(bytes);if(!captured) return OWNERSHIP_NOMEM;
    memcpy(captured,packet,bytes);
    status=ownership_bulk_process(captured,bytes,&native,&native_bytes);free(captured);
    if(status) return status;
    published=malloc(native_bytes);
    if(!published) {free(native);return OWNERSHIP_NOMEM;}
    memcpy(published,native,native_bytes);free(native);
    *reply=published;*reply_bytes=native_bytes;return OWNERSHIP_OK;
}
int main(int argc,char **argv) {
    int size=32,fixture=0,worklist=1,dense=1,counts=1,iterations=1,checks=1,matched=1,a,it,failures=0,status;
    const char *name="forward",*algorithm="worklist",*index="dense",*boundary="matched";
    void *packet=NULL,*reply=NULL,*lastgood=NULL; size_t bytes=0,reply_bytes=0;
    uint64_t started,elapsed,first=0,call_started,first_call=0,digest=0,counters[17]={0},dimensions[6]={0};
    for(a=1;a<argc;a+=2) {
        if(a+1==argc) goto usage;
        if(!strcmp(argv[a],"--size")) size=number(argv[a+1]);
        else if(!strcmp(argv[a],"--case")) name=argv[a+1];
        else if(!strcmp(argv[a],"--algorithm")) algorithm=argv[a+1];
        else if(!strcmp(argv[a],"--index")) index=argv[a+1];
        else if(!strcmp(argv[a],"--counts")) counts=number(argv[a+1]);
        else if(!strcmp(argv[a],"--iterations")) iterations=number(argv[a+1]);
        else if(!strcmp(argv[a],"--checks")) checks=number(argv[a+1]);
        else if(!strcmp(argv[a],"--boundary")) boundary=argv[a+1];
        else goto usage;
    }
    if(!strcmp(name,"forward")) fixture=0;else if(!strcmp(name,"reverse")) fixture=1;else if(!strcmp(name,"feedback")) fixture=2;else goto usage;
    if(!strcmp(algorithm,"worklist")) worklist=1;else if(!strcmp(algorithm,"sweep")) worklist=0;else goto usage;
    if(!strcmp(index,"dense")) dense=1;else if(!strcmp(index,"linear")) dense=0;else goto usage;
    if(!strcmp(boundary,"matched")) matched=1;else if(!strcmp(boundary,"raw")) matched=0;else goto usage;
    if(size<8 || (fixture==2 && size%8) || counts<0 || counts>1 || iterations<1 || checks<0 || checks>1) goto usage;
    started=now_ns();
    for(it=0;it<iterations;it++) {
        status=ownership_fixture_packet(size,fixture,worklist,dense,counts,&packet,&bytes);
        if(status) {failures++;break;}
        call_started=it==0 ? now_ns() : 0;
        status=direct_call(packet,bytes,&reply,&reply_bytes,matched);
        if(it==0) first_call=now_ns()-call_started;
        if(status) {failures++;free(packet);packet=NULL;break;}
        status=ownership_fixture_verify(packet,reply,reply_bytes,fixture,&digest);
        if(status) {failures+=status;free(packet);free(reply);packet=reply=NULL;break;}
        if(matched) {
            lastgood=malloc(reply_bytes);
            if(!lastgood) {failures++;free(packet);free(reply);packet=reply=NULL;break;}
            memcpy(lastgood,reply,reply_bytes);
        } else lastgood=reply;
        for(a=0;a<17;a++) counters[a]=ownership_read_word(lastgood,16u+(size_t)a);
        for(a=0;a<6;a++) dimensions[a]=ownership_read_word(lastgood,8u+(size_t)a);
        free(packet);packet=NULL;if(matched) free(reply);reply=NULL;free(lastgood);lastgood=NULL;
        if(it==0) first=now_ns()-started;
    }
    elapsed=now_ns()-started;
    if(checks) failures+=ownership_bulk_checks();
    printf("OWNERSHIP_BULK|engine=C|status=%s|boundary=%s|case=%s|size=%d|algorithm=%s|index=%s|counts=%d|iterations=%d|counter.scope=owner"
      "|roots=%llu|tasks=%llu|dependencies=%llu|aliases=%llu|payloads=%llu|copies=%llu",
      failures?"failed":"ok",boundary,name,size,algorithm,index,counts,iterations,
      (unsigned long long)dimensions[0],(unsigned long long)dimensions[1],(unsigned long long)dimensions[2],
      (unsigned long long)dimensions[3],(unsigned long long)dimensions[4],(unsigned long long)dimensions[5]);
    {static const char *names[17]={"root.probes.census","root.probes.edges","root.lookups","root.creates","node.applications","alias.applications","payload.applications","copy.applications","exposed.probes","facet.changes","sweeps","queue.pushes","queue.pops","queue.dedups","dependency.visits","snapshot.cells","dependency.arcs"};
     for(a=0;a<17;a++) printf("|%s=%llu",names[a],(unsigned long long)counters[a]);}
    printf("|digest=%llu|first.owner.us=%.3f|first.native.us=%.3f|batch.wall.us=%.3f|steady.wall.us=%.3f|batch.wall.scope=batch.including.first|failures=%d\n",
      (unsigned long long)digest,(double)first/1000,(double)first_call/1000,(double)elapsed/1000,
      (double)(elapsed>=first?elapsed-first:0)/1000,failures);
    return failures?1:0;
usage:
    fputs("usage: ownership-bulk-direct [--size 8..4096] [--case forward|reverse|feedback] [--algorithm sweep|worklist] [--index linear|dense] [--counts 0|1] [--iterations 1..4096] [--checks 0|1] [--boundary matched|raw]\n",stderr);return 2;
}
