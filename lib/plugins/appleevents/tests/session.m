#import <Foundation/Foundation.h>
#include <pthread.h>
#include "../engine.h"

static Text text(const char *s) { return (Text){s, strlen(s)}; }
static void capture(void *context, int index, Text value) {
    NSMutableArray *fields = (__bridge NSMutableArray *)context;
    fields[index] = [[NSString alloc] initWithBytes:value.data length:value.length encoding:NSUTF8StringEncoding];
}

static int command(void *engine, const char *op, const char *line, NSMutableArray *fields) {
    return ae_command(engine, text("APPLEEVENTS"), text(op), text(line), NULL, 0,
                      (Output){(__bridge void *)fields, capture});
}

static void *worker(void *engine) {
    @autoreleasepool {
        int status = command(engine, "RUN", "return 1", [NSMutableArray array]);
        return (void *)(intptr_t)status;
    }
}

int main(void) {
    @autoreleasepool {
        void *first = ae_create(), *second = ae_create();
        NSMutableArray *fields = [NSMutableArray array];
        if (command(first, "NAME", "Test", fields)) return 1;
        if (command(first, "QUEUE", "return 123", fields)) return 2;
        if (command(second, "RUN", "return 1", fields) != -30006) return 3;
        if (command(second, "NAME", "Test", fields)) return 4;
        if (command(second, "QUEUE", "return 456", fields)) return 5;
        ae_destroy(second);
        if (command(first, "EXECUTE", "", fields) || ![fields[1] isEqual:@"123"]) return 6;
        pthread_t thread;
        void *result;
        if (pthread_create(&thread, NULL, worker, first) || pthread_join(thread, &result)) return 7;
        if ((intptr_t)result != -30005) return 8;
        Text bad = {"a\0b",3};
        if (ae_command(first, text("APPLEEVENTS"), text("RUN"), bad, NULL, 0,
                       (Output){(__bridge void *)fields, capture}) != -30002) return 9;
        // Simulate a Studio-only installation, then a Classic-only one.
        Output output = {(__bridge void *)fields, capture};
        setenv("RXAE_TEST_MISSING", "com.apple.iWork.Pages", 1);
        if (ae_command(first, text("PAGESCLASSIC"), text("RUN"), text("return 1"),
                       NULL, 0, output) != -30006 || ![fields[0] isEqual:@""]) return 10;
        if (ae_command(first, text("PAGES"), text("RUN"), text("return 1"),
                       NULL, 0, output) || ![fields[0] isEqual:@"com.apple.Pages"]) return 11;
        setenv("RXAE_TEST_MISSING", "com.apple.Numbers", 1);
        if (ae_command(first, text("NUMBERSSTUDIO"), text("RUN"), text("return 1"),
                       NULL, 0, output) != -30006 || ![fields[0] isEqual:@""]) return 12;
        unsetenv("RXAE_TEST_MISSING");
        ae_destroy(first);
        return 0;
    }
}
