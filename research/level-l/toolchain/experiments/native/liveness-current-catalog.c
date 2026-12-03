/* cREXX License (MIT). Separate immutable input for the opt-in C2 control. */
#include "liveness-current.h"
#include "../../../../../tools/rxas-catalog-liveness.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t read32(const unsigned char *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int refused(lc_typed_catalog *catalog,const char *why) {
    free(catalog->bytes.p);catalog->bytes.p=NULL;catalog->bytes.n=0;
    catalog->error=why;catalog->valid=0;return 0;
}
void lc_typed_catalog_release(lc_typed_catalog *catalog) {
    if(catalog) { free(catalog->bytes.p);memset(catalog,0,sizeof(*catalog)); }
}
int lc_typed_catalog_read(lc_typed_catalog *catalog,const char *path) {
    FILE *file;long size;unsigned char *p;uint32_t pool,next;size_t i,op;
    static const struct { uint32_t column,kind,offset; } fields[]={
#define TYPED_FIELD(column,kind,offset) {column,LL_RXAS_TYPED_##kind,offset},
        LL_RXAS_LIVENESS_FIELDS(TYPED_FIELD)
#undef TYPED_FIELD
    };
    if(!catalog||!path) return 0;
    if(catalog->bytes.p) { catalog->error="native.current.typed.already.loaded";return 0; }
    catalog->error=NULL;catalog->valid=0;
    file=fopen(path,"rb");if(!file) return refused(catalog,"native.current.typed.open");
    if(fseek(file,0,SEEK_END)||(size=ftell(file))<0||size<(long)LL_RXAS_TYPED_ROWS||size>(long)LL_RXAS_TYPED_LIMIT||fseek(file,0,SEEK_SET)) {
        fclose(file);return refused(catalog,"native.current.typed.extent");
    }
    catalog->bytes.p=malloc((size_t)size);catalog->bytes.n=(size_t)size;
    if(!catalog->bytes.p) { fclose(file);return refused(catalog,"native.current.typed.allocation"); }
    if(fread(catalog->bytes.p,1,(size_t)size,file)!=(size_t)size) {
        fclose(file);return refused(catalog,"native.current.typed.truncated");
    }
    if(fgetc(file)!=EOF||ferror(file)) { fclose(file);return refused(catalog,"native.current.typed.trailing"); }
    if(fclose(file)) return refused(catalog,"native.current.typed.close");
    p=catalog->bytes.p;
    if(memcmp(p,LL_RXAS_TYPED_MAGIC,8)||read32(p+8)!=LL_RXAS_TYPED_VERSION||
       read32(p+12)!=LL_RXAS_TYPED_HEADER||read32(p+16)!=(uint32_t)size||
       read32(p+24)!=LL_RXAS_TYPED_FIELDS||read32(p+28)!=LL_RXAS_TYPED_STRIDE||
       read32(p+36)!=LL_RXAS_TYPED_DIRECTORY||read32(p+40)!=LL_RXAS_TYPED_ROWS||
       read32(p+52)||read32(p+56)||read32(p+60)) return refused(catalog,"native.current.typed.header");
    catalog->opcode_count=read32(p+20);catalog->rawrows_bytes=read32(p+32);
    catalog->vector_offset=pool=read32(p+44);catalog->vector_count=read32(p+48);
    if(!catalog->opcode_count||!catalog->rawrows_bytes||catalog->opcode_count>((uint32_t)size-LL_RXAS_TYPED_ROWS)/LL_RXAS_TYPED_STRIDE||
       pool!=LL_RXAS_TYPED_ROWS+catalog->opcode_count*LL_RXAS_TYPED_STRIDE||
       pool>(uint32_t)size||catalog->vector_count>((uint32_t)size-pool)/8||
       pool+catalog->vector_count*8!=(uint32_t)size) return refused(catalog,"native.current.typed.dimensions");
    for(i=0;i<64;i++) if(!((p[64+i]>='0'&&p[64+i]<='9')||(p[64+i]>='a'&&p[64+i]<='f')))
        return refused(catalog,"native.current.typed.fingerprint");
    for(i=0;i<LL_RXAS_TYPED_FIELDS;i++) {
        const unsigned char *entry=p+LL_RXAS_TYPED_DIRECTORY+i*LL_RXAS_TYPED_DIRECTORY_STRIDE;
        if(read32(entry)!=fields[i].column||read32(entry+4)!=fields[i].kind||
           read32(entry+8)!=fields[i].offset||read32(entry+12)) return refused(catalog,"native.current.typed.directory");
    }
    next=pool;
    for(op=0;op<catalog->opcode_count;op++) for(i=0;i<LL_RXAS_TYPED_FIELDS;i++) {
        const unsigned char *cell=p+LL_RXAS_TYPED_ROWS+op*LL_RXAS_TYPED_STRIDE+fields[i].offset;
        uint32_t first,count;
        if(fields[i].kind==LL_RXAS_TYPED_SCALAR) continue;
        first=read32(cell);count=read32(cell+4);
        if(fields[i].kind==LL_RXAS_TYPED_VECTOR) {
            if(first!=next||first<pool||first>(uint32_t)size||count>((uint32_t)size-first)/8)
                return refused(catalog,"native.current.typed.vector");
            next=first+count*8;
        } else if(!count||first>catalog->rawrows_bytes||count>catalog->rawrows_bytes-first)
            return refused(catalog,"native.current.typed.span");
    }
    if(next!=(uint32_t)size) return refused(catalog,"native.current.typed.vector.coverage");
    catalog->valid=1;return 1;
}
int lc_typed_catalog_admit(lc_state *s) {
    const lc_typed_catalog *catalog=s->typed_catalog;const lc_catalog *raw=&s->data._catalog;
    if(!catalog||!catalog->valid) return lc_reject(s,"native.current.typed.not.loaded");
    if(raw->_rowindex.n%8||raw->_rowindex.n/8!=catalog->opcode_count||raw->_rows.n!=catalog->rawrows_bytes||
       !raw->_fingerprint||strlen(raw->_fingerprint)!=64||memcmp(raw->_fingerprint,catalog->bytes.p+64,64))
        return lc_reject(s,"native.current.typed.owner");
    s->typed_bound=1;return 1;
}
