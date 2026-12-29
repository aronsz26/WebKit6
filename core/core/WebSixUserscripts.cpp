#include "config.h"
#include "WebSixUserscripts.h"
#include "websix_core.h"
#include "websix_userscript.h"
#include "DOMWrapperWorld.h"
#include "CommonVM.h"
#include "Document.h"
#include "JSDOMGlobalObject.h"
#include "LocalFrame.h"
#include "LocalFrameInlines.h"
#include "ScriptController.h"
#include <JavaScriptCore/APICast.h>
#include <JavaScriptCore/JavaScript.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace WebCore;

namespace {

struct Loaded {
    std::string id;
    std::unique_ptr<websix_userscript> meta;
};

std::mutex library_lock;
std::string library_directory;
std::vector<std::shared_ptr<Loaded>> library;
bool library_loaded = false;
std::deque<std::string> offers;
constexpr size_t offers_limit = 4;

std::string directory_copy()
{
    std::lock_guard<std::mutex> guard(library_lock);
    return library_directory;
}

// the scripts that are turned on, read once after the directory or its marks changed
void load_if_needed_locked()
{
    if (library_loaded)
        return;
    library_loaded = true;
    library.clear();
    if (library_directory.empty())
        return;
    std::vector<websix_userscript_item> items(WEBSIX_USERSCRIPTS_MAX);
    int count = websix_userscripts_list(library_directory.c_str(), items.data(), WEBSIX_USERSCRIPTS_MAX);
    if (count < 0) {
        std::fprintf(stderr, "webkit6: the user scripts in %s cannot be listed\n", library_directory.c_str());
        return;
    }
    for (int i = 0; i < count; ++i) {
        if (!items[i].enabled)
            continue;
        size_t length = 0;
        char* source = websix_userscripts_read(library_directory.c_str(), items[i].id, &length);
        if (!source)
            continue;
        auto loaded = std::make_shared<Loaded>();
        loaded->id = items[i].id;
        loaded->meta = std::make_unique<websix_userscript>();
        websix_userscript_status status = websix_userscript_parse(source, length, loaded->meta.get());
        if (status == WEBSIX_USERSCRIPT_OK) {
            // the source is read again when a page asks for the script, only the rules stay here
            library.push_back(loaded);
        }
        std::free(source);
    }
}

// the text of a JavaScript string literal (also valid JSON): quotes, backslashes and control characters escaped, and U+2028 and U+2029, which
// end a line in a script
void quote(std::string& out, const char* text)
{
    out.push_back('"');
    for (const unsigned char* c = reinterpret_cast<const unsigned char*>(text); *c; ++c) {
        switch (*c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (*c < 0x20) {
                char escape[8];
                std::snprintf(escape, sizeof escape, "\\u%04x", *c);
                out += escape;
            } else if (c[0] == 0xE2 && c[1] == 0x80 && (c[2] == 0xA8 || c[2] == 0xA9)) {
                out += c[2] == 0xA8 ? "\\u2028" : "\\u2029";
                c += 2;
            } else {
                out.push_back(static_cast<char>(*c));
            }
        }
    }
    out.push_back('"');
}

DOMWrapperWorld& user_world()
{
    // one world for every page of the process, it is made on the core thread and never freed
    static DOMWrapperWorld& world = DOMWrapperWorld::create(commonVM(), DOMWrapperWorld::Type::User, "websix-userscripts"_s).leakRef();
    return world;
}

// the functions behind GM_getValue and the others, in the world of the scripts only: the page cannot reach them
bool to_utf8(JSContextRef context, JSValueRef value, std::string& out)
{
    JSStringRef string = JSValueToStringCopy(context, value, nullptr);
    if (!string)
        return false;
    size_t capacity = JSStringGetMaximumUTF8CStringSize(string);
    std::vector<char> buffer(capacity);
    size_t written = JSStringGetUTF8CString(string, buffer.data(), capacity);
    JSStringRelease(string);
    out.assign(buffer.data(), written ? written - 1 : 0);
    return true;
}

JSValueRef make_string(JSContextRef context, const char* text, size_t length)
{
    std::string copy(text, length);
    JSStringRef string = JSStringCreateWithUTF8CString(copy.c_str());
    JSValueRef value = JSValueMakeString(context, string);
    JSStringRelease(string);
    return value;
}

JSValueRef native_get(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    std::string id, key;
    if (count < 2 || !to_utf8(context, arguments[0], id) || !to_utf8(context, arguments[1], key))
        return JSValueMakeNull(context);
    std::string directory = directory_copy();
    std::vector<char> buffer(WEBSIX_USERSCRIPT_VALUE_MAX + 1);
    size_t length = 0;
    if (websix_userscripts_value_get(directory.c_str(), id.c_str(), key.c_str(), buffer.data(), buffer.size(), &length) != WEBSIX_USERSCRIPT_OK)
        return JSValueMakeNull(context);
    return make_string(context, buffer.data(), length);
}

JSValueRef native_set(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    std::string id, key, value;
    if (count < 3 || !to_utf8(context, arguments[0], id) || !to_utf8(context, arguments[1], key) || !to_utf8(context, arguments[2], value))
        return JSValueMakeBoolean(context, false);
    // the list of keys is returned one to a line
    if (key.find('\n') != std::string::npos)
        return JSValueMakeBoolean(context, false);
    std::string directory = directory_copy();
    return JSValueMakeBoolean(context, websix_userscripts_value_set(directory.c_str(), id.c_str(), key.c_str(), value.data(), value.size()) == WEBSIX_USERSCRIPT_OK);
}

JSValueRef native_delete(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    std::string id, key;
    if (count < 2 || !to_utf8(context, arguments[0], id) || !to_utf8(context, arguments[1], key))
        return JSValueMakeBoolean(context, false);
    std::string directory = directory_copy();
    return JSValueMakeBoolean(context, websix_userscripts_value_delete(directory.c_str(), id.c_str(), key.c_str()) == WEBSIX_USERSCRIPT_OK);
}

// the keys as the text of a JSON array, null when they do not fit
JSValueRef native_keys(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    std::string id;
    if (count < 1 || !to_utf8(context, arguments[0], id))
        return JSValueMakeNull(context);
    std::string directory = directory_copy();
    std::vector<char> buffer(128 * 1024);
    websix_userscript_status status = WEBSIX_USERSCRIPT_OK;
    int keys = websix_userscripts_value_keys(directory.c_str(), id.c_str(), buffer.data(), buffer.size(), &status);
    if (keys < 0)
        return JSValueMakeNull(context);
    std::string json = "[";
    const char* cursor = buffer.data();
    for (int i = 0; i < keys; ++i) {
        const char* end = std::strchr(cursor, '\n');
        if (!end)
            break;
        std::string key(cursor, static_cast<size_t>(end - cursor));
        if (i)
            json.push_back(',');
        quote(json, key.c_str());
        cursor = end + 1;
    }
    json.push_back(']');
    return make_string(context, json.data(), json.size());
}

void set_function(JSContextRef context, JSObjectRef object, const char* name, JSObjectCallAsFunctionCallback callback)
{
    JSStringRef string = JSStringCreateWithUTF8CString(name);
    JSObjectRef function = JSObjectMakeFunctionWithCallback(context, string, callback);
    JSObjectSetProperty(context, object, string, function, kJSPropertyAttributeDontEnum | kJSPropertyAttributeReadOnly, nullptr);
    JSStringRelease(string);
}

void install_natives(JSGlobalContextRef context)
{
    JSObjectRef global = JSContextGetGlobalObject(context);
    JSObjectRef natives = JSObjectMake(context, nullptr, nullptr);
    set_function(context, natives, "get", native_get);
    set_function(context, natives, "set", native_set);
    set_function(context, natives, "del", native_delete);
    set_function(context, natives, "keys", native_keys);
    JSStringRef name = JSStringCreateWithUTF8CString("__yzNative");
    JSObjectSetProperty(context, global, name, natives, kJSPropertyAttributeDontEnum | kJSPropertyAttributeReadOnly, nullptr);
    JSStringRelease(name);
}

// GM_* of the scripts that asked for grants, made once for each world. a value is stored as JSON text. GM_xmlhttpRequest is an XMLHttpRequest of
// the page's origin, so an address of another origin fails with onerror, there is no request that skips the same origin policy
const char gm_library[] = R"JS(
(function () {
    var N = window.__yzNative;
    window.__yzMake = function (id, info) {
        function getValue(key, fallback) {
            var raw = N.get(id, String(key));
            if (raw === null)
                return fallback;
            try { return JSON.parse(raw); } catch (e) { return fallback; }
        }
        function setValue(key, value) {
            var raw = JSON.stringify(value);
            if (raw === undefined)
                raw = 'null';
            if (!N.set(id, String(key), raw))
                throw new Error('GM_setValue: the value was not stored (a key with a line break, or a value or a library over its limit)');
        }
        function deleteValue(key) { N.del(id, String(key)); }
        function listValues() {
            var raw = N.keys(id);
            if (raw === null)
                throw new Error('GM_listValues: the keys do not fit');
            return JSON.parse(raw);
        }
        function addStyle(css) {
            var style = document.createElement('style');
            style.textContent = String(css);
            (document.head || document.documentElement).appendChild(style);
            return style;
        }
        function log() { console.log.apply(console, arguments); }
        function request(details) {
            details = details || {};
            var req = new XMLHttpRequest();
            req.open(String(details.method || 'GET').toUpperCase(), String(details.url), true, details.user, details.password);
            if (details.timeout)
                req.timeout = details.timeout;
            if (details.responseType) {
                try { req.responseType = details.responseType; } catch (e) { }
            }
            if (details.overrideMimeType)
                req.overrideMimeType(details.overrideMimeType);
            if (details.withCredentials)
                req.withCredentials = true;
            var headers = details.headers || {};
            for (var name in headers) {
                if (Object.prototype.hasOwnProperty.call(headers, name)) {
                    try { req.setRequestHeader(name, headers[name]); } catch (e) { }
                }
            }
            function answer() {
                var textual = req.responseType === '' || req.responseType === 'text';
                return {
                    readyState: req.readyState, status: req.status, statusText: req.statusText,
                    responseHeaders: req.getAllResponseHeaders(), response: req.response,
                    responseText: textual ? req.responseText : undefined, responseXML: textual ? req.responseXML : undefined,
                    finalUrl: req.responseURL || details.url, context: details.context
                };
            }
            function call(name, extra) {
                var handler = details[name];
                if (typeof handler !== 'function')
                    return;
                var result = answer();
                if (extra)
                    for (var key in extra)
                        result[key] = extra[key];
                try { handler.call(details, result); } catch (e) { console.error(e && e.stack ? e.stack : e); }
            }
            req.onreadystatechange = function () { call('onreadystatechange'); };
            req.onload = function () { call('onload'); };
            req.onerror = function () { call('onerror', { error: 'the request failed, or the address is of another origin than the page' }); };
            req.ontimeout = function () { call('ontimeout'); };
            req.onabort = function () { call('onabort'); };
            req.onprogress = function (event) { call('onprogress', { lengthComputable: event.lengthComputable, loaded: event.loaded, total: event.total }); };
            req.send(details.data === undefined ? null : details.data);
            return { abort: function () { req.abort(); } };
        }
        function promised(f) {
            return function () {
                var args = arguments;
                return new Promise(function (resolve, reject) {
                    try { resolve(f.apply(null, args)); } catch (e) { reject(e); }
                });
            };
        }
        return {
            info: info, getValue: getValue, setValue: setValue, deleteValue: deleteValue, listValues: listValues,
            addStyle: addStyle, log: log, xmlhttpRequest: request,
            GM: {
                info: info, getValue: promised(getValue), setValue: promised(setValue), deleteValue: promised(deleteValue),
                listValues: promised(listValues), addStyle: promised(addStyle), log: log,
                xmlHttpRequest: request
            }
        };
    };
})();
)JS";

std::string schedule(int run_at)
{
    if (run_at == WEBSIX_USERSCRIPT_RUN_START)
        return "run();";
    if (run_at == WEBSIX_USERSCRIPT_RUN_END)
        return "if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', run, false); else run();";
    return "var later = function () { setTimeout(run, 0); }; if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', later, false); else later();";
}

std::string info_json(const websix_userscript& meta)
{
    std::string json = "{script:{name:";
    quote(json, meta.name);
    json += ",namespace:";
    quote(json, meta.name_space);
    json += ",version:";
    quote(json, meta.version);
    json += ",description:";
    quote(json, meta.description);
    json += ",grant:[";
    for (int i = 0; i < meta.grant_count; ++i) {
        if (i)
            json.push_back(',');
        quote(json, meta.grants[i]);
    }
    json += "],'run-at':";
    quote(json, meta.run_at == WEBSIX_USERSCRIPT_RUN_START ? "document-start" : meta.run_at == WEBSIX_USERSCRIPT_RUN_END ? "document-end" : "document-idle");
    json += "},scriptHandler:\"WebKit6\",version:\"1\",injectInto:\"content\"}";
    return json;
}

// one script as a function that is run when its time comes. an error of the script goes to the console of the page and does not stop the page
std::string chunk(const Loaded& script, const std::string& source)
{
    const websix_userscript& meta = *script.meta;
    std::string name;
    quote(name, meta.name);
    std::string out = "(function () {\nvar run = function () {\ntry {\n";
    if (meta.grant_none) {
        out += "(function (unsafeWindow) {\n";
        out += source;
        out += "\n}).call(window, window);\n";
    } else {
        std::string id;
        quote(id, script.id.c_str());
        out += "var g = window.__yzMake(" + id + ", " + info_json(meta) + ");\n";
        out += "(function (GM_info, GM_getValue, GM_setValue, GM_deleteValue, GM_listValues, GM_addStyle, GM_log, GM_xmlhttpRequest, GM, unsafeWindow) {\n";
        out += source;
        out += "\n}).call(window, g.info, g.getValue, g.setValue, g.deleteValue, g.listValues, g.addStyle, g.log, g.xmlhttpRequest, g.GM, window);\n";
    }
    out += "} catch (e) { try { console.error('[userscript ' + " + name + " + '] ' + (e && e.stack ? e.stack : e)); } catch (ignored) { } }\n};\n";
    out += schedule(meta.run_at);
    out += "\n})();\n";
    return out;
}

}

namespace WebSixUserscripts {

void inject(LocalFrame& frame)
{
    if (!frame.isMainFrame())
        return;
    RefPtr document = frame.document();
    if (!document)
        return;
    String url = document->url().string();
    if (!url.startsWithIgnoringASCIICase("http://"_s) && !url.startsWithIgnoringASCIICase("https://"_s))
        return;
    CString address = url.utf8();
    std::vector<std::shared_ptr<Loaded>> matching;
    std::string directory;
    {
        std::lock_guard<std::mutex> guard(library_lock);
        load_if_needed_locked();
        directory = library_directory;
        for (auto& script : library) {
            if (websix_userscript_matches(script->meta.get(), address.data()))
                matching.push_back(script);
        }
    }
    if (matching.empty())
        return;
    std::string page_code, user_code;
    for (auto& script : matching) {
        size_t length = 0;
        char* source = websix_userscripts_read(directory.c_str(), script->id.c_str(), &length);
        if (!source) {
            std::fprintf(stderr, "webkit6: the user script %s cannot be read\n", script->id.c_str());
            continue;
        }
        std::string text(source, length);
        std::free(source);
        (script->meta->grant_none ? page_code : user_code) += chunk(*script, text);
    }
    if (!page_code.empty())
        frame.script().executeScriptIgnoringException(String::fromUTF8(std::span<const char> { page_code.data(), page_code.size() }), JSC::SourceTaintedOrigin::Untainted);
    if (user_code.empty())
        return;
    auto& world = user_world();
    // the world has no window until a script runs in it
    frame.script().executeUserAgentScriptInWorldIgnoringException(world, "0"_s, false);
    auto* global = frame.script().globalObject(world);
    if (!global) {
        std::fprintf(stderr, "webkit6: the world of the user scripts has no window\n");
        return;
    }
    install_natives(::toGlobalRef(static_cast<JSC::JSGlobalObject*>(global)));
    String prelude = String::fromUTF8(gm_library);
    frame.script().executeUserAgentScriptInWorldIgnoringException(world, prelude, false);
    frame.script().executeUserAgentScriptInWorldIgnoringException(world, String::fromUTF8(std::span<const char> { user_code.data(), user_code.size() }), false);
}

bool offer(const URL& url)
{
    if (!url.protocolIsInHTTPFamily() || !url.path().endsWithIgnoringASCIICase(".user.js"_s))
        return false;
    std::string text = url.string().utf8().data();
    std::lock_guard<std::mutex> guard(library_lock);
    for (auto& queued : offers) {
        if (queued == text)
            return true;
    }
    if (offers.size() >= offers_limit)
        offers.pop_front();
    offers.push_back(text);
    return true;
}

}

extern "C" void websix_userscripts_set_directory(const char* directory)
{
    std::lock_guard<std::mutex> guard(library_lock);
    library_directory = directory ? directory : "";
    library_loaded = false;
}

extern "C" void websix_userscripts_reload(void)
{
    std::lock_guard<std::mutex> guard(library_lock);
    library_loaded = false;
}

extern "C" int websix_userscripts_take_offer(char* url, size_t capacity)
{
    if (!url || !capacity)
        return 0;
    url[0] = '\0';
    std::lock_guard<std::mutex> guard(library_lock);
    while (!offers.empty()) {
        std::string next = offers.front();
        offers.pop_front();
        if (next.size() < capacity) {
            std::memcpy(url, next.c_str(), next.size() + 1);
            return 1;
        }
    }
    return 0;
}
