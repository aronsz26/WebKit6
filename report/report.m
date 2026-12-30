// webkit6-report: what the developer gets to know. on its own and with its own curl, so it works when the engine or safari do not.
//   report -      read the note from stdin
//   show          the numbers of the page in the settings, as json
//   diagnostics   the same to the developer, once a day unless somebody switched it off. launchd starts it
//   report FILE   everything that helps with a fault, FILE is what the person wrote. prints the number of the report
#import <Foundation/Foundation.h>
#import <CFNetwork/CFNetwork.h>
#include <curl/curl.h>
#include <errno.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <zlib.h>

#define PREFS @"/private/var/mobile/Library/Preferences/com.aronsz26.webkit6.safari"
#define CRASHES @"/private/var/mobile/Library/Logs/CrashReporter"
#ifndef REPORT_URL
#define REPORT_URL "https://report.classicproject.app/v1/report"
#endif

// curl asks these about cookies, there are none here. the real ones would bring all of icu
const void *psl_builtin(void) { return NULL; }
const void *psl_latest(const char *file) { (void)file; return NULL; }
void psl_free(void *psl) { (void)psl; }
int psl_is_cookie_domain_acceptable(const void *psl, const char *host, const char *domain) { (void)psl; (void)host; (void)domain; return 0; }
const char *psl_get_version(void) { return "0"; }
int psl_is_public_suffix(const void *psl, const char *domain) { (void)psl; (void)domain; return 0; }
int psl_check_version_number(int version) { (void)version; return 0; }

static id Plist(NSString *path) {
    id plist = [NSDictionary dictionaryWithContentsOfFile:path];
    return plist ? plist : [NSDictionary dictionary];
}

static NSString *System(const char *name) {
    char value[128] = { 0 };
    size_t size = sizeof value - 1;
    return sysctlbyname(name, value, &size, NULL, 0) ? @"?" : [NSString stringWithUTF8String:value];
}

// by chance and nothing of the iphone in it. a new installation gets a new one
static NSString *Number(void) {
    NSString *path = [PREFS stringByAppendingString:@".id.plist"], *number = [Plist(path) objectForKey:@"id"];
    if ([number isKindOfClass:[NSString class]] && [number length] == 11)
        return number;
    static const char letters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    unsigned char bytes[8];
    FILE *random = fopen("/dev/urandom", "r");
    BOOL ok = random && fread(bytes, 1, sizeof bytes, random) == sizeof bytes;
    if (random)
        fclose(random);
    if (!ok)
        return nil;
    NSMutableString *made = [NSMutableString stringWithString:@"WK-"];
    for (unsigned i = 0; i < sizeof bytes; ++i)
        [made appendFormat:@"%c", letters[bytes[i] % 32]];
    return [[NSDictionary dictionaryWithObject:made forKey:@"id"] writeToFile:path atomically:YES] ? made : nil;
}

// the newest first, by the date in the name
static NSArray *Files(NSString *folder, NSString *prefix, int days) {
    NSMutableArray *found = [NSMutableArray array];
    for (NSString *name in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:folder error:NULL]) {
        struct stat info;
        NSString *path = [folder stringByAppendingPathComponent:name];
        if ([name hasPrefix:prefix] && !lstat([path fileSystemRepresentation], &info) && S_ISREG(info.st_mode) && info.st_mtime > time(NULL) - days * 86400)
            [found addObject:path];
    }
    [found sortUsingSelector:@selector(compare:)];
    return [[found reverseObjectEnumerator] allObjects];
}

static NSString *Text(NSString *path) {
    id text = [Plist(path) objectForKey:@"description"];
    return [text isKindOfClass:[NSString class]] ? text : @"";
}

// how often safari was gone from the screen without a crash report: ios ended it, mostly for its memory. the loader notes from when to when.
// the reports of ios about that are for root only
static NSArray *Ended(int days) {
    NSMutableArray *found = [NSMutableArray array];
    NSArray *ended = [Plist([PREFS stringByAppendingString:@".guard.plist"]) objectForKey:@"ended"];
    if (![ended isKindOfClass:[NSArray class]] || ![ended count])
        return found;
    NSArray *crashes = Files(CRASHES, @"MobileSafari_", days);
    for (NSArray *time in ended) {
        if (![time isKindOfClass:[NSArray class]] || [time count] != 2)
            continue;
        double from = [[time objectAtIndex:0] doubleValue], to = [[time objectAtIndex:1] doubleValue];
        BOOL crashed = to < [[NSDate date] timeIntervalSince1970] - days * 86400;
        for (NSString *path in crashes) {
            struct stat info;
            crashed = crashed || (!stat([path fileSystemRepresentation], &info) && info.st_mtime >= from && info.st_mtime <= to);
        }
        if (!crashed)
            [found addObject:[NSString stringWithFormat:@"open since %@, gone at the start of %@", [NSDate dateWithTimeIntervalSince1970:from], [NSDate dateWithTimeIntervalSince1970:to]]];
    }
    return found;
}

static NSMutableDictionary *Numbers(void) {
    NSDictionary *settings = Plist([PREFS stringByAppendingString:@".plist"]), *guard = Plist([PREFS stringByAppendingString:@".guard.plist"]);
    id on = [settings objectForKey:@"Enabled"];
    NSString *fault = [guard objectForKey:@"fault"], *engine;
    if (on && ![on boolValue])
        engine = @"off";
    else if ([fault length])
        engine = @"did not load";
    else if ([[guard objectForKey:@"starts"] intValue] >= 3)
        engine = @"off after crashes";
    else
        engine = [guard objectForKey:@"loaded"] ? @"on" : @"not started yet";
    struct statfs disk;
    NSMutableDictionary *numbers = [NSMutableDictionary dictionary];
    [numbers setObject:[NSNumber numberWithInt:1] forKey:@"v"];
    [numbers setObject:@"WebKit6" forKey:@"app"];
    [numbers setObject:@WK6_VERSION forKey:@"version"];
    [numbers setObject:System("hw.machine") forKey:@"model"];
    NSString *ios = [Plist(@"/System/Library/CoreServices/SystemVersion.plist") objectForKey:@"ProductVersion"];
    [numbers setObject:ios ? ios : @"?" forKey:@"ios"];
    [numbers setObject:[NSNumber numberWithInt:statfs("/private/var", &disk) ? -1 : (int)((unsigned long long)disk.f_bavail * disk.f_bsize >> 20)] forKey:@"freeMB"];
    [numbers setObject:engine forKey:@"engine"];
    [numbers setObject:[NSNumber numberWithUnsignedInteger:[Files(CRASHES, @"MobileSafari_", 7) count]] forKey:@"crashes"];
    [numbers setObject:[NSNumber numberWithUnsignedInteger:[Ended(7) count]] forKey:@"memory"];
    NSString *number = Number();
    if (number)
        [numbers setObject:number forKey:@"id"];
    return numbers;
}

static NSString *Replace(NSString *text, NSString *pattern, NSString *with) {
    NSRegularExpression *expression = [NSRegularExpression regularExpressionWithPattern:pattern options:NSRegularExpressionCaseInsensitive error:NULL];
    return [expression stringByReplacingMatchesInString:text options:0 range:NSMakeRange(0, [text length]) withTemplate:with];
}

// the reports of ios carry a key that is the same for ever on one iphone, that would undo the number by chance. addresses do not belong in here either
static NSString *Limited(NSString *text, NSUInteger limit) {
    if ([text length] <= limit)
        return text;
    unichar last = [text characterAtIndex:limit - 1];
    if (last >= 0xd800 && last <= 0xdbff)
        --limit;
    return [text substringToIndex:limit];
}

static NSString *Clean(NSString *text) {
    if (![text isKindOfClass:[NSString class]])
        return @"";
    text = Replace(text, @"(CrashReporter Key|Incident Identifier):[^\r\n]*(\r\n|[\r\n]|$)", @"");
    text = Replace(text, @"[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}", @"<id>");
    text = Replace(text, @"\\b(https?|ftp|file)://[^\\s\"'<>]+", @"<address>");
    text = Replace(text, @"[A-Z0-9._%+-]+@[A-Z0-9-]+\\.[A-Z0-9.-]+", @"<mail>");
    return Limited(text, 60000);
}

static NSArray *Packages(void) {
    NSString *status = [NSString stringWithContentsOfFile:@"/private/var/lib/dpkg/status" encoding:NSUTF8StringEncoding error:NULL];
    NSMutableArray *found = [NSMutableArray array];
    for (NSString *entry in [status componentsSeparatedByString:@"\n\n"]) {
        NSString *name = nil, *version = nil;
        BOOL installed = NO;
        for (NSString *line in [entry componentsSeparatedByString:@"\n"]) {
            if ([line hasPrefix:@"Package: "])
                name = [line substringFromIndex:9];
            else if ([line hasPrefix:@"Version: "])
                version = [line substringFromIndex:9];
            else if ([line hasPrefix:@"Status: "])
                installed = [line hasSuffix:@" installed"];
        }
        if (installed && [name length] && ![name hasPrefix:@"gsc."] && ![name hasPrefix:@"cy+"])
            [found addObject:[NSString stringWithFormat:@"%@ %@", name, version ? version : @"?"]];
    }
    return found;
}

static NSData *Pack(NSData *data) {
    z_stream stream;
    memset(&stream, 0, sizeof stream);
    if (deflateInit2(&stream, 9, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return nil;
    NSMutableData *packed = [NSMutableData dataWithLength:deflateBound(&stream, [data length])];
    stream.next_in = (Bytef *)[data bytes];
    stream.avail_in = (uInt)[data length];
    stream.next_out = [packed mutableBytes];
    stream.avail_out = (uInt)[packed length];
    BOOL whole = deflate(&stream, Z_FINISH) == Z_STREAM_END;
    [packed setLength:stream.total_out];
    deflateEnd(&stream);
    return whole ? packed : nil;
}

static size_t Collect(char *bytes, size_t size, size_t count, void *into) {
    NSMutableData *answer = into;
    if (!size || [answer length] > 65536 || count > (65536 - [answer length]) / size)
        return 0;
    [answer appendBytes:bytes length:size * count];
    return size * count;
}

// the status of the answer, 0 when there was none
static long Send(NSDictionary *what, NSDictionary **answer) {
    NSData *json = [NSJSONSerialization dataWithJSONObject:what options:0 error:NULL], *body = json ? Pack(json) : nil;
    CURL *curl = body ? curl_easy_init() : NULL;
    if (!curl)
        return 0;
    NSMutableData *got = [NSMutableData data];
    struct curl_slist *headers = curl_slist_append(NULL, "Content-Type: application/gzip");
    if (!headers) {
        curl_easy_cleanup(curl);
        return 0;
    }
    char proxy[300];
    NSDictionary *system = [(id)CFNetworkCopySystemProxySettings() autorelease];
    if ([[system objectForKey:@"HTTPEnable"] intValue] && [[system objectForKey:@"HTTPProxy"] length]) {
        snprintf(proxy, sizeof proxy, "http://%s:%d", [[system objectForKey:@"HTTPProxy"] UTF8String], [[system objectForKey:@"HTTPPort"] intValue]);
        curl_easy_setopt(curl, CURLOPT_PROXY, proxy);
    }
    curl_easy_setopt(curl, CURLOPT_URL, REPORT_URL);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "WebKit6-Report/1");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)[body length]);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, [body bytes]);
    curl_easy_setopt(curl, CURLOPT_CAINFO, "/private/var/lib/webkit6/ca-bundle.crt");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, got);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    long status = 0;
    CURLcode code = curl_easy_perform(curl);
    if (code == CURLE_OK)
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    else
        fprintf(stderr, "webkit6-report: %s\n", curl_easy_strerror(code));
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    id parsed = [got length] ? [NSJSONSerialization JSONObjectWithData:got options:0 error:NULL] : nil;
    if (answer)
        *answer = [parsed isKindOfClass:[NSDictionary class]] ? parsed : nil;
    return status;
}

static int Diagnostics(void) {
    NSString *prefs = [PREFS stringByAppendingString:@".plist"];
    NSDictionary *settings = [NSDictionary dictionaryWithContentsOfFile:prefs];
    struct stat info;
    // there and not readable: it may say no
    if (!settings && (!stat([prefs fileSystemRepresentation], &info) || errno != ENOENT))
        return 1;
    id share = [settings objectForKey:@"ShareDiagnostics"];
    if (share && ![share isKindOfClass:[NSNumber class]])
        return 1;
    if (share && ![share boolValue])
        return 0;
    NSString *path = [PREFS stringByAppendingString:@".sent.plist"];
    NSTimeInterval since = [[NSDate date] timeIntervalSince1970] - [[Plist(path) objectForKey:@"sent"] doubleValue];
    if (since >= 0 && since < 20 * 3600)
        return 0;
    NSMutableDictionary *numbers = Numbers();
    [numbers setObject:@"diagnostics" forKey:@"kind"];
    if (![numbers objectForKey:@"id"] || Send(numbers, NULL) != 200)
        return 1;
    return ![[NSDictionary dictionaryWithObject:[NSNumber numberWithDouble:[[NSDate date] timeIntervalSince1970]] forKey:@"sent"] writeToFile:path atomically:YES];
}

static int Report(NSString *file) {
    NSString *note = nil;
    if ([file isEqualToString:@"-"]) {
        // 2000 utf-16 units and room for a character crossing the byte limit
        unsigned char bytes[8004];
        size_t count = fread(bytes, 1, sizeof bytes, stdin);
        if (!ferror(stdin)) {
            if (count == sizeof bytes) {
                --count;
                while (count && (bytes[count] & 0xc0) == 0x80)
                    --count;
            }
            note = [[[NSString alloc] initWithBytes:bytes length:count encoding:NSUTF8StringEncoding] autorelease];
        }
    } else if (file)
        note = [NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:NULL];
    if (!note) {
        printf("error note\n");
        return 1;
    }
    NSMutableDictionary *report = Numbers();
    NSMutableArray *crashes = [NSMutableArray array];
    for (NSString *path in Files(CRASHES, @"MobileSafari_", 30)) {
        if ([crashes count] == 3)
            break;
        NSString *text = Text(path);
        if ([text length])
            [crashes addObject:Clean(text)];
    }
    NSDictionary *settings = Plist([PREFS stringByAppendingString:@".plist"]);
    int apps = 0;
    for (NSString *key in settings)
        apps += [key hasPrefix:@"App-"] && ![key hasPrefix:@"App-com.apple."] && [[settings objectForKey:key] boolValue];
    NSString *fault = [Plist([PREFS stringByAppendingString:@".guard.plist"]) objectForKey:@"fault"];
    [report setObject:@"report" forKey:@"kind"];
    [report setObject:Limited(note, 2000) forKey:@"note"];
    [report setObject:[NSString stringWithFormat:@"all apps %d, single apps %d, large scripts %d, diagnostics %d", [[settings objectForKey:@"AllApps"] boolValue], apps,
                       [[settings objectForKey:@"W6LargeScripts"] boolValue], ![settings objectForKey:@"ShareDiagnostics"] || [[settings objectForKey:@"ShareDiagnostics"] boolValue]] forKey:@"settings"];
    [report setObject:Clean(fault ? fault : @"") forKey:@"fault"];
    [report setObject:Packages() forKey:@"packages"];
    [report setObject:crashes forKey:@"crashReports"];
    [report setObject:Ended(30) forKey:@"memoryReports"];
    NSDictionary *answer = nil;
    long status = Send(report, &answer);
    NSString *number = [answer objectForKey:@"id"];
    if (status == 200 && [number isKindOfClass:[NSString class]] && [number hasPrefix:@"WK6-"] &&
        [number length] > 4 && [number length] <= 128 &&
        [number rangeOfCharacterFromSet:[NSCharacterSet controlCharacterSet]].location == NSNotFound) {
        printf("%s\n", [number UTF8String]);
        return 0;
    }
    printf("error %ld\n", status);
    return 1;
}

int main(int count, char **words) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int result = 2;
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        [pool drain];
        return 1;
    }
    if (count == 2 && !strcmp(words[1], "show")) {
        NSData *json = [NSJSONSerialization dataWithJSONObject:Numbers() options:0 error:NULL];
        result = ![json length] || fwrite([json bytes], 1, [json length], stdout) != [json length];
    } else if (count == 2 && !strcmp(words[1], "diagnostics"))
        result = Diagnostics();
    else if (count == 3 && !strcmp(words[1], "report"))
        result = Report([NSString stringWithUTF8String:words[2]]);
    if (fflush(stdout))
        result = 1;
    curl_global_cleanup();
    [pool drain];
    return result;
}
