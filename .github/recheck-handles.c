/* Diagnostic only. Keep the maintained stream test in a separate process. */
#define main lifecycle_test
#include "../compiler/tests/src/test_classic_stream_lifecycle.c"
#undef main
#ifdef _WIN32
#include <tlhelp32.h>
static void show_modules(void) {
    MODULEENTRY32 m;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    CHECK(snapshot != INVALID_HANDLE_VALUE);
    m.dwSize = sizeof(m);
    CHECK(Module32First(snapshot, &m));
    do {
        if (_strnicmp(m.szExePath, "C:\\Windows\\", 11))
            printf("\n  %s",m.szExePath);
    } while (Module32Next(snapshot, &m));
    CHECK(CloseHandle(snapshot));
}
static void load_only(const char *bin) {
    const char *names[] = {"rxcstream", "rxfs", "rxhash", "rxid", "rxplatform", "rxconsole", "rxvector", NULL};
    char path[4096];
    int i,j;
    for(i=0;names[i];++i) {
        snprintf(path,sizeof(path),"%s/%s.rxplugin",bin,names[i]);
        if(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES) continue;
        printf("%s:",names[i]);
        for(j=0;j<3;++j) {
            long start=handles();
            HMODULE mod=LoadLibraryA(path);
            CHECK(mod);
            printf(" load %+ld",handles()-start);
            CHECK(FreeLibrary(mod));
            printf(" unload %+ld",handles()-start);
        }
        puts("");
    }
}
#endif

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
#ifdef _WIN32
            if (i==1) show_modules();
#endif
            read_one(ctx,stream,"\0",1);
            printf(" read %+ld", handles()-base);
            rxvml_value_free(stream);
            printf(" free %+ld", handles()-base);
        }
        rxvml_destroy(ctx);
        printf(" destroy %+ld\n", handles()-base);
    }
    CHECK(!remove(argv[2]));
#ifdef _WIN32
    load_only(argv[1]);
#endif
    return 0;
}
