/* cREXX License (MIT). Mechanical input/output for shared post-link analysis.
 * This helper describes exact linked inputs. It contains no effect, purity,
 * inlining, liveness or optimization algorithm. */
#include "rxbin.h"
#include "rxinline_recipe.h"
#include "rxsha256.h"
#include "rxdadism.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct post_proc {
    const proc_constant *value;
    size_t offset, ordinal, canonical;
    int private_layout, entryonly;
} post_proc;

typedef struct post_member {
    module_file *module;
    post_proc *procedures;
    size_t count;
    int initializerfree;
} post_member;

typedef struct post_image {
    post_member *members;
    size_t count;
    char digest[RX_SHA256_DIGEST_SIZE * 2u + 1u];
} post_image;

static int failure(const char *message) {
    fprintf(stderr,"LL_RXAS_POST_IMAGE: %s\n",message);
    return 0;
}

static const chameleon_constant *constant_at(const module_file *module, size_t offset,
                                             size_t minimum) {
    const chameleon_constant *entry;
    if (offset > module->header.constant_size ||
        minimum > module->header.constant_size - offset) return NULL;
    entry = (const chameleon_constant *)((const unsigned char *)module->constant + offset);
    return entry->size_in_pool >= minimum &&
           entry->size_in_pool <= module->header.constant_size - offset ? entry : NULL;
}

static int text_field(const char *text) {
    return text && *text && !strpbrk(text,"\t\r\n");
}

static void close_image(post_image *image) {
    size_t i;
    for (i = 0; i < image->count; ++i) {
        free(image->members[i].procedures);
        free_module(image->members[i].module);
    }
    free(image->members);
    memset(image,0,sizeof(*image));
}

static post_proc *procedure_offset(post_member *member, size_t offset) {
    size_t i;
    for (i = 0; i < member->count; ++i)
        if (member->procedures[i].offset == offset) return &member->procedures[i];
    return NULL;
}

static int procedure_order(const void *left, const void *right) {
    const post_proc *a = *(post_proc *const *)left, *b = *(post_proc *const *)right;
    if (a->value->start != b->value->start) return a->value->start < b->value->start ? -1 : 1;
    return a->ordinal < b->ordinal ? -1 : a->ordinal > b->ordinal;
}

static int index_member(post_member *member) {
    module_file *module = member->module;
    size_t remaining = module->header.constant_size / sizeof(chameleon_constant), i, j;
    int at = module->header.proc_head;
    post_proc **ordered;
    member->initializerfree = 1;
    while (at >= 0 && remaining--) {
        const proc_constant *proc = (const proc_constant *)constant_at(module,(size_t)at,sizeof(*proc));
        post_proc *grown;
        if (!proc || proc->base.type != PROC_CONST || proc->locals < 0 ||
            !memchr(proc->name,0,proc->base.size_in_pool - offsetof(proc_constant,name)) ||
            !text_field(proc->name) || member->count == SIZE_MAX / sizeof(*grown)) return 0;
        grown = realloc(member->procedures,(member->count + 1u) * sizeof(*grown));
        if (!grown) return 0;
        member->procedures = grown;
        grown = &member->procedures[member->count];
        grown->value = proc; grown->offset = (size_t)at;
        grown->ordinal = member->count; grown->canonical = SIZE_MAX;
        grown->private_layout = 0; grown->entryonly = 0;
        ++member->count;
        at = proc->next;
    }
    if (at >= 0) return 0;
    at = module->header.meta_head;
    remaining = module->header.constant_size / sizeof(chameleon_constant);
    while (at >= 0 && remaining--) {
        const meta_entry *entry = (const meta_entry *)constant_at(module,(size_t)at,sizeof(*entry));
        size_t owner = SIZE_MAX;
        post_proc *proc;
        if (!entry) return 0;
        if (entry->base.type == META_INITIALIZER) member->initializerfree = 0;
        if (entry->base.type == META_INLINED_PRIVATE)
            owner = ((const meta_inlined_private_constant *)entry)->procedure;
        if (entry->base.type == META_INLINE_REGION)
            owner = ((const meta_inline_region_constant *)entry)->procedure;
        proc = procedure_offset(member,owner);
        if (proc) proc->private_layout = 1;
        if (entry->base.type == META_ENTRY_STATE) {
            proc = procedure_offset(member,((const meta_entry_state_constant *)entry)->procedure);
            if (proc) proc->entryonly = 1;
        }
        at = entry->next;
    }
    if (at >= 0 || member->count > SIZE_MAX / sizeof(*ordered)) return 0;
    ordered = malloc(member->count * sizeof(*ordered));
    if (!ordered && member->count) return 0;
    for (i = 0; i < member->count; ++i) ordered[i] = &member->procedures[i];
    qsort(ordered,member->count,sizeof(*ordered),procedure_order);
    for (i = 0; i < member->count; i = j) {
        int compatible = 1;
        j = i + 1u;
        while (j < member->count && ordered[j]->value->start == ordered[i]->value->start) ++j;
        if (ordered[i]->value->start >= module->header.instruction_size) compatible = 0;
        if (j > i + 1u) {
            size_t k;
            for (k = i; k < j; ++k)
                if (ordered[k]->value->locals != ordered[i]->value->locals ||
                    ordered[k]->private_layout) compatible = 0;
        }
        if (compatible) {
            size_t k;
            /* The ordinary disassembler names the last same-start PROC. */
            for (k = i; k < j; ++k) ordered[k]->canonical = ordered[j - 1u]->ordinal;
        }
    }
    free(ordered);
    return 1;
}

static int read_image(const char *path, post_image *image) {
    FILE *input = fopen(path,"rb");
    rxbin_reader reader;
    rx_sha256_context hash;
    unsigned char bytes[RX_SHA256_FILE_CHUNK_SIZE], digest[RX_SHA256_DIGEST_SIZE];
    size_t length, i;
    int state;
    module_file *module = NULL;
    if (!input) return failure("cannot open input image");
    rx_sha256_init(&hash);
    while ((length = fread(bytes,1u,sizeof(bytes),input)) != 0u) rx_sha256_update(&hash,bytes,length);
    if (ferror(input) || fseek(input,0,SEEK_SET)) { fclose(input); return failure("cannot read input image"); }
    rx_sha256_final(&hash,digest);
    for (i = 0; i < sizeof(digest); ++i) snprintf(image->digest + i * 2u,3u,"%02x",digest[i]);
    rxbin_reader_init_file(&reader,input);
    while ((state = rxbin_reader_next_module(&reader,&module)) == 0) {
        post_member *grown;
        if (image->count == SIZE_MAX / sizeof(*grown) ||
            module->semantic_module_index != image->count ||
            (image->count && module->semantic_graph != image->members[0].module->semantic_graph)) {
            free_module(module); module = NULL; state = -1; break;
        }
        grown = realloc(image->members,(image->count + 1u) * sizeof(*grown));
        if (!grown) { free_module(module); module = NULL; state = -1; break; }
        image->members = grown;
        memset(&grown[image->count],0,sizeof(*grown));
        grown[image->count++].module = module;
        module = NULL;
        if (!index_member(&grown[image->count - 1u])) { state = -1; break; }
    }
    rxbin_reader_close(&reader);
    fclose(input);
    free_module(module);
    if (state != 1 || !image->count) {
        close_image(image);
        return failure("requires one valid nonempty linked image");
    }
    return 1;
}

static void binary_space(bin_space *space, module_file *module) {
    memset(space,0,sizeof(*space));
    space->globals = module->header.globals;
    space->inst_size = module->header.instruction_size;
    space->const_size = module->header.constant_size;
    space->binary = module->instructions;
    space->const_pool = module->constant;
}

static FILE *open_member_output(const char *directory, const char *name) {
    size_t a = strlen(directory), b = strlen(name);
    char *path;
    FILE *output;
    if (a > SIZE_MAX - b - 2u) return NULL;
    path = malloc(a + b + 2u);
    if (!path) return NULL;
    snprintf(path,a + b + 2u,"%s/%s",directory,name);
    output = fopen(path,"wb");
    free(path);
    return output;
}

static post_proc *resolve_target(post_image *image, size_t caller, size_t offset,
                                 size_t *provider, char *spelling, size_t size) {
    post_member *member = &image->members[caller];
    module_file *module = member->module;
    const chameleon_constant *entry = constant_at(module,offset,sizeof(*entry));
    const proc_constant *proc;
    const expose_proc_constant *exposed;
    post_proc *local;
    RxCallableId callable;
    RxGraphCallableView view;
    if (!entry) return NULL;
    if (entry->type == BINARY_CONST) {
        const string_constant *binary = (const string_constant *)entry;
        rxinl_qualified_proc_view exact;
        if (!rxinl_qualified_proc_decode(binary->string,binary->string_len,&exact) || !exact.sealed ||
            exact.image_module >= image->count ||
            exact.provider_procedure >= image->members[exact.image_module].count) return NULL;
        snprintf(spelling,size,"@%u::%u",exact.image_module,exact.provider_procedure);
        *provider = exact.image_module;
        return &image->members[*provider].procedures[exact.provider_procedure];
    }
    if (entry->type != PROC_CONST) return NULL;
    proc = (const proc_constant *)entry;
    if (strlen(proc->name) >= size) return NULL;
    memcpy(spelling,proc->name,strlen(proc->name) + 1u);
    local = procedure_offset(member,offset);
    if (local) { *provider = caller; return local; }
    exposed = (const expose_proc_constant *)constant_at(module,proc->exposed,sizeof(*exposed));
    if (!exposed || exposed->base.type != EXPOSE_PROC_CONST || !exposed->imported ||
        exposed->procedure != offset) return NULL;
    callable = rx_graph_find_callable(module->semantic_graph,exposed->index);
    if (callable == RX_GRAPH_NONE || !rx_graph_callable(module->semantic_graph,callable,&view) ||
        view.procedure.module_index >= image->count || view.procedure.procedure_offset > SIZE_MAX) return NULL;
    *provider = view.procedure.module_index;
    /* The common graph owns code addresses, not constant-pool offsets. Match
     * its exact provider and exposure within that one physical interval. */
    {
        post_member *selected = &image->members[*provider];
        size_t i;
        for (i = 0; i < selected->count; ++i) {
            const proc_constant *definition = selected->procedures[i].value;
            const expose_proc_constant *binding;
            if (definition->start != view.procedure.procedure_offset) continue;
            binding = (const expose_proc_constant *)constant_at(selected->module,definition->exposed,sizeof(*binding));
            if (binding && binding->base.type == EXPOSE_PROC_CONST && !binding->imported &&
                !strcmp(binding->index,exposed->index)) return &selected->procedures[i];
        }
    }
    return NULL;
}

static int export_image(post_image *image, const char *directory) {
    FILE *manifest = open_member_output(directory,"manifest.tsv"), *source;
    size_t m, p;
    int ok = 1;
    bin_space space;
    if (!manifest) return failure("cannot create snapshot manifest");
    fprintf(manifest,"LLPOST1\nimage\t%s\nmembers\t%lu\n",image->digest,(unsigned long)image->count);
    for (m = 0; m < image->count && ok; ++m) {
        post_member *member = &image->members[m];
        const bin_code *code = member->module->instructions;
        size_t at = 0;
        if (!text_field(member->module->name)) { ok = 0; break; }
        fprintf(manifest,"member\t%lu\t%s\t%d\n",(unsigned long)m,
                member->module->name,member->initializerfree);
        for (p = 0; p < member->count; ++p) {
            post_proc *proc = &member->procedures[p];
            if (proc->canonical == SIZE_MAX) continue;
            fprintf(manifest,"procedure\t%lu\t%lu\t%s\t%lu\tprocedure-%lu-%lu.rxas\n",
                    (unsigned long)m,(unsigned long)p,proc->value->name,
                    (unsigned long)proc->canonical,(unsigned long)m,(unsigned long)proc->canonical);
        }
        while (at < member->module->header.instruction_size) {
            int opcode = code[at].instruction.opcode;
            OpFormat format = rxbin_opcode_format(opcode);
            size_t width = rxop_format_operand_count(format), j;
            for (j = 0; j < width; ++j) {
                char spelling[4096]; size_t provider;
                post_proc *target;
                if (rxop_format_operand_type(format,j) != OP_FUNC) continue;
                target = resolve_target(image,m,code[at + j + 1u].index,&provider,spelling,sizeof(spelling));
                if (!target || target->canonical == SIZE_MAX || target->entryonly) continue;
                fprintf(manifest,"target\t%lu\t%s\t%lu\t%lu\n",(unsigned long)m,spelling,
                        (unsigned long)provider,(unsigned long)target->ordinal);
            }
            at += width + 1u;
        }
    }
    if (ferror(manifest)) ok = 0;
    if (fclose(manifest)) ok = 0;
    if (!ok) return failure("cannot export exact linked bindings");
    source = open_member_output(directory,"member-0.rxas");
    if (!source) return failure("cannot create root snapshot");
    binary_space(&space,image->members[0].module);
    disassemble(&space,image->members[0].module,source,0);
    ok = !ferror(source) && ftell(source) > 0;
    if (fclose(source)) ok = 0;
    return ok || failure("cannot write root snapshot");
}

static int project_procedure(post_image *image, size_t member, size_t ordinal,
                              const char *output, const char *digest) {
    FILE *target;
    bin_space space;
    int ok;
    post_proc *proc;
    if (strcmp(image->digest,digest)) return failure("snapshot image revision changed");
    if (member >= image->count || ordinal >= image->members[member].count)
        return failure("procedure identity is outside the exact image");
    proc = &image->members[member].procedures[ordinal];
    if (proc->canonical == SIZE_MAX) return failure("procedure layout is not represented");
    proc = &image->members[member].procedures[proc->canonical];
    target = fopen(output,"wb");
    if (!target) return failure("cannot create procedure snapshot");
    binary_space(&space,image->members[member].module);
    ok = disassemble_procedure(&space,image->members[member].module,target,proc->offset);
    if (fclose(target)) ok = 0;
    return ok || failure("cannot write procedure snapshot");
}

/* The cleanup preserves callable identities. Requiring the original procedure
 * inventory/order keeps every other member's sealed QPR ordinal unchanged. */
static int same_inventory(const post_member *old, const post_member *candidate) {
    size_t i;
    if (old->count != candidate->count || old->initializerfree != candidate->initializerfree ||
        old->module->header.globals != candidate->module->header.globals) return 0;
    for (i = 0; i < old->count; ++i)
        if (strcmp(old->procedures[i].value->name,candidate->procedures[i].value->name) ||
            old->procedures[i].entryonly != candidate->procedures[i].entryonly) return 0;
    return 1;
}

static int same_exposure(const module_file *left, const chameleon_constant *a,
                          const module_file *right, const chameleon_constant *b) {
    if (a->type != b->type) return 0;
    if (a->type == EXPOSE_REG_CONST) {
        const expose_reg_constant *x = (const expose_reg_constant *)a, *y = (const expose_reg_constant *)b;
        return x->global_reg == y->global_reg && !strcmp(x->index,y->index);
    }
    if (a->type == EXPOSE_PROC_CONST) {
        const expose_proc_constant *x = (const expose_proc_constant *)a, *y = (const expose_proc_constant *)b;
        const proc_constant *p = (const proc_constant *)constant_at(left,x->procedure,sizeof(*p));
        const proc_constant *q = (const proc_constant *)constant_at(right,y->procedure,sizeof(*q));
        return p && q && x->imported == y->imported && !strcmp(x->index,y->index) && !strcmp(p->name,q->name);
    }
    return 0;
}

static int same_exposures(const module_file *left, const module_file *right) {
    int a = left->header.expose_head, b;
    size_t count = 0, other = 0;
    while (a >= 0) {
        const chameleon_constant *entry = constant_at(left,(size_t)a,sizeof(*entry));
        int found = 0;
        if (!entry) return 0;
        for (b = right->header.expose_head; b >= 0;) {
            const chameleon_constant *peer = constant_at(right,(size_t)b,sizeof(*peer));
            if (!peer) return 0;
            if (same_exposure(left,entry,right,peer)) found = 1;
            if (peer->type == EXPOSE_PROC_CONST) b = ((const expose_proc_constant *)peer)->next;
            else if (peer->type == EXPOSE_REG_CONST) b = ((const expose_reg_constant *)peer)->next;
            else return 0;
        }
        if (!found) return 0;
        ++count;
        if (entry->type == EXPOSE_PROC_CONST) a = ((const expose_proc_constant *)entry)->next;
        else if (entry->type == EXPOSE_REG_CONST) a = ((const expose_reg_constant *)entry)->next;
        else return 0;
    }
    for (b = right->header.expose_head; b >= 0; ++other) {
        const chameleon_constant *entry = constant_at(right,(size_t)b,sizeof(*entry));
        if (!entry) return 0;
        if (entry->type == EXPOSE_PROC_CONST) b = ((const expose_proc_constant *)entry)->next;
        else if (entry->type == EXPOSE_REG_CONST) b = ((const expose_reg_constant *)entry)->next;
        else return 0;
    }
    return count == other;
}

static const meta_initializer_constant *next_initializer(const module_file *module,
                                                         int *cursor) {
    while (*cursor >= 0) {
        const meta_entry *entry = (const meta_entry *)constant_at(module,(size_t)*cursor,sizeof(*entry));
        if (!entry) { *cursor = -1; return NULL; }
        *cursor = entry->next;
        if (entry->base.type == META_INITIALIZER) return (const meta_initializer_constant *)entry;
    }
    return NULL;
}

static int same_initializers(const module_file *left, const module_file *right) {
    int a = left->header.meta_head, b = right->header.meta_head;
    for (;;) {
        const meta_initializer_constant *x = next_initializer(left,&a), *y = next_initializer(right,&b);
        const string_constant *xs, *ys;
        const proc_constant *xp, *yp;
        if (!x || !y) return x == y;
        xs = (const string_constant *)constant_at(left,x->symbol,sizeof(*xs));
        ys = (const string_constant *)constant_at(right,y->symbol,sizeof(*ys));
        xp = (const proc_constant *)constant_at(left,x->function,sizeof(*xp));
        yp = (const proc_constant *)constant_at(right,y->function,sizeof(*yp));
        if (!xs || !ys || !xp || !yp || strcmp(xs->string,ys->string) || strcmp(xp->name,yp->name)) return 0;
    }
}

static int restore_member_identity(module_file *candidate, const module_file *original) {
    char *name = malloc(strlen(original->name) + 1u);
    char *description = malloc(strlen(original->description) + 1u);
    if (!name || !description) { free(name); free(description); return 0; }
    strcpy(name,original->name); strcpy(description,original->description);
    free(candidate->name); free(candidate->description);
    candidate->name = name; candidate->description = description;
    return 1;
}

static int seal_candidate(post_image *image, size_t member, module_file *candidate) {
    bin_code *code = candidate->instructions;
    size_t at = 0;
    int metadata = candidate->header.meta_head;
    while (at < candidate->header.instruction_size) {
        int opcode = code[at].instruction.opcode;
        OpFormat format = rxbin_opcode_format(opcode);
        size_t width = rxop_format_operand_count(format), j;
        for (j = 0; j < width; ++j) {
            string_constant *binary;
            rxinl_qualified_proc_view exact;
            if (rxop_format_operand_type(format,j) != OP_FUNC) continue;
            binary = (string_constant *)constant_at(candidate,code[at + j + 1u].index,sizeof(chameleon_constant));
            if (!binary || binary->base.type != BINARY_CONST) continue;
            if (!rxinl_qualified_proc_decode(binary->string,binary->string_len,&exact) ||
                exact.image_module >= image->count ||
                exact.provider_procedure >= image->members[exact.image_module].count ||
                !rxinl_qualified_proc_seal(binary->string,binary->string_len)) return 0;
        }
        at += width + 1u;
    }
    while (metadata >= 0) {
        meta_entry *entry = (meta_entry *)((unsigned char *)candidate->constant + metadata);
        if (entry->base.type == META_INLINED_PRIVATE) {
            meta_inlined_private_constant *binding = (meta_inlined_private_constant *)entry;
            string_constant *binary = (string_constant *)((unsigned char *)candidate->constant + binding->provider);
            rxinl_module_ref_view ref;
            size_t provider = 0;
            if (!rxinl_module_ref_decode(binary->string,binary->string_len,&ref)) return 0;
            if (ref.self_relative) provider = member;
            else if (ref.sealed) provider = ref.image_module;
            else {
                size_t i;
                if (ref.selector_length < 2u || ref.selector[0] != '@') return 0;
                for (i = 1; i < ref.selector_length; ++i) {
                    unsigned digit = (unsigned char)ref.selector[i] - '0';
                    if (digit > 9u || provider > (UINT32_MAX - digit) / 10u) return 0;
                    provider = provider * 10u + digit;
                }
            }
            if (provider >= image->count || binding->global_index >= (uint32_t)image->members[provider].module->header.globals ||
                !rxinl_module_ref_seal(binary->string,binary->string_len,(uint32_t)provider)) return 0;
        }
        metadata = entry->next;
    }
    return 1;
}

static RxGraph *replacement_graph(module_file **modules, size_t count) {
    char *error = NULL;
    RxGraph *graph = rx_graph_build_crexx(modules,count,&error);
    size_t m;
    if (!graph) {
        fprintf(stderr,"LL_RXAS_POST_IMAGE: common graph: %s\n",error ? error : "construction failed");
        free(error); return NULL;
    }
    free(error);
    for (m = 0; m < count; ++m) {
        module_file *module = modules[m];
        bin_code *code = module->instructions;
        size_t at = 0;
        if (!module->graph_operands) continue;
        while (at < module->header.instruction_size) {
            int opcode = code[at].instruction.opcode;
            size_t width = rxop_format_operand_count(rxbin_opcode_format(opcode)), j;
            for (j = 0; j < width; ++j) {
                uint32_t id; char *text;
                if (rx_graph_operand_kind(opcode,(unsigned)j) == RX_GRAPH_OPERAND_NONE) continue;
                text = rx_graph_operand_text(module->semantic_graph,opcode,(unsigned)j,(uint32_t)code[at + j + 1u].index);
                error = NULL;
                if (!text || !rx_graph_resolve_operand(graph,opcode,(unsigned)j,text,&id,&error)) {
                    free(text); free(error); rx_graph_release(&graph); return NULL;
                }
                code[at + j + 1u].index = id;
                free(text); free(error);
            }
            at += width + 1u;
        }
    }
    return graph;
}

static int replace_member(post_image *image, size_t member, const char *replacement,
                           const char *output, const char *digest) {
    post_image candidate = {0};
    module_file **modules = NULL;
    RxGraph *graph = NULL;
    FILE *staged = NULL, *target = NULL;
    unsigned char buffer[32768];
    size_t i, length;
    int ok = 0;
    if (strcmp(image->digest,digest)) return failure("snapshot image revision changed");
    if (member >= image->count || !read_image(replacement,&candidate)) return 0;
    if (candidate.count != 1u || !same_inventory(&image->members[member],&candidate.members[0]) ||
        !same_exposures(image->members[member].module,candidate.members[0].module) ||
        !same_initializers(image->members[member].module,candidate.members[0].module)) {
        failure("replacement changes the exact procedure inventory, globals or initializer contract"); goto done;
    }
    /* Assembly staging filenames are not a runtime module rename. */
    if (!restore_member_identity(candidate.members[0].module,image->members[member].module)) goto done;
    if (!seal_candidate(image,member,candidate.members[0].module)) {
        failure("replacement has an invalid exact dependency"); goto done;
    }
    modules = malloc(image->count * sizeof(*modules));
    if (!modules) goto done;
    for (i = 0; i < image->count; ++i)
        modules[i] = i == member ? candidate.members[0].module : image->members[i].module;
    graph = replacement_graph(modules,image->count);
    staged = tmpfile();
    if (!graph || !staged || write_modules(modules,image->count,graph,staged) ||
        fflush(staged) || fseek(staged,0,SEEK_SET)) {
        failure(rxbin_last_error() ? rxbin_last_error() : "replacement encoding failed"); goto done;
    }
    /* Validation/refusal cannot truncate a previously published output. */
    target = fopen(output,"wb");
    if (!target) { failure("cannot open replacement output"); goto done; }
    while ((length = fread(buffer,1u,sizeof(buffer),staged)) != 0u)
        if (fwrite(buffer,1u,length,target) != length) goto done;
    ok = !ferror(staged) && !ferror(target);
done:
    if (target && fclose(target)) ok = 0;
    if (staged) fclose(staged);
    rx_graph_release(&graph);
    free(modules);
    close_image(&candidate);
    return ok;
}

static int ordinal(const char *text, size_t *value) {
    const unsigned char *p = (const unsigned char *)text;
    size_t result = 0;
    if (!*p) return 0;
    while (*p) {
        unsigned digit = *p++ - '0';
        if (digit > 9u || result > (SIZE_MAX - digit) / 10u) return 0;
        result = result * 10u + digit;
    }
    *value = result;
    return 1;
}

int main(int argc, char **argv) {
    post_image image = {0};
    size_t member = 0, procedure = 0;
    int ok = 0;
    if (!((argc == 4 && !strcmp(argv[1],"export")) ||
          (argc == 7 && !strcmp(argv[1],"procedure") && ordinal(argv[3],&member) && ordinal(argv[4],&procedure)) ||
          (argc == 7 && !strcmp(argv[1],"replace") && ordinal(argv[3],&member)))) {
        fprintf(stderr,"Usage: llrxaspost-image export INPUT DIRECTORY\n"
                       "       llrxaspost-image procedure INPUT MEMBER ORDINAL OUTPUT SHA256\n"
                       "       llrxaspost-image replace INPUT MEMBER CANDIDATE OUTPUT SHA256\n");
        return 2;
    }
    if (!read_image(argv[2],&image)) return 1;
    if (!strcmp(argv[1],"export")) ok = export_image(&image,argv[3]);
    else if (!strcmp(argv[1],"procedure"))
        ok = project_procedure(&image,member,procedure,argv[5],argv[6]);
    else ok = replace_member(&image,member,argv[4],argv[5],argv[6]);
    close_image(&image);
    return ok ? 0 : 1;
}
