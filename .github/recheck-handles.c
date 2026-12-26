/* Diagnostic only. Keep the maintained stream test in a separate process. */
#define main lifecycle_test
#include "../compiler/tests/src/test_classic_stream_lifecycle.c"
#undef main

int main(int argc, char **argv) {
    int i;
    long base;
    const char *modules[] = { "library", "classlib", "rxfnsc", "rxfnsg" };
    char path[4096];
    FILE *f;
    CHECK(argc == 3);
    f = fopen(argv[2], "wb");
    CHECK(f && fputc(0, f) == 0 && !fclose(f));
    base = handles();
    for (i = 0; i < 4; ++i) {
        int j;
        rxvml_context *ctx = rxvml_create(argv[1], 0);
        CHECK(ctx);
        printf("session %d: create %+ld", i, handles()-base);
        for (j=0; j<4; ++j) {
            snprintf(path, sizeof(path), "%s/%s", argv[1], modules[j]);
            CHECK(rxvml_load_module_file(ctx,path)>0);
            printf(" %s %+ld", modules[j], handles()-base);
        }
        if (i) {
            rxvml_value *stream = open_stream(ctx,argv[2]);
            printf(" open %+ld", handles()-base);
            read_one(ctx,stream,"\0",1);
            printf(" read %+ld", handles()-base);
            rxvml_value_free(stream);
            printf(" free %+ld", handles()-base);
        }
        rxvml_destroy(ctx);
        printf(" destroy %+ld\n", handles()-base);
    }
    CHECK(!remove(argv[2]));
    return 0;
}
