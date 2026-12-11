/* cREXX License (MIT). Private faithful C0 cleanup.liveness comparison.
 * Policy and meanings remain in the captured shared schema/catalogue/profile.
 * This ports the current loop/copy/search roles, not a predecoded algorithm.
 * Owning source: lltargetcleanup.crexx liveness and the named helper methods.
 */
#define _POSIX_C_SOURCE 200809L
#include "liveness-current.h"
#if LC_TYPED_CATALOG
#include "../../../../../tools/rxas-catalog-liveness.h"
#endif
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if LC_PHASE_TIMERS
#include <time.h>
#endif

#ifndef LC_NUTF8
#define LC_NUTF8 0
#endif
#if !LC_NUTF8
#include "utf.h"
#endif

typedef struct { lcg_int id, identity; } record;
typedef struct { lcg_int function, header, identity; } body;
typedef struct { lc_operand *v; lcg_int n, capacity; } operands;
static char *word(lc_state *,const char *,lcg_int);
#define REQUEST(s) (&(s)->data._request)
#define ARENA(s) (&REQUEST(s)->_current._graph._store)
#define SCHEMA(s) (&ARENA(s)->_contract._data)
static const char *str(const char *p) { return p ? p : ""; }
static lcg_int va(const lcg_vec *v,lcg_int i) { return i==0 ? v->n : i>0&&i<=v->n ? v->v[i] : 0; }
static int good(lc_state *s) { return !s->error&&!s->context.fault; }
static int fail(lc_state *s,const char *reason) { return lc_reject(s,reason); }
static int check(lc_state *s,int condition,const char *reason) { return condition ? 1 : fail(s,reason); }
#if LC_PHASE_TIMERS
/* Separate diagnostic image: six coarse boundaries, no accessor clocks. */
static int phaseclock(lc_state *s,uint64_t *value) {
    struct timespec time;
    if(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&time)) return fail(s,"native.current.phase.clock");
    *value=(uint64_t)time.tv_sec*UINT64_C(1000000000)+(uint64_t)time.tv_nsec;return 1;
}
static int phaseclose(lc_state *s,unsigned phase,uint64_t *mark) {
    uint64_t finish;if(!phaseclock(s,&finish)) return 0;
    s->phase_ns[phase]=finish-*mark;*mark=finish;s->phase_completed=phase+1;return 1;
}
#endif
static void *allocate(lc_state *s,size_t n,size_t width) {
    void *p;
    if(width&&n>SIZE_MAX/width) { fail(s,"native.current.allocation.overflow"); return NULL; }
    p=calloc(n?n:1,width); if(!p) fail(s,"native.current.allocation.failed"); return p;
}
static lc_bytes binarycopy(lc_state *s,const unsigned char *p,size_t n) {
    lc_bytes b={NULL,0};
    b.p=allocate(s,n,1); if(!b.p) return b;
    if(n) memcpy(b.p,p,n);
    b.n=n;
    LC_COUNT(s,logical_copies,1); LC_COUNT(s,logical_copybytes,n); return b;
}
static char *stringcopy(lc_state *s,const char *p) {
    size_t n=strlen(str(p)); char *q=allocate(s,n+1,1);
    if(q) memcpy(q,str(p),n+1);
    LC_COUNT(s,logical_copies,1); LC_COUNT(s,logical_copybytes,n); return q;
}
static int assignstring(lc_state *s,char **to,const char *from) {
    char *p=stringcopy(s,from); if(!p) return 0; free(*to); *to=p; return 1;
}
/* UTF8 BINTOS first validates/counts the binary, then set_string refreshes
 * its newly owned string with another validation/count pass. Keep both roles
 * at each conversion; import-time validity cannot replace current work. */
static char *binarytext(lc_state *s,const unsigned char *bytes,size_t n) {
    const unsigned char *source=bytes ? bytes : (const unsigned char *)"";
    char *result;
#if !LC_NUTF8
    size_t chars=0;
    LC_COUNT(s,utf8_validations,1);LC_COUNT(s,utf8_bytes,n);
    if((!bytes&&n)||utf8nvalid_count(source,n,&chars)) {
        fail(s,"Invalid UTF-8 in binary-to-string conversion");return NULL;
    }
    LC_COUNT(s,utf8_chars,chars);
#endif
    result=allocate(s,n+1,1);if(!result) return NULL;
    if(n) memcpy(result,source,n);
    LC_COUNT(s,logical_copies,1);LC_COUNT(s,logical_copybytes,n);
#if !LC_NUTF8
    chars=0;LC_COUNT(s,utf8_validations,1);LC_COUNT(s,utf8_bytes,n);
    if(utf8nvalid_count(result,n,&chars)) {
        fail(s,"Invalid UTF-8 in binary-to-string conversion");free(result);return NULL;
    }
    LC_COUNT(s,utf8_chars,chars);
#endif
    return result;
}
static uint32_t u32(lc_state *s,const lc_bytes *b,size_t offset) {
    const unsigned char *p;
    if(offset>b->n||b->n-offset<4) { fail(s,"native.current.binary.bounds"); return 0; }
    p=b->p+offset; return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static lcg_int i64(lc_state *s,const lc_bytes *b,size_t offset) {
    uint64_t n=0; size_t i;
    if(offset>b->n||b->n-offset<8) { fail(s,"native.current.binary.bounds"); return 0; }
    for(i=0;i<8;i++) n|=(uint64_t)b->p[offset+i]<<(i*8);
    if(n<=INT64_MAX) return (lcg_int)n;
    return -(lcg_int)(~n)-1;
}
static int set(lc_state *s,lcg_vec *v,lcg_int i,lcg_int value) {
    if(!lcg_vec_set(&s->context,v,i,value)) return fail(s,s->context.fault);
    return 1;
}
/* Ordinary B indexed reads select an attribute with MINLINKATTR1. Sparse
 * numeric arrays therefore grow on a read, including a cached default zero.
 * This is a visible owner mutation and is distinct from C backing capacity. */
static lcg_int av(lc_state *s,lcg_vec *v,lcg_int i) {
    if(i<1) { fail(s,"native.current.array.index");return 0; }
    if(i>v->n&&!set(s,v,i,0)) return 0;
    return va(v,i);
}
static lc_table *arenatable(lc_state *s,lcg_int number) {
    lc_arena *a=ARENA(s);
    switch(number) {
    case 1:return &a->_t1;case 2:return &a->_t2;case 3:return &a->_t3;
    case 4:return &a->_t4;case 5:return &a->_t5;case 6:return &a->_t6;
    case 7:return &a->_t7;case 8:return &a->_t8;case 9:return &a->_t9;
    case 10:return &a->_t10;case 11:return &a->_t11;case 12:return &a->_t12;case 13:return &a->_t13;
    default:fail(s,"LL_IR_TABLE: unknown table");return NULL;
    }
}
static lcg_int tableget(lc_state *s,const lc_table *t,lcg_int row,lcg_int column) {
    uint64_t cell;
    LC_COUNT(s,table_get,1); LC_COUNT(s,table_bounds,1);
    if(!t||!check(s,row>=1&&row<=t->_count&&column>=1&&column<=t->_width,"LL_IR_TABLE: record or field outside table")) return 0;
    if(t->_layout==2) cell=(uint64_t)(column-1)*(uint64_t)t->_capacity+(uint64_t)row-1;
    else cell=(uint64_t)(row-1)*(uint64_t)t->_width+(uint64_t)column-1;
    if(cell>SIZE_MAX/4) { fail(s,"native.current.table.offset"); return 0; }
    return (lcg_int)u32(s,&t->_data,(size_t)cell*4);
}
static lcg_int get(lc_state *s,lcg_int t,lcg_int row,lcg_int col) { return tableget(s,arenatable(s,t),row,col); }
static const char *schemaopname(lc_state *s,lcg_int opcode) {
    lc_schema *schema=SCHEMA(s);
    if(opcode<=16||opcode>schema->_ops.n+16) return "<unknown>";
    return str(schema->_ops.v[opcode-16]);
}
static int isrecord(const char *name) { return !strcmp(name,"rxas.target.record")||!strcmp(name,"rxas.target.control"); }
static lcg_int fieldordinal(lc_state *s,lcg_int op,lcg_int mode,const char *name) {
    lc_schema *schema=SCHEMA(s); lcg_int ordinal,id,count,first; size_t offset;
    if(schema->_indexready) {
        if(op<1||op>schema->_ops.n||mode<1||mode>3) return 0;
        offset=(size_t)(((op-1)*3+mode-1)*8);
        count=(lcg_int)u32(s,&schema->_fieldindex,offset+4); first=(lcg_int)u32(s,&schema->_fieldindex,offset);
        for(ordinal=1;ordinal<=count;ordinal++) {
            id=(lcg_int)u32(s,&schema->_fieldids,(size_t)(first+ordinal-1)*4); LC_COUNT(s,schema_probes,1);
            if(!check(s,id>=1&&id<=schema->_names.n,"native.current.schema.name")) return 0;
            if(!strcmp(str(schema->_names.v[id]),name)) return ordinal;
        }
        return 0;
    }
    ordinal=0;
    for(id=1;id<=schema->_fields._count;id++) {
        LC_COUNT(s,schema_probes,1);
        if(tableget(s,&schema->_fields,id,1)==op&&tableget(s,&schema->_fields,id,2)==mode) {
            ordinal++;
            if(!check(s,id<=schema->_names.n,"native.current.schema.name")) return 0;
            if(!strcmp(str(schema->_names.v[id]),name)) return ordinal;
        }
    }
    return 0;
}
static lc_bytes attribute(lc_state *s,lcg_int op,const char *name) {
    lc_arena *arena=ARENA(s); lc_bytes empty={0}; lcg_int descriptor,ordinal,row,id;
    LC_COUNT(s,attributes,1);
    descriptor=get(s,3,op,1)-16; ordinal=fieldordinal(s,descriptor,3,name);
    if(ordinal<=0) { fail(s,"LL_IR_ATTRIBUTE: unknown attribute"); return empty; }
    row=get(s,3,op,10)+ordinal-1; id=get(s,8,get(s,11,row,4),2);
    if(!check(s,id>=1&&id<=arena->_pool.n,"LL_IR_POOL: invalid byte-pool reference")) return empty;
    return binarycopy(s,arena->_pool.v[id].p,arena->_pool.v[id].n);
}
static int prepare(lc_state *s) {
    lc_target *t=&REQUEST(s)->_current; LC_COUNT(s,module_prepare,1);
    if(!t->_capture_present||!t->_prepared||t->_revision!=t->_graph._store._identity)
        return fail(s,"native.current.unsupported.target.preparation");
    return good(s);
}
static lcg_int records(lc_state *s) { if(!prepare(s)) return 0; return str(REQUEST(s)->_current._error)[0] ? 0 : REQUEST(s)->_current._records.n; }
static lcg_int procedures(lc_state *s) { if(!prepare(s)) return 0; return str(REQUEST(s)->_current._error)[0] ? 0 : REQUEST(s)->_current._headers.n; }
static int recordvalid(lc_state *s,record item) {
    lc_arena *a=ARENA(s);lcg_int code;
    if(a->_identity!=item.identity||str(a->_error)[0]||item.id<1||item.id>a->_t3._count) return 0;
    code=get(s,3,item.id,1);
    return isrecord(schemaopname(s,code));
}
static int recordrequire(lc_state *s,record item) {
    /* B's matched counter observes require(), not direct record.valid(). */
    LC_COUNT(s,record_require,1);
    return check(s,recordvalid(s,item),"LL_TARGET_OWNER: stale or foreign record");
}
static record rawrecord(lc_state *s,lcg_int id) { record r={id,ARENA(s)->_identity}; return r; }
static record currentrecord(lc_state *s,lcg_int ordinal) {
    lc_target *t=&REQUEST(s)->_current;
    if(!prepare(s)||!check(s,!str(t->_error)[0]&&ordinal>=1&&ordinal<=t->_records.n,"LL_TARGET_RECORD: invalid module or ordinal")) return rawrecord(s,0);
    return rawrecord(s,va(&t->_records,ordinal));
}
static lcg_int recordid(lc_state *s,record item) { return recordrequire(s,item) ? item.id : 0; }
static char *recordkind(lc_state *s,record item) {
    lc_bytes b; char *result;
    if(!recordrequire(s,item)) return stringcopy(s,"");
    b=attribute(s,item.id,"kind");result=binarytext(s,b.p,b.n);
    free(b.p); return result;
}
static int kindis(lc_state *s,record item,const char *name) { char *kind=recordkind(s,item); int result=kind&&!strcmp(kind,name); free(kind); return result; }
static lcg_int recordnumber(lc_state *s,record item,const char *name) {
    lc_bytes b; lcg_int number;
    if(!recordrequire(s,item)) return 0;
    b=attribute(s,item.id,name); number=i64(s,&b,0); free(b.p); return number;
}
static lcg_int recordfunction(lc_state *s,record item) { return recordnumber(s,item,"body"); }
static lcg_int recordopcode(lc_state *s,record item) { return recordnumber(s,item,"opcode"); }
static lcg_int recordoperands(lc_state *s,record item) {
    lc_bytes b; lcg_int n;
    if(!recordrequire(s,item)) return 0;
    b=attribute(s,item.id,"operands"); n=(lcg_int)u32(s,&b,0); free(b.p); return n;
}
static void operandrelease(lc_operand *v) { free(v->_kind); free(v->_bank); free(v->_bytes.p); memset(v,0,sizeof(*v)); }
static int operandcopy(lc_state *s,lc_operand *to,const lc_operand *from) {
    lc_operand copy=*from;
    if(!from->_capture_present) { operandrelease(to); memset(to,0,sizeof(*to)); LC_COUNT(s,logical_copies,1); return 1; }
    copy._kind=stringcopy(s,from->_kind); copy._bank=stringcopy(s,from->_bank);
    copy._bytes=binarycopy(s,from->_bytes.p,from->_bytes.n);
    if(!good(s)) { operandrelease(&copy); return 0; }
    LC_COUNT(s,logical_copies,1);
    operandrelease(to); *to=copy; return 1;
}
static lc_operand unpack(lc_state *s,const lc_bytes *vector,lcg_int ordinal,lcg_int owner) {
    lc_operand value={0}; lc_bytes bits=*vector,payload={0};
    lcg_int i; size_t at=4; uint32_t length,tag,bank;
    LC_COUNT(s,operand_decodes,1);
    if(!check(s,ordinal>=1&&ordinal<=(lcg_int)u32(s,&bits,0),"LL_TARGET_OPERAND: ordinal outside vector")) goto done;
    for(i=1;i<ordinal;i++) {
        length=u32(s,&bits,at+24); LC_COUNT(s,operand_probes,1);
        if(at>bits.n||bits.n-at<28||(size_t)length>bits.n-at-28) { fail(s,"native.current.operand.vector.bounds"); goto done; }
        at+=28+(size_t)length;
    }
    length=u32(s,&bits,at+24);
    if(at>bits.n||bits.n-at<28||(size_t)length>bits.n-at-28) { fail(s,"native.current.operand.vector.bounds"); goto done; }
    payload=binarycopy(s,bits.p+at+28,length);
    tag=u32(s,&bits,at); bank=u32(s,&bits,at+4);
    if(!check(s,tag>=1&&tag<=9&&bank<=3,"native.current.operand.tag")) goto done;
    value._capture_present=1; value._kind=word(s,"R I S L P F D C B",(lcg_int)tag);
    value._bank=bank>0 ? word(s,"r g a",(lcg_int)bank) : stringcopy(s,"");
    value._index=i64(s,&bits,at+8); value._owner=owner;
    value._procedure=(lcg_int)u32(s,&bits,at+16); value._slot=(lcg_int)u32(s,&bits,at+20);
    /* decoded(...bytes...) captures a VALUE binary then assigns the member. */
    { lc_bytes entry=binarycopy(s,payload.p,payload.n); value._bytes=binarycopy(s,entry.p,entry.n); free(entry.p); }
done:
    free(payload.p);return value;
}
static lc_operand recordoperand(lc_state *s,record item,lcg_int ordinal) {
    lc_bytes vector; lc_operand value={0};
    if(!recordrequire(s,item)) return value;
    vector=attribute(s,item.id,"operands"); value=unpack(s,&vector,ordinal,item.identity); free(vector.p); return value;
}
static void operandsrelease(operands *v) { lcg_int i; for(i=1;i<=v->n;i++) operandrelease(&v->v[i]); free(v->v); memset(v,0,sizeof(*v)); }
static int operandsset(lc_state *s,operands *v,lcg_int i,const lc_operand *value) {
    lc_operand *p; lcg_int n;
    if(i<1) return fail(s,"native.current.operand.array.index");
    if(i>v->capacity) {
        n=v->capacity?v->capacity:8; while(n<i) { if(n>INT64_MAX/2) { n=i; break; } n*=2; }
        if((uint64_t)n>=SIZE_MAX/sizeof(*p)) return fail(s,"native.current.operand.array.extent");
        p=realloc(v->v,((size_t)n+1)*sizeof(*p)); if(!p) return fail(s,"native.current.allocation.failed");
        memset(p+v->capacity+1,0,(size_t)(n-v->capacity)*sizeof(*p)); memset(p,0,sizeof(*p)); v->v=p; v->capacity=n;
    }
    if(!operandcopy(s,&v->v[i],value)) return 0;
    if(i>v->n) v->n=i;
    return 1;
}
static int fields(lc_state *s,record item,operands *result) {
    lc_request *r=REQUEST(s); lcg_int id=recordid(s,item),i,n; operands fresh={0};
    operandsrelease(result);
    if(av(s,&r->_edited,id)) {
        /* The original edited branch calls item.id() again for its receiver. */
        id=recordid(s,item);
        if(!check(s,id>=1&&id<=r->_edits.n&&r->_edits.v[id]._capture_present,"native.current.edit.unavailable")) return 0;
        n=r->_edits.v[id]._fields.n;
        for(i=1;i<=n;i++) if(!operandsset(s,&fresh,i,&r->_edits.v[id]._fields.v[i])) goto failed;
        LC_COUNT(s,vector_copies,1);
    } else {
        n=recordoperands(s,item);
        for(i=1;i<=n;i++) {
            lc_operand value=recordoperand(s,item,i);
            int ok=good(s)&&operandsset(s,&fresh,i,&value); operandrelease(&value); if(!ok) goto failed;
        }
    }
    /* Returning an array has COPY value semantics in the source VM. */
    for(i=1;i<=fresh.n;i++) if(!operandsset(s,result,i,&fresh.v[i])) goto failed;
    LC_COUNT(s,vector_copies,1); operandsrelease(&fresh); return good(s);
failed:
    operandsrelease(&fresh); return 0;
}
static body procedure(lc_state *s,lcg_int ordinal) {
    lc_target *t=&REQUEST(s)->_current; record header; body b={0};
    if(!prepare(s)||!check(s,!str(t->_error)[0]&&ordinal>=1&&ordinal<=t->_headers.n,"LL_TARGET_PROCEDURE: invalid module or ordinal")) return b;
    header=rawrecord(s,va(&t->_headers,ordinal)); b.function=recordfunction(s,header); b.header=recordid(s,header); b.identity=ARENA(s)->_identity; return b;
}
static body currentbody(lc_state *s,lcg_int f) {
    lc_target *t=&REQUEST(s)->_current; lcg_int i; body b={0};
    if(!prepare(s)) return b;
    for(i=1;i<=t->_headers.n;i++) {
        record header=rawrecord(s,va(&t->_headers,i));
        if(recordfunction(s,header)==f) { b.function=f; b.header=recordid(s,header); b.identity=ARENA(s)->_identity; return b; }
    }
    fail(s,"LL_TARGET_PROCEDURE: unknown function identity"); return b;
}
static lcg_int bodyfunction(lc_state *s,body b) { if(!check(s,b.identity==ARENA(s)->_identity,"LL_TARGET_OWNER: body replaced")) return 0; return b.function; }
static lcg_int bodylocals(lc_state *s,body b) {
    lc_operand value; lcg_int n;
    if(!check(s,b.identity==ARENA(s)->_identity,"LL_TARGET_OWNER: body replaced")) return 0;
    value=recordoperand(s,rawrecord(s,b.header),2); n=value._index; operandrelease(&value); return n;
}
/* Generated catalogue helper roles. The captured rows are the shared semantic
 * owner; column numbers below are that owner's published generated schema. */
static int whitespace(unsigned char ch) { return ch==' '||ch=='\t'||ch=='\n'||ch=='\r'||ch=='\f'||ch=='\v'; }
static char *word(lc_state *s,const char *text,lcg_int ordinal) {
    /* The source WORD call captures its first VALUE string. In cat.field's
     * row->WORD path this is the third complete row-sized string copy. */
    char *entry=stringcopy(s,text),*result=NULL;
    const char *p=str(entry),*first;lcg_int i=0;size_t n;
    LC_COUNT(s,catalog_words,1);
    while(*p) {
        while(*p&&whitespace((unsigned char)*p)) { LC_COUNT(s,catalog_scanbytes,1);p++; }
        if(!*p) break;
        first=p;
        while(*p&&!whitespace((unsigned char)*p)) { LC_COUNT(s,catalog_scanbytes,1);p++; }
        if(++i==ordinal) {
            n=(size_t)(p-first);result=allocate(s,n+1,1);if(result) memcpy(result,first,n);
            LC_COUNT(s,logical_copies,1);LC_COUNT(s,logical_copybytes,n);break;
        }
    }
    if(!result&&good(s)) result=stringcopy(s,"");
    free(entry);return result;
}
static lcg_int words(lc_state *s,const char *text) {
    const unsigned char *p=(const unsigned char *)str(text); lcg_int count=0; int inside=0;
    while(*p) { LC_COUNT(s,catalog_scanbytes,1); if(whitespace(*p)) inside=0; else if(!inside) { inside=1; count++; } p++; }
    return count;
}
static lcg_int wordpos(lc_state *s,const char *needle,const char *haystack) {
    char *query=stringcopy(s,needle),*entry=stringcopy(s,haystack);
    const char *p=str(entry),*first;size_t n,querylength=strlen(str(query));lcg_int ordinal=0,result=0;
    LC_COUNT(s,helper_calls,1);
    while(*p) {
        while(*p&&whitespace((unsigned char)*p)) { LC_COUNT(s,catalog_scanbytes,1);p++; }
        if(!*p) break;
        first=p;
        while(*p&&!whitespace((unsigned char)*p)) { LC_COUNT(s,catalog_scanbytes,1);p++; }
        n=(size_t)(p-first);ordinal++;
        if(n==querylength&&!memcmp(first,str(query),n)) { result=ordinal;break; }
    }
    free(query);free(entry);return result;
}
static char *catfield(lc_state *s,lcg_int opcode,lcg_int column) {
    lc_catalog *cat=&s->data._catalog; uint32_t first,n; lc_bytes slice; char *row,*result;
    LC_COUNT(s,catalog_fields,1);
    if(opcode<0||(uint64_t)opcode>=cat->_rowindex.n/8) return stringcopy(s,"");
    first=u32(s,&cat->_rowindex,(size_t)opcode*8); n=u32(s,&cat->_rowindex,(size_t)opcode*8+4);
    if(!check(s,(size_t)first<=cat->_rows.n&&(size_t)n<=cat->_rows.n-(size_t)first,"native.current.catalog.row.bounds")) return stringcopy(s,"");
    LC_COUNT(s,catalog_rowbytes,n);
    slice=binarycopy(s,cat->_rows.p+first,n);row=binarytext(s,slice.p,slice.n);
    if(!row) { free(slice.p);return NULL; }
    result=word(s,row,column); free(row); free(slice.p); return result;
}
#if LC_TYPED_CATALOG
/* These routes stand for named catalogue getters only. Explicit field()/row()
 * callers retain the raw path, even when that column has a typed descriptor. */
static size_t typedcell(lc_state *s,lcg_int opcode,lcg_int column,unsigned int kind) {
    unsigned int offset;
    if(opcode<0||(uint64_t)opcode>=s->typed_catalog->opcode_count) return SIZE_MAX;
    switch(column) {
#define TYPED_CASE(col,type,at) case col: if(kind!=LL_RXAS_TYPED_##type) return SIZE_MAX;offset=at;break;
        LL_RXAS_LIVENESS_FIELDS(TYPED_CASE)
#undef TYPED_CASE
        default:return SIZE_MAX;
    }
    return LL_RXAS_TYPED_ROWS+(size_t)opcode*LL_RXAS_TYPED_STRIDE+offset;
}
static uint32_t typed32(lc_state *s,size_t at) {
    LC_COUNT(s,descriptor_reads,1);LC_COUNT(s,descriptor_bytes,4);
    return u32(s,&s->typed_catalog->bytes,at);
}
static lcg_int typed64(lc_state *s,size_t at) {
    LC_COUNT(s,descriptor_reads,1);LC_COUNT(s,descriptor_bytes,8);
    return i64(s,&s->typed_catalog->bytes,at);
}
static char *typedtext(lc_state *s,size_t cell) {
    uint32_t first,size;lc_bytes slice;char *text;
    LC_COUNT(s,typed_queries,1);
    first=typed32(s,cell);size=typed32(s,cell+4);LC_COUNT(s,typed_stringbytes,size);
    slice=binarycopy(s,s->data._catalog._rows.p+first,size);
    text=binarytext(s,slice.p,slice.n);free(slice.p);return text;
}
#endif
static char *cattext(lc_state *s,lcg_int opcode,lcg_int column) {
#if LC_TYPED_CATALOG
    size_t cell=typedcell(s,opcode,column,LL_RXAS_TYPED_TEXT);
    if(cell!=SIZE_MAX) {
        char *value=typedtext(s,cell);
        if(value&&!strcmp(value,"-")) { free(value);return stringcopy(s,""); }
        return value;
    }
#endif
    return catfield(s,opcode,column);
}
static lcg_int number(lc_state *s,const char *text) {
    char *end; long long n;
    if(!str(text)[0]) return 0;
    errno=0; n=strtoll(text,&end,10);
    if(errno||*end) { fail(s,"native.current.catalog.integer"); return 0; }
    return (lcg_int)n;
}
static lcg_int catint(lc_state *s,lcg_int opcode,lcg_int column) {
    char *v;lcg_int n;
    if(column>=134&&column<=139&&(opcode<0||(uint64_t)opcode>=s->data._catalog._rowindex.n/8)) return 0;
#if LC_TYPED_CATALOG
    { size_t cell=typedcell(s,opcode,column,LL_RXAS_TYPED_SCALAR);
      if(cell!=SIZE_MAX) { LC_COUNT(s,typed_queries,1);return typed64(s,cell); } }
#endif
    v=catfield(s,opcode,column);n=number(s,v);free(v);return n;
}
static int cateq(lc_state *s,lcg_int opcode,lcg_int column,const char *expected) {
    char *v;int equal;
    if(column==125&&(opcode<0||(uint64_t)opcode>=s->data._catalog._rowindex.n/8)) return !strcmp(expected,"unknown");
    v=cattext(s,opcode,column);equal=v&&!strcmp(v,expected);free(v);return equal;
}
static int catbit(lc_state *s,lcg_int code,lcg_int column,lcg_int operand) {
#if LC_TYPED_CATALOG
    size_t cell=typedcell(s,code,column,LL_RXAS_TYPED_BITS);
    if(cell!=SIZE_MAX&&operand>=1) {
        uint32_t size,first;LC_COUNT(s,typed_queries,1);size=typed32(s,cell+4);
        if((uint64_t)operand>size) return 0;
        first=typed32(s,cell);return s->data._catalog._rows.p[first+(size_t)operand-1]=='1';
    }
#endif
    char *v=catfield(s,code,column); size_t n=strlen(str(v)); int bit=operand>=1&&(uint64_t)operand<=n&&v[operand-1]=='1'; free(v); return bit;
}
static lcg_int catlist(lc_state *s,lcg_int code,lcg_int column,lcg_int operand) {
#if LC_TYPED_CATALOG
    size_t cell=typedcell(s,code,column,LL_RXAS_TYPED_VECTOR);
    if(cell!=SIZE_MAX&&operand>=1) {
        uint32_t size,first;LC_COUNT(s,typed_queries,1);size=typed32(s,cell+4);
        if((uint64_t)operand<=size) { first=typed32(s,cell);return typed64(s,first+((size_t)operand-1)*8); }
    }
#endif
    char *encoded=catfield(s,code,column),*translated=stringcopy(s,encoded),*item; char *p; lcg_int result;
    if(!translated) { free(encoded); return 0; }
    for(p=translated;*p;p++) if(*p==',') *p=' ';
    item=word(s,translated,operand); result=number(s,item); free(item); free(translated); free(encoded); return result;
}
static int valuewriterfield(lc_state *s,lcg_int code,lcg_int operand) {
    char *encoded,*translated=NULL,*value,*p;lcg_int count;int result=0;
    if(code<0||(uint64_t)code>=s->data._catalog._rowindex.n/8||operand<1) return 0;
#if LC_TYPED_CATALOG
    { size_t cell=typedcell(s,code,102,LL_RXAS_TYPED_VECTOR);
      if(cell!=SIZE_MAX) {
        uint32_t size,first;lcg_int kind;
        LC_COUNT(s,typed_queries,1);size=typed32(s,cell+4);
        if((uint64_t)operand>size) return 0;
        first=typed32(s,cell);kind=typed64(s,first+((size_t)operand-1)*8);
        return kind==1;
      } }
#endif
    encoded=catfield(s,code,102);
    if(!strcmp(str(encoded),"-")) goto done;
    translated=stringcopy(s,encoded);if(!translated) goto done;
    for(p=translated;*p;p++) if(*p==',') *p=' ';
    count=words(s,translated);if(operand>count) goto done;
    /* The next source WORD has its own TRANSLATE after the guard passes. */
    {
        char *again=stringcopy(s,encoded),*name;lcg_int kind;
        if(!again) goto done;
        for(p=again;*p;p++) if(*p==',') *p=' ';
        value=word(s,again,operand);kind=number(s,value);free(value);
        if(kind>=0&&kind<=3) {
            name=word(s,"none field setter unknown",kind+1);
            result=!strcmp(str(name),"field");free(name);
        }
        free(again);
    }
done:
    free(translated);free(encoded);return result;
}
static lcg_int allcomponents(lc_state *s) { LC_COUNT(s,helper_calls,1); return 1023; }
static lcg_int attributecomponent(lc_state *s) { LC_COUNT(s,helper_calls,1); return 32; }
static char *mnemonic(lc_state *s,record item) {
    if(!kindis(s,item,"instruction")) return stringcopy(s,"");
    return catfield(s,recordopcode(s,item),1);
}
static int localsame(lc_state *s,lcg_int code) {
    lcg_int reads,properties;
    LC_COUNT(s,helper_calls,1);
    if(code<0||(uint64_t)code>=s->data._catalog._rowindex.n/8) return 0;
    if(catint(s,code,4)!=0||catint(s,code,7)) return 0;
    if(catint(s,code,81)||catint(s,code,83)!=0||catint(s,code,57)!=0) return 0;
    if(catint(s,code,26)!=0||catint(s,code,58)!=0) return 0;
    if(catint(s,code,89)) {
        reads=catint(s,code,56);
        if(!catint(s,code,101)||reads<1||reads>31) return 0;
    }
    properties=catint(s,code,25);return (properties&40)==0;
}
static int commitcomplete(lc_state *s,lcg_int code) {
    lcg_int state; LC_COUNT(s,helper_calls,1);
    if(code<0||(uint64_t)code>=s->data._catalog._rowindex.n/8) return 0;
    state=catint(s,code,15); if(!state) return 1; if(state==1) return catint(s,code,16)==2; return 0;
}
static int targetvalid(lc_state *s) { return prepare(s)&&!str(REQUEST(s)->_current._error)[0]; }
static int othertargetprepare(lc_state *s,const lc_target *t) {
    LC_COUNT(s,module_prepare,1);
    if(!t->_capture_present||!t->_prepared||t->_revision!=t->_graph._store._identity)
        return fail(s,"native.current.unsupported.provider.target.preparation");
    return good(s);
}
static int providersvalid(lc_state *s,const lc_providers *provider) {
    const lc_cohort *c=&provider->_owner;lcg_int i,identity;
    LC_COUNT(s,profile_getters,1);
    if(!provider->_capture_present||!c->_capture_present) return 0;
    if(!c->_ready||strcmp(str(c->_status),"ok")||!c->_root._capture_present) return 0;
    if(!othertargetprepare(s,&c->_root)||str(c->_root._error)[0]) return 0;
    identity=othertargetprepare(s,&c->_root)?c->_root._graph._store._identity:0;
    if(identity!=c->_rootidentity) return 0;
    for(i=1;i<=c->_loaded.n;i++) {
        LC_COUNT(s,set_probes,1);
        if(va(&c->_loaded,i)==2) {
            const lc_unitvalid *unit;
            if(!check(s,i<=c->_units.n,"native.current.provider.unit.ordinal")) return 0;
            unit=&c->_units.v[i];
            if(!othertargetprepare(s,&unit->_source)||str(unit->_source._error)[0]) return 0;
            identity=othertargetprepare(s,&unit->_source)?unit->_source._graph._store._identity:0;
            if(identity!=unit->_identity) return 0;
        }
    }
    return good(s);
}
static int profilevalid(lc_state *s) {
    lc_profile *p=&REQUEST(s)->_profile; int target;
    LC_COUNT(s,profile_getters,1);
    if(!p->_capture_present||!p->_prepared) return fail(s,"native.current.unsupported.profile.preparation");
    if(!p->_sealed||strcmp(str(p->_status),"ok")) return 0;
    target=targetvalid(s);
    if(!target||str(ARENA(s)->_error)[0]||ARENA(s)->_identity!=p->_revision||strcmp(str(p->_catalog),str(s->data._catalog._fingerprint))) return 0;
    if(p->_linked&&!providersvalid(s,&p->_linkedproviders)) return 0;
    /* target.ir() performs target.prepare() on every successful profile.valid. */
    return prepare(s);
}
static int profilerequire(lc_state *s) { return profilevalid(s) ? 1 : fail(s,"LL_TARGET_OWNER: transfer expired, incomplete or replaced"); }
static int cfgvalid(lc_state *s) {
    lc_cfg *cfg=&REQUEST(s)->_cfg;lcg_int identity;
    LC_COUNT(s,cfg_getters,1);
    if(!cfg->_capture_present||strcmp(str(cfg->_status),"ok")) return 0;
    if(!targetvalid(s)) return 0;
    identity=prepare(s)?ARENA(s)->_identity:0;
    if(identity!=cfg->_revision||!profilevalid(s)||REQUEST(s)->_profile._identity!=cfg->_profileid) return 0;
    return lcg_graph_valid(&s->graph);
}
static int cfgrequire(lc_state *s) { return cfgvalid(s) ? 1 : fail(s,"LL_TARGET_OWNER: CFG expired, incomplete or replaced"); }
static lcg_int projectedop(lc_state *s,lcg_int source) {
    lc_cfg *c=&REQUEST(s)->_cfg; LC_COUNT(s,cfg_getters,1);
    if(!cfgrequire(s)||!check(s,source>=1&&source<=c->_projected.n,"LL_TARGET_CFG: source operation ordinal")) return 0;
    return av(s,&c->_projected,source);
}
static lcg_int outedges(lc_state *s,lcg_int source) {
    lc_cfg *c=&REQUEST(s)->_cfg; LC_COUNT(s,cfg_getters,1);
    if(!cfgrequire(s)||!check(s,source>=0&&source<INT64_MAX&&source+1<=c->_outcount.n,"LL_TARGET_CFG: source edge identity")) return 0;
    return av(s,&c->_outcount,source+1);
}
static void edgerelease(lc_cfgedge *e) {
    free(e->_role);free(e->_boundary);free(e->_boundaryid);free(e->_signal);free(e->_phase);
    free(e->_reason);free(e->_exposure);free(e->_regionexits);free(e->_regionreason);memset(e,0,sizeof(*e));
}
static int edgecopy(lc_state *s,lc_cfgedge *to,const lc_cfgedge *from) {
    lc_cfgedge e=*from;
    e._role=stringcopy(s,from->_role);e._boundary=stringcopy(s,from->_boundary);e._boundaryid=stringcopy(s,from->_boundaryid);
    e._signal=stringcopy(s,from->_signal);e._phase=stringcopy(s,from->_phase);e._reason=stringcopy(s,from->_reason);
    e._exposure=stringcopy(s,from->_exposure);e._regionexits=stringcopy(s,from->_regionexits);e._regionreason=stringcopy(s,from->_regionreason);
    if(!good(s)) { edgerelease(&e);return 0; }
    LC_COUNT(s,logical_copies,1);edgerelease(to);*to=e;return 1;
}
static int outedge(lc_state *s,lcg_int source,lcg_int ordinal,lc_cfgedge *answer) {
    lc_cfg *c=&REQUEST(s)->_cfg;lcg_int row,i;LC_COUNT(s,cfg_getters,1);
    if(!cfgrequire(s)) return 0;
    if(!check(s,ordinal>=1&&ordinal<=outedges(s,source),"LL_TARGET_CFG: source edge ordinal")) return 0;
    row=av(s,&c->_outfirst,source+1);
    for(i=2;i<=ordinal;i++) { row=av(s,&c->_outnext,row); LC_COUNT(s,set_probes,1); }
    if(!check(s,row>=1&&row<=c->_rows.n,"native.current.cfg.row")) return 0;
    return edgecopy(s,answer,&c->_rows.v[row]);
}
static int instruction(lc_state *s,lcg_int op) {
    if(!profilerequire(s)) return 0;
    return check(s,recordvalid(s,rawrecord(s,op)),"LL_TARGET_TRANSFER: not a source operation");
}
static int checkop(lc_state *s,lcg_int op) {
    if(!profilerequire(s)) return 0;
    return check(s,op>=1&&op<=REQUEST(s)->_profile._declared.n,"LL_TARGET_TRANSFER: source operation ordinal");
}
static lcg_int actions(lc_state *s,lcg_int op) {
    LC_COUNT(s,profile_getters,1);
    return checkop(s,op) ? av(s,&REQUEST(s)->_profile._acount,op) : 0;
}
static void actionrelease(lc_action *a) {
    free(a->_kind);free(a->_sourcekind);free(a->_certainty);free(a->_when);free(a->_phase);
    free(a->_detail);free(a->_observation);free(a->_flagoperation);operandrelease(&a->_literal);memset(a,0,sizeof(*a));
}
static int actioncopy(lc_state *s,lc_action *to,const lc_action *from) {
    lc_action a=*from; a._literal=(lc_operand){0};
    a._kind=stringcopy(s,from->_kind);a._sourcekind=stringcopy(s,from->_sourcekind);a._certainty=stringcopy(s,from->_certainty);
    a._when=stringcopy(s,from->_when);a._phase=stringcopy(s,from->_phase);a._detail=stringcopy(s,from->_detail);
    a._observation=stringcopy(s,from->_observation);a._flagoperation=stringcopy(s,from->_flagoperation);
    if(!operandcopy(s,&a._literal,&from->_literal)||!good(s)) { actionrelease(&a); return 0; }
    LC_COUNT(s,logical_copies,1); actionrelease(to); *to=a; return 1;
}
static int actionat(lc_state *s,lcg_int op,lcg_int ordinal,lc_action *answer) {
    lc_profile *p=&REQUEST(s)->_profile; lcg_int id,i,count; LC_COUNT(s,profile_getters,1);
    if(!checkop(s,op)) return 0;
    count=av(s,&p->_acount,op);
    if(!check(s,ordinal>=1&&ordinal<=count,"LL_TARGET_TRANSFER: instruction action ordinal")) return 0;
    id=av(s,&p->_afirst,op);
    if(av(s,&p->_alast,op)-id+1==count) id+=ordinal-1;
    else for(i=2;i<=ordinal;i++) { id=av(s,&p->_anext,id); LC_COUNT(s,set_probes,1); }
    if(!check(s,id>=1&&id<=p->_acts.n,"LL_TARGET_TRANSFER: action ordinal")) return 0;
    return actioncopy(s,answer,&p->_acts.v[id]);
}
static int profilecomplete(lc_state *s,lcg_int op,const char *family) {
    lc_profile *p=&REQUEST(s)->_profile; lcg_int i,visits=0; const char *f;
    LC_COUNT(s,profile_getters,1);
    if(!profilerequire(s)) return 0;
    if(!wordpos(s,family,"references components flags numeric signals order control values observations ownership effects bindings failure calls relocation")) return 0;
    if(op<1||op>p->_declared.n||!av(s,&p->_declared,op)) return 0;
    i=av(s,&p->_unknownfirst,op);
    while(i>0) {
        if(!check(s,i<=p->_unknownfamily.n&&++visits<=p->_unknownnext.n,"native.current.profile.unknown.chain")) return 0;
        f=str(p->_unknownfamily.v[i]); LC_COUNT(s,set_probes,1);
        if(av(s,&p->_unknownop,i)==op&&!strcmp(f,family)) return 0;
        if(av(s,&p->_unknownop,i)==op&&!strcmp(f,"effects")) return 0;
        if(av(s,&p->_unknownop,i)==op&&!strcmp(family,"bindings")&&!strcmp(f,"order")) return 0;
        if(av(s,&p->_unknownop,i)==op&&!strcmp(family,"failure")&&!strcmp(f,"signals")) return 0;
        i=av(s,&p->_unknownnext,i);
    }
    return strcmp(family,"relocation")||av(s,&p->_relocationknown,op);
}
static int requestok(lc_state *s) { return !strcmp(str(REQUEST(s)->_status),"ok"); }
static int flowfail(lc_state *s,const char *status,const char *message) {
    lc_flow *f=&REQUEST(s)->_flow;
    if(strcmp(str(f->_status),"building")&&strcmp(str(f->_status),"ok")) return 0;
    if(!assignstring(s,&f->_status,status)) return 0;
    (void)assignstring(s,&f->_message,message);return 0;
}
static const char *flowaccountingstatus(lc_state *s) {
    lc_request *r=REQUEST(s); lc_flow *f=&r->_flow;const char *state;
    if(strcmp(str(f->_status),"building")&&strcmp(str(f->_status),"ok")) return str(f->_status);
    if(!f->_capture_present||!r->_current._capture_present||!r->_profile._capture_present||!r->_cfg._capture_present) {
        flowfail(s,"invalid","target.flow.accounting.owner.expired"); return str(f->_status);
    }
    if(ARENA(s)->_identity!=f->_inputrevision||r->_profile._identity!=f->_inputprofile||r->_cfg._construction!=f->_inputcfg) {
        flowfail(s,"invalid","target.flow.factory.inputs.changed"); return str(f->_status);
    }
    state=str(r->_profile._status);
    if(strcmp(state,"ok")) { flowfail(s,!strcmp(state,"building")?"invalid":state,"target.flow.accounting.profile.unprepared.or.failed"); return str(f->_status); }
    state=str(r->_cfg._status);
    if(strcmp(state,"ok")) { flowfail(s,!strcmp(state,"building")?"invalid":state,"target.flow.accounting.cfg.unprepared.or.failed"); return str(f->_status); }
    if(!targetvalid(s)||!profilevalid(s)||!cfgvalid(s)) flowfail(s,"invalid","target.flow.accounting.owner.mismatch");
    return str(f->_status);
}
static lcg_int flowwork(lc_state *s) {
    lc_flow *f=&REQUEST(s)->_flow;
    if(f->_observing) { fail(s,"native.current.unsupported.flow.observer"); return 0; }
    if(f->_projected) {
        if(!f->_projection._capture_present||!f->_projection._prepared) { fail(s,"native.current.unsupported.flow.projection.preparation"); return 0; }
        if(f->_projection._work<0||f->_work>INT64_MAX-f->_projection._work) { fail(s,"LL_REPRESENTATION_LIMIT: cleanup flow usage"); return 0; }
        return f->_work+f->_projection._work;
    }
    return f->_work;
}
static lcg_int flowbytes(lc_state *s) {
    lc_flow *f=&REQUEST(s)->_flow;
    if(f->_projected) {
        if(!f->_projection._capture_present||!f->_projection._prepared) { fail(s,"native.current.unsupported.flow.projection.preparation"); return 0; }
        if(f->_projection._bytes<0||f->_bytes>INT64_MAX-f->_projection._bytes) { fail(s,"LL_REPRESENTATION_LIMIT: cleanup flow usage"); return 0; }
        return f->_bytes+f->_projection._bytes;
    }
    return f->_bytes;
}
static lcg_int remaining(lc_state *s,lcg_int limit,lcg_int used) {
    if(used<0) { fail(s,"LL_REPRESENTATION_LIMIT: negative resource usage"); return 0; }
    if(limit<INT64_MIN+used) { fail(s,"LL_REPRESENTATION_LIMIT: resource balance underflow"); return 0; }
    return limit-used;
}
static int fits(lcg_int limit,lcg_int used,lcg_int amount) { return used>=0&&amount>=0&&amount<=INT64_MAX-used&&used+amount<=limit; }
static int charge(lc_state *,lcg_int,lcg_int);
static int stop(lc_state *s,const char *reason,const char *status) {
    lc_request *r=REQUEST(s);
    if(requestok(s)&&r->_flowready==2) { if(!charge(s,0,0)) return 0; }
    if(requestok(s)) { if(!assignstring(s,&r->_status,status)||!assignstring(s,&r->_reason,reason)) return 0; }
    return 0;
}
static int charge(lc_state *s,lcg_int work,lcg_int bytes) {
    lc_request *r=REQUEST(s); lcg_int pendingwork,pendingbytes,fw,fb;const char *status;
    LC_COUNT(s,charge_calls,1);
    if(!requestok(s)||!good(s)) return 0;
    if(r->_flowready==2) {
        status=flowaccountingstatus(s);
        if(!strcmp(status,"building")) status="ok";
        pendingwork=flowwork(s); pendingbytes=flowbytes(s);
        if(!good(s)) return 0;
        if(r->_ssaready) return fail(s,"native.current.unsupported.sparse.accounting");
        if(r->_flowwork<0||r->_flowbytes<0||pendingwork<0||pendingbytes<0) return fail(s,"LL_REPRESENTATION_LIMIT: cleanup flow usage");
        fw=pendingwork-r->_flowwork; fb=pendingbytes>=r->_flowbytes ? pendingbytes-r->_flowbytes : 0;
        if(!fits(r->_worklimit,r->_work,fw)||!fits(r->_bytelimit,r->_bytes,fb)) {
            if(r->_bounded) { assignstring(s,&r->_status,"invalid"); assignstring(s,&r->_reason,"cleanup.flow.accounting"); return 0; }
            if(!lcg_admit(&s->context,"lltargetcleanup.work",r->_worklimit,r->_work,fw,1)||
               !lcg_admit(&s->context,"lltargetcleanup.bytes",r->_bytelimit,r->_bytes,fb,1)) { assignstring(s,&r->_status,"limit"); assignstring(s,&r->_reason,"cleanup.flow.accounting"); return 0; }
        }
        r->_work+=fw; r->_bytes+=fb; r->_flowwork=pendingwork; r->_flowbytes=pendingbytes; r->_flowready=1;
        if(strcmp(status,"ok")) return stop(s,REQUEST(s)->_flow._message,status);
    }
    if(!fits(r->_worklimit,r->_work,work)||!fits(r->_bytelimit,r->_bytes,bytes)) {
        if(r->_bounded) {
            if(r->_work<0||work<0||work>INT64_MAX-r->_work||r->_bytes<0||bytes<0||bytes>INT64_MAX-r->_bytes) {
                assignstring(s,&r->_status,"invalid"); assignstring(s,&r->_reason,"LL_REPRESENTATION_LIMIT: cleanup debit"); return 0;
            }
            if(work>r->_worklimit-r->_work) { assignstring(s,&r->_shortage,"work"); assignstring(s,&r->_status,"partial"); assignstring(s,&r->_reason,"cleanup.work.allowance"); return 0; }
            assignstring(s,&r->_shortage,"bytes"); assignstring(s,&r->_status,"partial"); assignstring(s,&r->_reason,"cleanup.bytes.allowance"); return 0;
        }
        if(!lcg_admit(&s->context,"lltargetcleanup.work",r->_worklimit,r->_work,work,1)||
           !lcg_admit(&s->context,"lltargetcleanup.bytes",r->_bytelimit,r->_bytes,bytes,1)) { assignstring(s,&r->_status,"limit"); assignstring(s,&r->_reason,"cleanup.work.or.bytes"); return 0; }
    }
    r->_work+=work; r->_bytes+=bytes;
    if(r->_ssacollecting) return fail(s,"native.current.unsupported.sparse.frontier");
    return good(s);
}
static int account(lc_state *s,lcg_int work,lcg_int bytes) {
    lc_request *r=REQUEST(s);
    if(r->_bounded) {
        if(r->_flowready==2&&!charge(s,0,0)) return 0;
        if(work<0||bytes<0||work>remaining(s,r->_worklimit,r->_work)||bytes>remaining(s,r->_bytelimit,r->_bytes)) return stop(s,"cleanup.child.accounting","invalid");
    }
    return charge(s,work,bytes);
}
static int settle(lc_state *s,int query) {
    lc_request *r=REQUEST(s); lc_flow *f=&r->_flow; lcg_int work,bytes; const char *state;
    LC_COUNT(s,settle_calls,1);
    if(!requestok(s)) return 0;
    r->_flowready=2; if(!charge(s,0,0)) return 0;
    work=remaining(s,r->_worklimit,r->_work); bytes=remaining(s,r->_bytelimit,r->_bytes);
    state=flowaccountingstatus(s);
    if((strcmp(state,"building")&&strcmp(state,"ok"))||(work<0&&!s->context.advisory)||(bytes<0&&!s->context.advisory)) {
        r->_flowready=1; return stop(s,"cleanup.flow.frontier.owner.unavailable","invalid");
    }
    if(work>0&&f->_work>INT64_MAX-work) { flowfail(s,"invalid","LL_REPRESENTATION_LIMIT: lltargetflow work allowance overflow"); r->_flowready=1; return stop(s,"cleanup.flow.frontier.owner.unavailable","invalid"); }
    if(work<0&&f->_work<INT64_MIN-work) return fail(s,"native.current.flow.allowance.underflow");
    if(f->_work+work<f->_worklimit) f->_worklimit=f->_work+work;
    if(bytes>0&&f->_bytes>INT64_MAX-bytes) { flowfail(s,"invalid","LL_REPRESENTATION_LIMIT: lltargetflow byte allowance overflow"); r->_flowready=1; return stop(s,"cleanup.flow.frontier.owner.unavailable","invalid"); }
    if(bytes<0&&f->_bytes<INT64_MIN-bytes) return fail(s,"native.current.flow.allowance.underflow");
    if(f->_bytes+bytes<f->_bytelimit) f->_bytelimit=f->_bytes+bytes;
    if(r->_ssaready) return fail(s,"native.current.unsupported.sparse.frontier");
    if(query) r->_flowready=2;
    return good(s);
}
/* Zero and absent frame fields retain their source default-value behavior. */
static lc_frame *frame(lc_state *s,lcg_int f) {
    lc_request *r=REQUEST(s); LC_COUNT(s,frame_getters,1);
    if(!check(s,f>=1&&f<=r->_frames.n,"native.current.frame.ordinal")) return NULL;
    return &r->_frames.v[f];
}
static lcg_int framekind(lc_state *s,lcg_int f,lcg_int i) { lc_frame *p=frame(s,f); return p&&i>=0&&i<p->_locals ? av(s,&p->_kind,i+1) : 0; }
static int allowed(lc_state *s,lcg_int f) { lc_frame *p=frame(s,f); return p ? p->_allowed!=0 : 0; }
static int eligible(lc_state *s,lcg_int f,lcg_int i) {
    lc_frame *p=frame(s,f);
    if(!p||i<0||i>=p->_locals) return 0;
    /* Current valuescalar and componenteligible RXAS both branch around
     * their right operands. A skipped MINLINKATTR1 must not grow an array. */
    LC_COUNT(s,frame_getters,1);
    if(av(s,&p->_kind,i+1)==1||av(s,&p->_windowmovable,i+1)) return 1;
    return av(s,&p->_returncomponents,i+1)!=0;
}
static void pin(lc_state *s,lcg_int f,lcg_int i) {
    lc_frame *p=frame(s,f); if(!p||i<0||i>=p->_locals) return;
    set(s,&p->_kind,i+1,0); set(s,&p->_returncomponents,i+1,0); set(s,&p->_windowmovable,i+1,0);
}
static lcg_int components(lc_state *s,lcg_int f,lcg_int i) {
    lc_frame *p=frame(s,f); if(!p||!eligible(s,f,i)) return 0;
    if(av(s,&p->_componentblocked,i+1)) return 0;
    return av(s,&p->_componentmasks,i+1);
}
static void addcomponents(lc_state *s,lcg_int f,lcg_int i,lcg_int mask) {
    lc_frame *p=frame(s,f); if(p&&eligible(s,f,i)) set(s,&p->_componentmasks,i+1,av(s,&p->_componentmasks,i+1)|mask);
}
static void blockcomponents(lc_state *s,lcg_int f,lcg_int i) { lc_frame *p=frame(s,f); if(p&&i>=0&&i<p->_locals) set(s,&p->_componentblocked,i+1,1); }
static lcg_int framedomain(lc_state *s,lcg_int f,lcg_int i) { lc_frame *p=frame(s,f); return p ? av(s,&p->_domain,i+1) : 0; }
static lcg_int componentdomain(lc_state *s,lcg_int f,lcg_int i,lcg_int ordinal) {
    lc_frame *p=frame(s,f);
    if(!p||i<0||i>=p->_locals||ordinal<1||ordinal>p->_componentwidth) return 0;
    return av(s,&p->_componentids,i*p->_componentwidth+ordinal);
}
static void resetcomponents(lc_state *s,lcg_int f,lcg_int width) {
    lc_frame *p=frame(s,f); lcg_int i,j;
    if(!p) return;
    p->_componentwidth=width;p->_componentids.n=0;
    for(i=0;i<p->_locals;i++) {
        if(!set(s,&p->_domain,i+1,0)||!set(s,&p->_componentmasks,i+1,0)||!set(s,&p->_componentblocked,i+1,0)) return;
        for(j=1;j<=width;j++) if(!set(s,&p->_componentids,i*width+j,0)) return;
    }
}
static lcg_int localwindow(lc_state *s,lcg_int code,const operands *values) {
    lcg_int ordinal=catint(s,code,48),result=-1; char expected[64]; char *recipe; lc_operand value={0};
    LC_COUNT(s,helper_calls,1);
    if(catint(s,code,83)>0) ordinal=catint(s,code,88);
    if(ordinal<1||ordinal>values->n) return -1;
    recipe=cattext(s,code,64); snprintf(expected,sizeof(expected),"windowafter:%lld",(long long)ordinal);
    if(strcmp(str(recipe),expected)) { free(recipe); return -1; } free(recipe);
    if(!operandcopy(s,&value,&values->v[ordinal])) return -1;
    if(!strcmp(str(value._kind),"R")&&!strcmp(str(value._bank),"r")) result=value._index;
    operandrelease(&value); return result;
}
static lcg_int windowcount(lc_state *s,lcg_int operation) {
    if(!REQUEST(s)->_windowready) return -1;
    /* The admitted first consumer has no such demand. Its omitted owner may
     * not be replaced with a captured scalar validity/point answer. */
    (void)operation; fail(s,"native.current.unsupported.window.owner.validation"); return -1;
}
static int catnonempty(lc_state *s,lcg_int code,lcg_int column) {
    char *v=cattext(s,code,column); int result=str(v)[0]&&strcmp(str(v),"-"); free(v); return result;
}
static lcg_int readflagmask(lc_state *s,record item,lcg_int ordinal,const operands *values) {
    lcg_int code=recordopcode(s,item),mask,selected,tc,all; lc_operand value={0};
    LC_COUNT(s,helper_calls,1);
    if(catint(s,code,81)||catint(s,code,83)>0||catint(s,code,54)>0||
       catint(s,code,41)!=0||catnonempty(s,code,53)||catnonempty(s,code,50)) return catlist(s,code,62,ordinal);
    if(!catlist(s,code,76,ordinal)) return catlist(s,code,62,ordinal);
    mask=catlist(s,code,74,ordinal);
    if(mask) {
        selected=catint(s,code,75);
        if(selected>0&&selected<=values->n) {
            if(!operandcopy(s,&value,&values->v[selected])) return 0;
            if(!strcmp(str(value._kind),"I")) { selected=value._index; mask&=selected; }
            operandrelease(&value);
        }
        return mask;
    }
    if(catlist(s,code,73,ordinal)!=0) return 0;
    if(catint(s,code,68)>0) {
        tc=catint(s,code,69);all=allcomponents(s);
        if(tc!=all&&catbit(s,code,42,1)&&valuewriterfield(s,code,1)&&
           cateq(s,code,125,"none")&&catint(s,code,139)==0) return 0;
    }
    return catlist(s,code,62,ordinal);
}
static int wholedefinition(lc_state *s,record item,lcg_int ordinal,lcg_int requested) {
    lcg_int written,cleared,mask;
    LC_COUNT(s,helper_calls,1);
    if(!catbit(s,recordopcode(s,item),42,ordinal)) return 0;
    written=catlist(s,recordopcode(s,item),14,ordinal); cleared=catlist(s,recordopcode(s,item),31,ordinal); mask=written|cleared;
    return requested==0 ? mask==allcomponents(s) : (mask&requested)==requested;
}
static int discardable(lc_state *s,record item) {
    lc_request *r=REQUEST(s); lcg_int id=recordid(s,item),i,n; lc_action action={0};int result=0;
    LC_COUNT(s,helper_calls,1);
    if(av(s,&r->_discardready,id)) { LC_COUNT(s,discard_hits,1); return av(s,&r->_discardvalue,recordid(s,item))!=0; }
    LC_COUNT(s,discard_misses,1);
    if(!charge(s,1,16)) return 0;
    if(!set(s,&r->_discardready,recordid(s,item),1)) return 0;
    if(!localsame(s,recordopcode(s,item))) return 0;
    id=recordid(s,item); if(!instruction(s,id)) return 0;
    if(!charge(s,actions(s,id),0)) return 0;
    if(!profilecomplete(s,id,"effects")||!profilecomplete(s,id,"components")) return 0;
    n=actions(s,id);
    for(i=1;i<=n;i++) {
        if(!actionat(s,id,i,&action)) goto done;
        if(!strcmp(str(action._kind),"unknown")||!strcmp(str(action._kind),"external")) goto done;
        if(!strcmp(str(action._kind),"callback")) {
            if(!settle(s,1)) goto done;
            fail(s,"native.current.unsupported.callback.point.demand"); goto done;
        }
        if(!strcmp(str(action._kind),"link")||!strcmp(str(action._kind),"unlink")||!strcmp(str(action._kind),"swap")||
           !strcmp(str(action._kind),"resize")||!strcmp(str(action._kind),"lifetime")||!strcmp(str(action._kind),"policy")||!strcmp(str(action._kind),"call")) goto done;
    }
    if(set(s,&r->_discardvalue,recordid(s,item),1)) result=1;
done:
    actionrelease(&action); return result;
}
static int definitewrite(lc_state *s,record item,lcg_int ordinal,lcg_int requested) {
    LC_COUNT(s,helper_calls,1);
    if(!commitcomplete(s,recordopcode(s,item))) return 0;
    if(!wholedefinition(s,item,ordinal,requested)) return 0;
    return discardable(s,item);
}
static void refrelease(lc_refview *r) {
    free(r->_kind);free(r->_anchor);free(r->_role);free(r->_addresskind);free(r->_selectorkind);free(r->_targetbank);free(r->_targetanchor);
    operandrelease(&r->_value);operandrelease(&r->_selectorvalue);memset(r,0,sizeof(*r));
}
static int refcopy(lc_state *s,lc_refview *to,const lc_refview *from) {
    lc_refview r=*from; r._value=(lc_operand){0};r._selectorvalue=(lc_operand){0};
    r._kind=stringcopy(s,from->_kind);r._anchor=stringcopy(s,from->_anchor);r._role=stringcopy(s,from->_role);
    r._addresskind=stringcopy(s,from->_addresskind);r._selectorkind=stringcopy(s,from->_selectorkind);
    r._targetbank=stringcopy(s,from->_targetbank);r._targetanchor=stringcopy(s,from->_targetanchor);
    if(!operandcopy(s,&r._value,&from->_value)||!operandcopy(s,&r._selectorvalue,&from->_selectorvalue)||!good(s)) { refrelease(&r);return 0; }
    LC_COUNT(s,logical_copies,1);refrelease(to);*to=r;return 1;
}
static int profileref(lc_state *s,lcg_int id,lc_refview *answer) {
    lc_profile *p=&REQUEST(s)->_profile; LC_COUNT(s,profile_getters,1);
    if(!profilerequire(s)||!check(s,id>=1&&id<=p->_refs.n,"LL_TARGET_TRANSFER: reference ordinal")) return 0;
    return refcopy(s,answer,&p->_refs.v[id]);
}
static int bindingdefinition(lc_state *s,record item,const lc_operand *actual) {
    lc_operand value={0}; lc_action action={0};lc_refview ref={0};lcg_int n,i,op;int result=0;
    LC_COUNT(s,helper_calls,1);
    /* VALUE operand entry capture precedes the first item-kind check. */
    if(!operandcopy(s,&value,actual)) goto done;
    if(!kindis(s,item,"instruction")) goto done;
    op=recordid(s,item); if(!instruction(s,op)) goto done; n=actions(s,op);
    for(i=1;i<=n;i++) {
        if(!actionat(s,op,i,&action)) goto done;
        if(!wordpos(s,str(action._kind),"link unlink")||!action._subject) continue;
        if(!profileref(s,action._subject,&ref)) goto done;
        if(!strcmp(str(ref._kind),"explicit")&&!strcmp(str(ref._value._bank),str(value._bank))&&ref._value._index==value._index) { result=1;goto done; }
    }
done:
    operandrelease(&value);actionrelease(&action);refrelease(&ref);return result;
}
static int livefailed(lc_state *s) {
    lcg_int work,bytes;
    if(!s->access.prepared) lcg_access_prepare(&s->access);
    work=s->access.work;bytes=s->access.bytes;
    if(!account(s,work,bytes)) return 0;
    { const char *message=lcg_access_message(&s->access);int status=lcg_access_status(&s->access);return stop(s,message,lcg_status_name(status)); }
}
static int liveadd(lc_state *s,lcg_vec *values,lcg_int domain) {
    lcg_int i;
    if(!lcg_access_spend(&s->access,values->n+1)) return 0;
    for(i=1;i<=values->n;i++) { LC_COUNT(s,set_probes,1);if(va(values,i)==domain) return 1; }
    return set(s,values,values->n+1,domain);
}
static int liveboundary(lc_state *s,lcg_int source,lcg_int projected) {
    lcg_int i,count;int hasboundary=0,alloutward=1,result=0;lc_cfgedge edge={0};lcg_vec empty={0};
    if(!lcg_access_spend(&s->access,1)) goto done;
    count=outedges(s,source);
    for(i=1;i<=count;i++) {
        if(!lcg_access_spend(&s->access,i+1)) goto done;
        if(!outedge(s,source,i,&edge)) goto done;
        if(edge._ordinal>0) continue;
        hasboundary=1;
        if(edge._ordinal!=0||edge._target!=0||
           !wordpos(s,str(edge._role),"terminal unwind async")) alloutward=0;
    }
    if(hasboundary&&alloutward) lcg_access_boundaryput(&s->access,projected,&empty);
    result=good(s);
done:
    edgerelease(&edge);return result;
}
static lcg_int extent(lc_state *s,lcg_int used,lcg_int count,lcg_int width) {
    if(used<0||count<0||width<0||(width&&count>(INT64_MAX-used)/width)) {
        fail(s,"native.current.representation.extent"); return 0;
    }
    return used+count*width;
}
static lcg_int handlercount(lc_state *s,lcg_int f) { lc_frame *p=frame(s,f); return p ? p->_handlerroots.n : 0; }
static lcg_int handlerroot(lc_state *s,lcg_int f,lcg_int ordinal) { lc_frame *p=frame(s,f); return p ? av(s,&p->_handlerroots,ordinal) : 0; }
static lcg_int handlerreads(lc_state *s,lcg_int f,lcg_int root) { lc_frame *p=frame(s,f); return p ? av(s,&p->_handlerreads,root+1) : 0; }
static lcg_int handlerwrites(lc_state *s,lcg_int f,lcg_int root) { lc_frame *p=frame(s,f); return p ? av(s,&p->_handlerwrites,root+1) : 0; }
static int fieldwrite(lc_state *s,record item,lcg_int ordinal) {
    return catbit(s,recordopcode(s,item),42,ordinal)&&
           valuewriterfield(s,recordopcode(s,item),ordinal)&&
           cateq(s,recordopcode(s,item),125,"none")&&
           catint(s,recordopcode(s,item),139)==0;
}
static int editmatches(lc_state *s,record item) {
    lcg_int id=recordid(s,item);char *name;int matches;
    if(!av(s,&REQUEST(s)->_edited,id)) return 1;
    id=recordid(s,item);
    if(!check(s,id>=1&&id<=REQUEST(s)->_edits.n,"native.current.edit.ordinal")) return 0;
    name=mnemonic(s,item);matches=!strcmp(str(REQUEST(s)->_edits.v[id]._name),str(name));free(name);return matches;
}
int lc_current_run(lc_state *s) {
    lc_request *r=REQUEST(s); record item={0};body b={0};operands values={0};lc_operand value={0};
    lcg_vec reads={0},writes={0},kills={0},observes={0},censusfunctions={0};lc_frame *p;
    lcg_int i,j,f,d,op,binding,width,extentbits,ordinal,bit,mask,part,represented;
    lcg_int windowstart,windowlength,root,readmask,writemask,maximumfields=0,rows,bodies,locals,handlers;
    lcg_int fee,bytes,functioncount;int result=0,fw;
#if LC_PHASE_TIMERS
    uint64_t phase_mark=0;memset(s->phase_ns,0,sizeof(s->phase_ns));s->phase_completed=0;
#endif
    if(!s->bound||!good(s)) return fail(s,"native.current.pass.not.bound");
    s->returned=0;
#if LC_TYPED_CATALOG
    if(!s->typed_bound) return fail(s,"native.current.typed.not.admitted");
#endif
    if(r->_observing) return fail(s,"native.current.unsupported.observer");
#if LC_PHASE_TIMERS
    if(!phaseclock(s,&phase_mark)) goto done;
#endif
    /* _cfg.index() validates its owning CFG before any selected-pass charge. */
    if(!cfgrequire(s)) goto done;
    rows=records(s);fee=extent(s,extent(s,r->_localwork,r->_renderwork,3),rows,2);bytes=extent(s,0,records(s),32);
    if(!charge(s,fee,bytes)) goto done;
    rows=records(s);
    for(i=1;i<=rows;i++) {
        item=currentrecord(s,i);f=recordfunction(s,item);LC_COUNT(s,source_visits,1);
        if(f<2||kindis(s,item,"instruction")||kindis(s,item,".traceevent")||av(s,&r->_drop,recordid(s,item))) continue;
        if(!fields(s,item,&values)) goto done;
        for(j=1;j<=values.n;j++) {
            if(!operandcopy(s,&value,&values.v[j])) goto done;
            if(!strcmp(str(value._kind),"R")&&!strcmp(str(value._bank),"r")) pin(s,f,value._index);
        }
        if(!good(s)) goto done;
    }
    width=0;extentbits=allcomponents(s);
    while(extentbits>0) { width++;extentbits/=2; }
    bodies=procedures(s);fee=extent(s,extent(s,r->_renderwork,records(s),1),r->_localwork,width*2+5);
    bytes=extent(s,extent(s,0,r->_localwork,(width+3)*8),bodies,128);
    if(!charge(s,fee,bytes)) goto done;
    bodies=procedures(s);
    for(i=1;i<=bodies;i++) {
        b=procedure(s,i);f=bodyfunction(s,b);resetcomponents(s,f,width);handlers=handlercount(s,f);
        for(j=1;j<=handlers;j++) { root=handlerroot(s,f,j);mask=handlerreads(s,f,root);part=handlerwrites(s,f,root);mask|=part;addcomponents(s,f,root,mask); }
        if(!good(s)) goto done;
    }
    rows=records(s);
    for(i=1;i<=rows;i++) {
        item=currentrecord(s,i);f=recordfunction(s,item);LC_COUNT(s,source_visits,1);
        if(f<2||!kindis(s,item,"instruction")||av(s,&r->_drop,recordid(s,item))) continue;
        if(!allowed(s,f)) continue;
        if(!fields(s,item,&values)) goto done;
        if(values.n>maximumfields) maximumfields=values.n;
        if(!charge(s,1,0)) goto done;
        windowstart=localwindow(s,recordopcode(s,item),&values);
        if(windowstart>=0) {
            windowlength=windowcount(s,recordid(s,item));if(!requestok(s)||!good(s)) goto done;
            if(windowlength>=0) {
                locals=bodylocals(s,currentbody(s,f));
                if(windowlength<locals-windowstart&&values.n+windowlength>maximumfields) maximumfields=values.n+windowlength;
            }
        }
        for(j=1;j<=values.n;j++) {
            if(!operandcopy(s,&value,&values.v[j])) goto done;
            if(strcmp(str(value._kind),"R")||strcmp(str(value._bank),"r")) continue;
            if(!eligible(s,f,value._index)) continue;
            if(!editmatches(s,item)) { blockcomponents(s,f,value._index);continue; }
            mask=catlist(s,recordopcode(s,item),60,j);
            if(catbit(s,recordopcode(s,item),42,j)) part=catlist(s,recordopcode(s,item),14,j);
            else part=catlist(s,recordopcode(s,item),61,j);
            mask|=part;part=catlist(s,recordopcode(s,item),31,j);mask|=part;
            if(catbit(s,recordopcode(s,item),20,j)) { part=catint(s,recordopcode(s,item),21);mask|=part; }
            fw=fieldwrite(s,item,j);
            if(readflagmask(s,item,j,&values)!=0||(!fw&&catlist(s,recordopcode(s,item),63,j)!=0)) { part=attributecomponent(s);mask|=part; }
            part=allcomponents(s);represented=mask&part;
            if(represented!=mask) blockcomponents(s,f,value._index);else addcomponents(s,f,value._index,mask);
        }
        if(!good(s)) goto done;
    }
    bytes=extent(s,128,maximumfields,(width+1)*32);if(!charge(s,0,bytes)) goto done;
#if LC_PHASE_TIMERS
    if(!phaseclose(s,0,&phase_mark)) goto done;
#endif
    rows=records(s);
    for(i=1;i<=rows;i++) {
        item=currentrecord(s,i);f=recordfunction(s,item);LC_COUNT(s,source_visits,1);
        if(!kindis(s,item,"instruction")||f<2||av(s,&r->_drop,recordid(s,item))) continue;
        if(!allowed(s,f)) continue;
        op=projectedop(s,recordid(s,item));if(!op) continue;
        if(lcg_graph_opcode(&s->graph,op)<=16) continue;
        if(!fields(s,item,&values)||!charge(s,values.n,0)) goto done;
        for(j=1;j<=values.n;j++) {
            if(!operandcopy(s,&value,&values.v[j])) goto done;
            if(strcmp(str(value._kind),"R")||strcmp(str(value._bank),"r")) continue;
            if(!eligible(s,f,value._index)||!catbit(s,recordopcode(s,item),10,j)) continue;
            if(!wholedefinition(s,item,j,0)&&!components(s,f,value._index)) continue;
            if(!catbit(s,recordopcode(s,item),42,j)) continue;
            (void)discardable(s,item);break;
        }
        if(!good(s)) goto done;
    }
    if(!settle(s,0)) goto done;
#if LC_PHASE_TIMERS
    if(!phaseclose(s,1,&phase_mark)) goto done;
#endif
    functioncount=s->graph.functions;
    if(!charge(s,functioncount+1,extent(s,8,functioncount,8))||
       !lcg_vec_set(&s->context,&censusfunctions,functioncount,0)) goto done;
    {
        lcg_access next;
        lcg_int bytecap=remaining(s,r->_bytelimit,r->_bytes),workcap=remaining(s,r->_worklimit,r->_work);
        if(!good(s)) goto done;
        lcg_access_init(&next,&s->graph,"rxas.cleanup.closed-owned.v1",r->_entries,bytecap,workcap);
        if(!good(s)) { lcg_access_release(&next);goto done; }
        lc_access_release(&r->_access);lcg_access_release(&s->access);s->access=next;s->access_reached=1;
    }
    bodies=procedures(s);
    for(i=1;i<=bodies;i++) {
        b=procedure(s,i);f=bodyfunction(s,b);if(!allowed(s,f)) continue;
        if(!lcg_vec_set(&s->context,&censusfunctions,f,1)) goto done;
        locals=bodylocals(s,b);
        for(j=0;j<locals;j++) {
            if(framekind(s,f,j)==0&&!eligible(s,f,j)) continue;
            { char key[96];snprintf(key,sizeof(key),"owned.cell.%lld",(long long)j);d=lcg_access_domain(&s->access,f,key); }
            p=frame(s,f);if(!p||!set(s,&p->_domain,j+1,d)) goto done;
            mask=components(s,f,j);bit=1;
            for(ordinal=1;ordinal<=width;ordinal++) {
                part=mask&bit;
                if(part) {
                    char key[96];snprintf(key,sizeof(key),"owned.cell.%lld.component.%lld",(long long)j,(long long)bit);d=lcg_access_domain(&s->access,f,key);
                    p=frame(s,f);if(!p||!set(s,&p->_componentids,j*p->_componentwidth+ordinal,d)) goto done;
                }
                bit*=2;
            }
        }
        if(!good(s)) goto done;
    }
    rows=records(s);
    for(i=1;i<=rows;i++) {
        item=currentrecord(s,i);f=recordfunction(s,item);op=projectedop(s,recordid(s,item));LC_COUNT(s,source_visits,1);
        if(!op) continue;
        if(lcg_graph_opcode(&s->graph,op)<=16) continue;
        reads.n=0;writes.n=0;kills.n=0;observes.n=0;
        /* Denied frames still receive their required empty descriptive row. */
        if(f>=2&&!av(s,&r->_drop,recordid(s,item))&&allowed(s,f)) {
            handlers=handlercount(s,f);
            for(j=1;j<=handlers;j++) {
                root=handlerroot(s,f,j);readmask=handlerreads(s,f,root);writemask=handlerwrites(s,f,root);
                if(!lcg_access_spend(&s->access,width+2)) { livefailed(s);goto done; }
                d=framedomain(s,f,root);
                if(d>0) {
                    if(readmask!=0&&!liveadd(s,&observes,d)) { livefailed(s);goto done; }
                    if(writemask!=0&&!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                }
                bit=1;
                for(ordinal=1;ordinal<=width;ordinal++) {
                    d=componentdomain(s,f,root,ordinal);
                    if(d>0) {
                        part=readmask&bit;if(part&&!liveadd(s,&observes,d)) { livefailed(s);goto done; }
                        part=writemask&bit;if(part&&!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                    }
                    bit*=2;
                }
            }
            if(!fields(s,item,&values)) goto done;
            if(kindis(s,item,"instruction")) {
                if(!lcg_access_spend(&s->access,1)) { livefailed(s);goto done; }
                windowstart=localwindow(s,recordopcode(s,item),&values);
                if(windowstart>=0) {
                    windowlength=windowcount(s,recordid(s,item));if(!requestok(s)||!good(s)) goto done;
                    if(windowlength>=0&&windowlength<bodylocals(s,currentbody(s,f))-windowstart) {
                        if(!lcg_access_spend(&s->access,windowlength*(width+1)+1)) { livefailed(s);goto done; }
                        for(j=windowstart+1;j<=windowstart+windowlength;j++) {
                            d=framedomain(s,f,j);if(d>0&&!liveadd(s,&observes,d)) { livefailed(s);goto done; }
                            for(ordinal=1;ordinal<=width;ordinal++) { d=componentdomain(s,f,j,ordinal);if(d>0&&!liveadd(s,&observes,d)) { livefailed(s);goto done; } }
                        }
                    }
                }
            }
            if(kindis(s,item,"instruction")&&catint(s,recordopcode(s,item),134)!=0) {
                mask=catint(s,recordopcode(s,item),138);
                if(catint(s,recordopcode(s,item),139)!=0) { part=attributecomponent(s);mask|=part; }
                b=currentbody(s,f);locals=bodylocals(s,b);fee=extent(s,1,locals,width+2);
                if(r->_bounded) { if(!lcg_access_spend(&s->access,fee)) { livefailed(s);goto done; } }
                else if(!charge(s,fee,0)) goto done;
                locals=bodylocals(s,b);
                for(j=0;j<locals;j++) {
                    d=framedomain(s,f,j);
                    if(d>0) {
                        if(catint(s,recordopcode(s,item),134)==1) { if(!liveadd(s,&observes,d)) { livefailed(s);goto done; } }
                        else if(!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                    }
                    bit=1;
                    for(ordinal=1;ordinal<=width;ordinal++) {
                        part=mask&bit;
                        if(part) {
                            d=componentdomain(s,f,j,ordinal);
                            if(d>0) {
                                if(catint(s,recordopcode(s,item),134)==1) { if(!liveadd(s,&observes,d)) { livefailed(s);goto done; } }
                                else if(!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                            }
                        }
                        bit*=2;
                    }
                }
            }
            for(j=1;j<=values.n;j++) {
                if(!operandcopy(s,&value,&values.v[j])) goto done;
                if(strcmp(str(value._kind),"R")||strcmp(str(value._bank),"r")) continue;
                d=framedomain(s,f,value._index);if(!d) continue;
                if(!kindis(s,item,"instruction")) { if(!liveadd(s,&observes,d)) { livefailed(s);goto done; }continue; }
#if !LC_BINDING_DEMAND
                binding=bindingdefinition(s,item,&value);
#endif
                if(framekind(s,f,value._index)==2) {
#if LC_BINDING_DEMAND
                    binding=bindingdefinition(s,item,&value);
#endif
                    if(binding) {
                        if(!liveadd(s,&writes,d)||!liveadd(s,&kills,d)) { livefailed(s);goto done; }
                    } else if(!liveadd(s,&reads,d)) { livefailed(s);goto done; }
                } else {
                    if(catbit(s,recordopcode(s,item),9,j)&&!liveadd(s,&reads,d)) { livefailed(s);goto done; }
                    if(catbit(s,recordopcode(s,item),10,j)) {
                        if(!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                        if(definitewrite(s,item,j,0)&&!liveadd(s,&kills,d)) { livefailed(s);goto done; }
                    }
                    mask=components(s,f,value._index);if(!mask) continue;
                    readmask=catlist(s,recordopcode(s,item),60,j);
                    if(readflagmask(s,item,j,&values)!=0) { part=attributecomponent(s);readmask|=part; }
                    if(catbit(s,recordopcode(s,item),42,j)) writemask=catlist(s,recordopcode(s,item),14,j);
                    else writemask=catlist(s,recordopcode(s,item),61,j);
                    part=catlist(s,recordopcode(s,item),31,j);writemask|=part;
                    if(catbit(s,recordopcode(s,item),20,j)) { part=catint(s,recordopcode(s,item),21);writemask|=part; }
                    fw=fieldwrite(s,item,j);
                    if(!fw&&catlist(s,recordopcode(s,item),63,j)!=0) { part=attributecomponent(s);writemask|=part; }
                    bit=1;if(!lcg_access_spend(&s->access,width+1)) { livefailed(s);goto done; }
                    for(ordinal=1;ordinal<=width;ordinal++) {
                        d=componentdomain(s,f,value._index,ordinal);
                        if(d>0) {
                            part=readmask&bit;if(part&&!liveadd(s,&reads,d)) { livefailed(s);goto done; }
                            part=writemask&bit;
                            if(part) {
                                if(!liveadd(s,&writes,d)) { livefailed(s);goto done; }
                                if(definitewrite(s,item,j,bit)&&!liveadd(s,&kills,d)) { livefailed(s);goto done; }
                            }
                        }
                        bit*=2;
                    }
                }
            }
        }
        lcg_access_put(&s->access,op,&reads,&observes,&writes,&kills);
        if(f>=2) { if(allowed(s,f)) { if(!liveboundary(s,recordid(s,item),op)) { livefailed(s);goto done; } } }
        if(!good(s)) goto done;
    }
    (void)lcg_access_seal(&s->access);
    if(!s->access.prepared) lcg_access_prepare(&s->access);
    if(!account(s,s->access.work,s->access.bytes)) goto done;
    if(!lcg_access_valid(&s->access)) { const char *message=lcg_access_message(&s->access);int status=lcg_access_status(&s->access);stop(s,message,lcg_status_name(status));goto done; }
#if LC_PHASE_TIMERS
    if(!phaseclose(s,2,&phase_mark)) goto done;
#endif
    {
        lcg_census next;lcg_int workcap=remaining(s,r->_worklimit,r->_work),bytecap=remaining(s,r->_bytelimit,r->_bytes);
        lcg_census_init(&next,&s->graph,&s->access,workcap,bytecap);
        if(!good(s)) { lcg_census_release(&next);goto done; }
        lc_census_release(&r->_readcensus);lcg_census_release(&s->census);s->census=next;s->census_reached=1;
    }
    lcg_census_build_scoped(&s->census,&censusfunctions);
    {
        int status=lcg_census_status(&s->census);
        if(!account(s,s->census.work,s->census.bytes)) goto done;
        if(status!=LCG_OK) { stop(s,lcg_census_message(&s->census),lcg_status_name(status));goto done; }
    }
#if LC_PHASE_TIMERS
    if(!phaseclose(s,3,&phase_mark)) goto done;
#endif
    {
        lcg_int workcap=remaining(s,r->_worklimit,r->_work),bytecap=remaining(s,r->_bytelimit,r->_bytes);
        if(!lcg_graph_require(&s->graph)) goto done;
        lc_live_release(&r->_live);lcg_live_release(&s->live);lcg_live_init(&s->live,&s->graph,&s->access,workcap,bytecap);s->live_reached=1;
    }
    lcg_live_run(&s->live);if(!account(s,s->live.work,s->live.bytes)) goto done;
    if(!lcg_live_valid(&s->live)) { const char *message=lcg_live_message(&s->live);int status=lcg_live_status(&s->live);stop(s,message,lcg_status_name(status));goto done; }
    result=settle(s,0);
#if LC_PHASE_TIMERS
    if(!phaseclose(s,4,&phase_mark)) goto done;
#endif
done:
    operandsrelease(&values);operandrelease(&value);
    lcg_vec_release(&reads);lcg_vec_release(&writes);lcg_vec_release(&kills);lcg_vec_release(&observes);lcg_vec_release(&censusfunctions);
    s->returned=good(s)?result:0;
    return s->returned;
}
