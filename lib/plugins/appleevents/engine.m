#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include "engine.h"

// One batch owns the lexical state and the argument snapshots for a single tell.
@interface RXAppleBatch : NSObject
@property NSMutableString *source;
@property NSMutableArray<NSString *> *values;
@property NSMutableArray<NSString *> *parameters;
@property NSUInteger depth;
@property unichar quote;
@end
@implementation RXAppleBatch
- (instancetype)init {
    if ((self = [super init])) {
        _source = [NSMutableString string];
        _values = [NSMutableArray array];
        _parameters = [NSMutableArray array];
    }
    return self;
}
- (BOOL)append:(NSString *)line bindings:(NSDictionary *)bindings {
    if (_source.length) [_source appendString:@"\n"];
    BOOL comment = NO;
    NSUInteger start = 0;
    for (NSUInteger i = 0; i < line.length; i++) {
        unichar c = [line characterAtIndex:i];
        unichar next = i+1 < line.length ? [line characterAtIndex:i+1] : 0;
        if (comment) {
            if (c == '\n' || c == '\r') comment = NO;
        } else if (_quote) {
            if (c == '\\' && next) i++;
            else if (c == _quote) _quote = 0;
        } else if (c == '(' && next == '*') {
            _depth++;
            i++;
        } else if (_depth) {
            if (c == '*' && next == ')') { _depth--; i++; }
        } else if (c == '#' || (c == '-' && next == '-')) {
            comment = YES;
        } else if (c == '"' || c == '|') {
            _quote = c;
        } else if (c == '$' && next == '{') {
            NSRange end = [line rangeOfString:@"}" options:0 range:NSMakeRange(i+2,line.length-i-2)];
            if (end.location == NSNotFound) return NO;
            NSString *key = [line substringWithRange:NSMakeRange(i+2,end.location-i-2)];
            NSString *value = bindings[key.uppercaseString];
            if (!value || !key.length) return NO;
            NSString *name = [@"rx" stringByAppendingString:
                [NSUUID.UUID.UUIDString stringByReplacingOccurrencesOfString:@"-" withString:@""]];
            [_parameters addObject:name];
            [_values addObject:value];
            [_source appendString:[line substringWithRange:NSMakeRange(start,i-start)]];
            [_source appendString:name];
            i = end.location;
            start = i+1;
        }
    }
    [_source appendString:[line substringFromIndex:start]];
    return YES;
}
@end

static NSString *decode(Text text) {
    if (text.length && (!text.data || memchr(text.data, 0, text.length))) return nil;
    return [[NSString alloc] initWithBytes:text.data length:text.length encoding:NSUTF8StringEncoding];
}

static void emit(Output out, int index, NSString *value) {
    NSData *data = [value dataUsingEncoding:NSUTF8StringEncoding];
    out.write(out.context, index, (Text){data.length ? data.bytes : "", data.length});
}

static NSString *resolve(NSString *target, BOOL byID) {
#ifdef RXAE_TEST
    const char *missing = getenv("RXAE_TEST_MISSING");
    if (missing && [target isEqualToString:[NSString stringWithUTF8String:missing]]) return nil;
    if (byID && [target hasPrefix:@"com.apple."]) return target;
    if ([target caseInsensitiveCompare:@"Test"] == NSOrderedSame ||
        [target caseInsensitiveCompare:@"Keynote"] == NSOrderedSame) return @"test.local";
    return nil;
#else
    if (!target.length || [target containsString:@"/"]) return nil;
    NSWorkspace *workspace = NSWorkspace.sharedWorkspace;
    NSFileManager *fm = NSFileManager.defaultManager;
    NSMutableSet<NSString *> *matches = [NSMutableSet set];
    if (byID) {
        if ([target rangeOfString:@"[^a-zA-Z0-9.-]" options:NSRegularExpressionSearch].location != NSNotFound)
            return nil;
        for (NSURL *url in [workspace URLsForApplicationsWithBundleIdentifier:target])
            [matches addObject:url.path.stringByResolvingSymlinksInPath];
    } else {
        // Launch Services still offers display-name lookup only through this API.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        NSString *preferred = [workspace fullPathForApplication:target];
#pragma clang diagnostic pop
        if (preferred) [matches addObject:preferred.stringByResolvingSymlinksInPath];
    }
    // Launch Services can be unavailable in CLI hosts. Also check standard
    // locations to catch duplicate names hidden by the preferred application.
    NSMutableArray *roots = [[fm URLsForDirectory:NSApplicationDirectory inDomains:NSAllDomainsMask] mutableCopy];
    [roots addObject:[NSURL fileURLWithPath:@"/System/Library/CoreServices"]];
    [roots addObject:[NSURL fileURLWithPath:@"/System/Applications/Utilities"]];
    for (NSURL *root in roots) {
        for (NSURL *url in [fm contentsOfDirectoryAtURL:root includingPropertiesForKeys:nil
                                                options:NSDirectoryEnumerationSkipsHiddenFiles error:nil]) {
            if (![url.pathExtension.lowercaseString isEqual:@"app"]) continue;
            NSString *key = byID ? [NSBundle bundleWithURL:url].bundleIdentifier
                                 : url.lastPathComponent.stringByDeletingPathExtension;
            if ((key && [key caseInsensitiveCompare:target] == NSOrderedSame) ||
                (!byID && [[fm displayNameAtPath:url.path] caseInsensitiveCompare:target] == NSOrderedSame))
                [matches addObject:url.path.stringByResolvingSymlinksInPath];
        }
    }
    if (matches.count != 1) return nil;
    NSString *identifier = [NSBundle bundleWithPath:matches.anyObject].bundleIdentifier;
    if (!identifier.length || [identifier rangeOfString:@"[^a-zA-Z0-9.-]" options:NSRegularExpressionSearch].location != NSNotFound)
        return nil;
    if ([workspace URLsForApplicationsWithBundleIdentifier:identifier].count > 1) return nil;
    return identifier;
#endif
}

static int scriptError(NSDictionary *info, NSString *phase, NSString *script, NSUInteger offset, NSString **error) {
    int code = [info[NSAppleScriptErrorNumber] intValue] ?: -30004;
    NSValue *range = info[NSAppleScriptErrorRange];
    NSString *location = @"";
    if (range && range.rangeValue.location >= offset && range.rangeValue.location <= script.length) {
        NSString *before = [script substringWithRange:NSMakeRange(offset,range.rangeValue.location-offset)];
        location = [NSString stringWithFormat:@" line %lu", (unsigned long)[before componentsSeparatedByString:@"\n"].count];
    }
    *error = [NSString stringWithFormat:@"%@%@ (%d) %@", phase, location, code,
                       info[NSAppleScriptErrorMessage] ?: @"AppleScript failed"];
    return code;
}

static int invoke(RXAppleBatch *batch, NSString *bundle, NSString **result, NSString **error) {
#ifdef RXAE_TEST
    (void)bundle;
    if ([batch.source isEqual:@"deny"] || [batch.source isEqual:@"timeout"]) {
        *error = @"execute simulated failure";
        return [batch.source isEqual:@"deny"] ? -1743 : -1712;
    }
#endif
    NSString *prefix = [NSString stringWithFormat:@"on rxinvoke(%@)\n",
                        [batch.parameters componentsJoinedByString:@", "]];
#ifdef RXAE_TEST
    NSString *target = @"me";
#else
    NSString *target = [NSString stringWithFormat:@"application id \"%@\"", bundle];
#endif
    prefix = [prefix stringByAppendingFormat:@"with timeout of 60 seconds\ntell %@\n", target];
    NSString *script = [NSString stringWithFormat:@"%@%@\nend tell\nend timeout\nend rxinvoke",
                         prefix, batch.source];
    NSAppleScript *program = [[NSAppleScript alloc] initWithSource:script];
    NSDictionary *info = nil;
    if (![program compileAndReturnError:&info]) return scriptError(info, @"compile", script, prefix.length, error);
    NSAppleEventDescriptor *event = [NSAppleEventDescriptor appleEventWithEventClass:kASAppleScriptSuite
        eventID:kASSubroutineEvent targetDescriptor:[NSAppleEventDescriptor nullDescriptor]
        returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
    [event setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"rxinvoke"] forKeyword:keyASSubroutineName];
    NSAppleEventDescriptor *args = [NSAppleEventDescriptor listDescriptor];
    for (NSString *value in batch.values)
        [args insertDescriptor:[NSAppleEventDescriptor descriptorWithString:value] atIndex:0];
    [event setParamDescriptor:args forKeyword:keyDirectObject];
    NSAppleEventDescriptor *reply = [program executeAppleEvent:event error:&info];
    if (!reply || info) return scriptError(info, @"execute", script, prefix.length, error);
    switch (reply.descriptorType) {
        case typeNull: break;
        case typeType:
            if (reply.typeCodeValue == cMissingValue) break;
            goto unsupported;
        case typeBoolean: case typeTrue: case typeFalse:
            *result = reply.booleanValue ? @"1" : @"0"; break;
        case typeSInt16: case typeSInt32: case typeSInt64: case typeUInt32:
            *result = reply.stringValue; break;
        case typeIEEE32BitFloatingPoint: case typeIEEE64BitFloatingPoint:
            *result = @(reply.doubleValue).stringValue; break;
        case typeChar: case typeUnicodeText: case typeUTF8Text: case typeUTF16ExternalRepresentation:
            *result = reply.stringValue; break;
        default:
        unsupported:
            *error = [NSString stringWithFormat:@"decode unsupported descriptor 0x%08x", (unsigned)reply.descriptorType];
            return -30003;
    }
    return 0;
}

void *ae_create(void) {
    return (__bridge_retained void *)[NSMutableDictionary new];
}
void ae_destroy(void *engine) {
    @autoreleasepool { (void)(__bridge_transfer NSMutableDictionary *)engine; }
}

int ae_command(void *engine, Text environment, Text operation, Text source,
               Text *bindings, size_t count, Output output) {
    @autoreleasepool {
        NSMutableDictionary *sessions = (__bridge NSMutableDictionary *)engine;
        NSString *name = decode(environment), *op = decode(operation), *line = decode(source);
        NSString *application = name;
        BOOL classic = [name hasSuffix:@"CLASSIC"];
        BOOL studio = [name hasSuffix:@"STUDIO"];
        if (classic || studio)
            application = [name substringToIndex:name.length - (classic ? @"CLASSIC".length : @"STUDIO".length)];
        BOOL generic = [name isEqual:@"APPLEEVENTS"];
        if ((!generic && ![@[@"KEYNOTE", @"NUMBERS", @"PAGES"] containsObject:application]) ||
            (!generic && ([op isEqual:@"NAME"] || [op isEqual:@"ID"])) ||
            ![@[@"RUN", @"QUEUE", @"EXECUTE", @"CANCEL", @"NAME", @"ID"] containsObject:op])
            return -30001;
        NSMutableDictionary *state = sessions[name];
        if (!state) sessions[name] = state = [NSMutableDictionary dictionary];
        NSString *bundle = state[@"bundle"], *error = nil, *result = nil;
        RXAppleBatch *batch = state[@"batch"];
        int status = 0;
        BOOL execute = [op isEqual:@"EXECUTE"];
        BOOL queue = [op isEqual:@"QUEUE"];
        if (execute || [op isEqual:@"CANCEL"]) [state removeObjectForKey:@"batch"];
        if (!line || count % 2) {
            error = @"input invalid UTF-8, NUL or binding list";
            status = -30002;
        } else if ([op isEqual:@"CANCEL"]) {
            // Dropping the last batch reference also releases captured values.
        } else if (!queue && !NSThread.isMainThread) {
            error = @"dispatch requires the main thread";
            status = -30005;
        } else if ([op isEqual:@"NAME"] || [op isEqual:@"ID"]) {
            NSString *selected = resolve(line, [op isEqual:@"ID"]);
            if (selected) state[@"bundle"] = bundle = selected;
            else { error = @"resolve missing, ambiguous or invalid application"; status = -30006; }
        } else {
            if (!execute) {
                if (!queue || !batch) batch = [RXAppleBatch new];
                NSMutableDictionary *values = [NSMutableDictionary dictionary];
                for (size_t i = 0; i < count; i += 2) {
                    NSString *key = decode(bindings[i]), *value = decode(bindings[i+1]);
                    if (!key || !value) { status = -30002; break; }
                    values[key.uppercaseString] = value;
                }
                if (status || ![batch append:line bindings:values]) {
                    error = @"bind unavailable variable, invalid UTF-8 or NUL";
                    status = -30002;
                } else if (queue) state[@"batch"] = batch;
            }
            if (!status && !queue) {
                if (!bundle && !generic) {
                    // Explicit aliases must never send a command to another edition.
                    NSString *app = application.capitalizedString;
                    if (!studio) bundle = resolve([@"com.apple.iWork." stringByAppendingString:app], YES);
                    if (!bundle && !classic) bundle = resolve([@"com.apple." stringByAppendingString:app], YES);
                    if (!bundle && !classic && !studio) bundle = resolve(app, NO);
                    if (bundle) state[@"bundle"] = bundle;
                }
                if (!bundle || !batch) { error = @"resolve missing or ambiguous target or batch"; status = -30006; }
                else status = invoke(batch, bundle, &result, &error);
            }
        }
        emit(output, 0, bundle);
        emit(output, 1, result);
        emit(output, 2, error);
        return status;
    }
}
