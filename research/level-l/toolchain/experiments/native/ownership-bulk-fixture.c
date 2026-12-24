/* cREXX License (MIT). Fixture construction is not part of the provider. */
#include "ownership-bulk-fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void edge(unsigned char *data, size_t *pos, int d, int s) {
    ownership_write_word(data,(*pos)++,(uint64_t)d); ownership_write_word(data,(*pos)++,(uint64_t)s);
}
int ownership_fixture_packet(int size, int fixture, int worklist, int dense, int counts, void **data, size_t *bytes) {
    int roots = size+(fixture==2), aliases = fixture==2 ? size/8*3 : 0;
    int payloads = fixture==2 ? aliases : size-1, copies = payloads;
    size_t words = 16u+(size_t)roots*7u+2u*(size_t)(aliases+payloads+copies), pos;
    unsigned char *p = calloc(words,8); int r, b, s, bank, index;
    uint64_t header[16] = {OWNERSHIP_REQUEST_MAGIC,1,16,0,1,1,1,1,0,0,0,0,0,0,0,0};
    *data = NULL; *bytes = 0;
    if (!p) return OWNERSHIP_NOMEM;
    header[3]=words; header[8]=(uint64_t)size; header[9]=(uint64_t)roots;
    header[10]=(uint64_t)aliases; header[11]=(uint64_t)payloads; header[12]=(uint64_t)copies;
    header[13]=(uint64_t)worklist; header[14]=(uint64_t)dense; header[15]=(uint64_t)counts;
    for (r=0;r<16;r++) ownership_write_word(p,(size_t)r,header[r]);
    for (r=1;r<=roots;r++) {
        bank=1; index=r-1;
        if (fixture==2 && r==roots) {bank=3;index=0;}
        else if (fixture==2 && (r-1)%8==6) {bank=2;index=(r-1)/8;}
        pos=16u+(size_t)(r-1)*7u;
        ownership_write_word(p,pos,(uint64_t)bank); ownership_write_word(p,pos+1,(uint64_t)index);
        if (bank!=1) { ownership_write_word(p,pos+2+V,2); ownership_write_word(p,pos+2+C,2); }
        if (fixture==2) {
            if (r<roots && ((r-1)%8==0 || (r-1)%8==6)) ownership_write_word(p,pos+2+I,1);
            if (r==roots) { ownership_write_word(p,pos+2+I,2); ownership_write_word(p,pos+2+P,1); ownership_write_word(p,pos+2+W,1); }
        } else if (r==1) { ownership_write_word(p,pos+2+P,1); ownership_write_word(p,pos+2+C,2); }
    }
    pos=16u+(size_t)roots*7u;
    if (fixture==2) for (b=0;b<size;b+=8) { edge(p,&pos,b+1,b+2); edge(p,&pos,b+4,b+5); edge(p,&pos,b+7,b+6); }
    if (fixture==2) for (b=0;b<size;b+=8) { edge(p,&pos,b+3,b+2); edge(p,&pos,b+3,roots); edge(p,&pos,b+1,b+3); }
    else for (r=1;r<size;r++) { s=fixture==1 ? size-r : r; edge(p,&pos,s+1,s); }
    if (fixture==2) for (b=0;b<size;b+=8) { edge(p,&pos,b+4,b+3); edge(p,&pos,b+4,roots); edge(p,&pos,b+1,b+2); }
    else for (r=1;r<size;r++) { s=fixture==1 ? size-r : r; edge(p,&pos,s+1,s); }
    *data=p; *bytes=words*8; return OWNERSHIP_OK;
}
static int expected(int fixture, int roots, int root, int facet) {
    static const int mixed[8][5]={{2,2,2,1,1},{2,2,2,1,1},{0,2,2,0,0},{0,0,0,2,2},{0,0,0,2,2},{2,1,1,1,1},{1,0,2,0,2},{0,0,0,0,0}};
    static const int exposed[5]={2,1,2,1,2};
    if (fixture==2) return root==roots ? exposed[facet] : mixed[(root-1)%8][facet];
    if (facet==I) return 0;
    if (facet==P || facet==V) return 1;
    if (facet==W && root==1) return 0;
    return 2;
}
int ownership_fixture_verify(const void *request, const void *reply, size_t bytes, int fixture, uint64_t *digest) {
    const unsigned char *p=request,*out=reply; uint64_t roots=ownership_read_word(p,9),r,f,value,owned=0,exposed=0,deps;
    int failures=0; *digest=0;
    for(r=0;r<roots;r++) { value=ownership_read_word(p,16u+(size_t)r*7u); owned+=value==1; exposed+=value==3; }
    deps=7*ownership_read_word(p,10)+2*roots+exposed*(1+3*owned)+ownership_read_word(p,11)+ownership_read_word(p,12);
    if (!out || bytes!=(33u+5u*roots)*8u) return 1;
    if (ownership_read_word(out,0)!=OWNERSHIP_REPLY_MAGIC || ownership_read_word(out,1)!=1 ||
        ownership_read_word(out,2)!=16 || ownership_read_word(out,3)!=bytes/8 || ownership_read_word(out,8)!=roots ||
        ownership_read_word(out,9)!=roots+ownership_read_word(p,10)+ownership_read_word(p,11)+ownership_read_word(p,12) ||
        ownership_read_word(out,14)!=17 || ownership_read_word(out,15)!=ownership_read_word(p,13)+2*ownership_read_word(p,14)+4*ownership_read_word(p,15)) failures++;
    if (ownership_read_word(out,10)!=(ownership_read_word(p,13)?deps:0)) failures++;
    for (r=4;r<=7;r++) if (ownership_read_word(out,(size_t)r)!=ownership_read_word(p,(size_t)r)) failures++;
    for (r=11;r<=13;r++) if (ownership_read_word(out,(size_t)r)!=ownership_read_word(p,(size_t)r-1)) failures++;
    for (r=1;r<=roots;r++) for (f=0;f<5;f++) {
        value=ownership_read_word(out,33u+(size_t)(r-1)*5u+(size_t)f);
        if (value!=(uint64_t)expected(fixture,(int)roots,(int)r,(int)f)) failures++;
        *digest=(*digest*131+value+1)%1000000007;
    }
    if (!ownership_read_word(p,15)) {
        for (r=16;r<33;r++) if (ownership_read_word(out,(size_t)r)) failures++;
    } else {
        if (ownership_read_word(out,18)!=roots+2*(ownership_read_word(p,10)+ownership_read_word(p,11)+ownership_read_word(p,12)) ||
            ownership_read_word(out,19)!=roots || ownership_read_word(out,31)!=5*roots) failures++;
        if (ownership_read_word(out,25)>10*roots || ownership_read_word(out,26)>10*roots+1 ||
            ownership_read_word(out,28)>ownership_read_word(out,9)+2*deps ||
            ownership_read_word(out,32)!=(ownership_read_word(p,13)?deps:0)) failures++;
        if (ownership_read_word(p,13) && ownership_read_word(out,27)!=ownership_read_word(out,28)) failures++;
    }
    return failures;
}
static int refused(unsigned char *data,size_t bytes) {
    void *out=NULL; size_t outbytes=0; int status=ownership_bulk_process(data,bytes,&out,&outbytes);
    int okay=status==OWNERSHIP_INVALID && !out && !outbytes; free(out); return !okay;
}
int ownership_bulk_checks(void) {
    unsigned char *packet=NULL,*bad=NULL,*saved=NULL,*out=NULL,*held=NULL;
    size_t bytes=0,outbytes=0,heldbytes=0; int failures=0,c; uint64_t digest;
    if (ownership_fixture_packet(8,2,1,1,1,(void **)&packet,&bytes)) return 1;
    bad=malloc(bytes); saved=malloc(bytes); if (!bad || !saved) {failures++;goto done;}
    memcpy(saved,packet,bytes);
    for (c=0;c<14;c++) {
        memcpy(bad,packet,bytes);
        switch(c) {
        case 0: failures+=refused(bad,bytes-1);continue;
        case 1: ownership_write_word(bad,0,0);break;
        case 2: ownership_write_word(bad,1,2);break;
        case 3: ownership_write_word(bad,3,UINT64_MAX);break;
        case 4: ownership_write_word(bad,4,0);break;
        case 5: ownership_write_word(bad,6,2);break;
        case 6: ownership_write_word(bad,8,4097);break;
        case 7: ownership_write_word(bad,13,2);break;
        case 8: ownership_write_word(bad,14,2);break;
        case 9: ownership_write_word(bad,15,2);break;
        case 10: ownership_write_word(bad,16+7+1,0);break; /* duplicate root key */
        case 11: ownership_write_word(bad,16+2,3);break;
        case 12: ownership_write_word(bad,16+6*7+2+V,1);break; /* unowned prefix */
        default: ownership_write_word(bad,16+9*7,0);break;
        }
        failures+=refused(bad,bytes);
    }
    if (ownership_bulk_process(packet,bytes,(void **)&held,&heldbytes)) {failures++;goto done;}
    failures+=ownership_fixture_verify(packet,held,heldbytes,2,&digest);
    if (memcmp(packet,saved,bytes)) failures++;
    if (ownership_bulk_process(packet,bytes,(void **)&out,&outbytes)) {failures++;goto done;}
    if (heldbytes!=outbytes || memcmp(out,held,heldbytes) || out==held) failures++;
    if (memcmp(packet,saved,bytes)) failures++;
    out[0]^=1; if (held[0]==out[0]) failures++;
    free(out);out=NULL;
    /* Nonpreset two-root facts; then mutate a seed and a supplied edge. */
    free(packet); packet=calloc(34,8); bytes=34*8;
    if (!packet) {failures++;goto done;}
    { const uint64_t words[34]={OWNERSHIP_REQUEST_MAGIC,1,16,34,7,8,1,9,2,2,0,1,1,1,1,1,
        1,0,0,2,0,0,1, 1,1,0,0,0,0,0, 2,1,2,1};
      size_t w; for(w=0;w<34;w++) ownership_write_word(packet,w,words[w]); }
    for(c=0;c<3;c++) {
        if(c==1) ownership_write_word(packet,19,1);
        if(c==2) ownership_write_word(packet,30,1); /* payload self-edge leaves root2 P/V zero */
        if(ownership_bulk_process(packet,bytes,(void **)&out,&outbytes)) {failures++;continue;}
        { const int oracle[3][10]={{0,2,2,0,1,0,2,2,1,1},{0,1,1,0,1,0,1,1,1,1},{0,1,1,0,1,0,0,0,1,1}};
          size_t w; for(w=0;w<10;w++) if(ownership_read_word(out,33+w)!=(uint64_t)oracle[c][w]) failures++; }
        free(out);out=NULL;
    }
done:
    free(packet);free(bad);free(saved);free(out);free(held);return failures;
}
