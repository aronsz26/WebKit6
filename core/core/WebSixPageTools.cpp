#include "config.h"
#include "websix_core.h"
#include "websix_pagesave.h"
#include "WebSixCoreInternal.h"
#include "WebSixCoreThread.h"
#include "CachedResource.h"
#include "CachedResourceLoader.h"
#include "CommonVM.h"
#include "DOMWrapperWorld.h"
#include "Document.h"
#include "DocumentInlines.h"
#include "DocumentResourceLoader.h"
#include "JSDOMGlobalObject.h"
#include "LocalFrame.h"
#include "LocalFrameInlines.h"
#include "ScriptController.h"
#include <JavaScriptCore/APICast.h>
#include <JavaScriptCore/JSCJSValueInlines.h>
#include <JavaScriptCore/JSString.h>
#include <JavaScriptCore/JavaScript.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace WebCore;

// the libraries of reader mode and of saving a page (core/core/websix_*.js), made into string literals by CMake
static const char readability_library[] =
#include "websix_readability_script.inc"
;
static const char reader_script[] =
#include "websix_reader_script.inc"
;
static const char snapshot_script[] =
#include "websix_snapshot_script.inc"
;

namespace {

// the largest resource put into a saved page, a bigger one keeps its address on the net
constexpr size_t resource_limit = 6 * 1024 * 1024;

// the frame the script that runs now belongs to, set by run() on the core thread around the call
LocalFrame* running_frame = nullptr;

DOMWrapperWorld& tools_world()
{
    // one world for every page of the process, made on the core thread and never freed
    static DOMWrapperWorld& world = DOMWrapperWorld::create(commonVM(), DOMWrapperWorld::Type::User, "websix-page-tools"_s).leakRef();
    return world;
}

// a resource the page loaded and the memory cache still holds, with an answer in the 200s
CachedResource* find_resource(JSContextRef context, JSValueRef value)
{
    if (!running_frame || !running_frame->document())
        return nullptr;
    JSStringRef string = JSValueToStringCopy(context, value, nullptr);
    if (!string)
        return nullptr;
    size_t capacity = JSStringGetMaximumUTF8CStringSize(string);
    std::vector<char> buffer(capacity);
    JSStringGetUTF8CString(string, buffer.data(), capacity);
    JSStringRelease(string);
    URL url({ }, String::fromUTF8(buffer.data()));
    if (!url.isValid() || !url.protocolIsInHTTPFamily())
        return nullptr;
    auto* resource = running_frame->document()->cachedResourceLoader().cachedResource(url);
    if (!resource || resource->errorOccurred() || !resource->resourceBuffer())
        return nullptr;
    int status = resource->response().httpStatusCode();
    if (status && (status < 200 || status >= 300))
        return nullptr;
    return resource;
}

// the type goes into a data: address, so only the characters of a media type pass
std::string safe_type(const String& type)
{
    std::string text = type.utf8().data();
    for (char c : text) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '+' || c == '.' || c == '-';
        if (!ok)
            return "application/octet-stream";
    }
    return text.empty() ? "application/octet-stream" : text;
}

JSValueRef string_value(JSContextRef context, const std::string& text)
{
    JSStringRef string = JSStringCreateWithUTF8CString(text.c_str());
    JSValueRef value = JSValueMakeString(context, string);
    JSStringRelease(string);
    return value;
}

// tools.cached(url): "data:<type>;base64,..." of what the page loaded from the address, null when the cache has no copy or it is over the limit
JSValueRef native_cached(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    if (count < 1)
        return JSValueMakeNull(context);
    auto* resource = find_resource(context, arguments[0]);
    if (!resource)
        return JSValueMakeNull(context);
    auto buffer = resource->resourceBuffer()->makeContiguous();
    auto bytes = buffer->span();
    if (bytes.empty() || bytes.size() > resource_limit)
        return JSValueMakeNull(context);
    std::string type = safe_type(resource->response().mimeType());
    std::string text = "data:" + type + ";base64,";
    size_t prefix = text.size();
    text.resize(prefix + 4 * ((bytes.size() + 2) / 3) + 1);
    size_t written = websix_base64_encode(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), &text[prefix], text.size() - prefix);
    if (!written)
        return JSValueMakeNull(context);
    text.resize(prefix + written);
    return string_value(context, text);
}

// tools.cachedText(url): the text of a style sheet the page loaded, as UTF-8 or else as Latin-1, null when the cache has no copy
JSValueRef native_cached_text(JSContextRef context, JSObjectRef, JSObjectRef, size_t count, const JSValueRef arguments[], JSValueRef*)
{
    if (count < 1)
        return JSValueMakeNull(context);
    auto* resource = find_resource(context, arguments[0]);
    if (!resource)
        return JSValueMakeNull(context);
    auto buffer = resource->resourceBuffer()->makeContiguous();
    auto bytes = buffer->span();
    if (bytes.empty() || bytes.size() > resource_limit)
        return JSValueMakeNull(context);
    // a byte order mark is not part of the text
    if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
        bytes = bytes.subspan(3);
    String text = String::fromUTF8(std::span<const char> { reinterpret_cast<const char*>(bytes.data()), bytes.size() });
    if (!text.isNull())
        return string_value(context, text.utf8().data());
    // not UTF-8: each byte is a character of Latin-1, written out as UTF-8
    std::string converted;
    converted.reserve(bytes.size() + bytes.size() / 8);
    for (uint8_t byte : bytes) {
        if (byte < 0x80) {
            converted.push_back(static_cast<char>(byte));
        } else {
            converted.push_back(static_cast<char>(0xC0 | (byte >> 6)));
            converted.push_back(static_cast<char>(0x80 | (byte & 0x3F)));
        }
    }
    return string_value(context, converted);
}

void install_natives(JSGlobalContextRef context)
{
    JSObjectRef global = JSContextGetGlobalObject(context);
    JSObjectRef tools = JSObjectMake(context, nullptr, nullptr);
    struct Entry {
        const char* name;
        JSObjectCallAsFunctionCallback callback;
    };
    for (const Entry& entry : { Entry { "cached", native_cached }, Entry { "cachedText", native_cached_text } }) {
        JSStringRef name = JSStringCreateWithUTF8CString(entry.name);
        JSObjectSetProperty(context, tools, name, JSObjectMakeFunctionWithCallback(context, name, entry.callback), kJSPropertyAttributeDontEnum | kJSPropertyAttributeReadOnly, nullptr);
        JSStringRelease(name);
    }
    JSStringRef name = JSStringCreateWithUTF8CString("__yzTools");
    JSObjectSetProperty(context, global, name, tools, kJSPropertyAttributeDontEnum | kJSPropertyAttributeReadOnly, nullptr);
    JSStringRelease(name);
}

// runs a script in the world of the tools in the top frame and takes its value as UTF-8 text. false when the page is gone or the value is no string
bool run(websix_core* core, const std::string& script, std::string& result)
{
    bool ok = false;
    String source = String::fromUTF8(std::span<const char> { script.data(), script.size() });
    WebSixCoreThread::call([&] {
        // the interface may ask for a core that went away while the request waited its turn
        if (!websix_core_is_live(core))
            return;
        RefPtr frame = core->page ? core->page->localMainFrame() : nullptr;
        if (!frame || !frame->document())
            return;
        auto& world = tools_world();
        // the world has no window until a script runs in it
        frame->script().executeUserAgentScriptInWorldIgnoringException(world, "0"_s, false);
        auto* global = frame->script().globalObject(world);
        if (!global)
            return;
        install_natives(::toGlobalRef(static_cast<JSC::JSGlobalObject*>(global)));
        running_frame = frame.get();
        JSC::JSValue value = frame->script().executeUserAgentScriptInWorldIgnoringException(world, source, false);
        running_frame = nullptr;
        if (!value || !value.isString())
            return;
        JSC::JSLockHolder lock(commonVM());
        auto text = value.toWTFString(global).utf8();
        result.assign(text.data(), text.length());
        ok = true;
    });
    return ok;
}

char* copy_out(const std::string& text)
{
    char* copy = static_cast<char*>(std::malloc(text.size() + 1));
    if (!copy)
        return nullptr;
    std::memcpy(copy, text.c_str(), text.size() + 1);
    return copy;
}

// the parameters are put into a script, so only the characters of a short JSON object of words and numbers pass
bool valid_params(const char* params)
{
    size_t length = std::strlen(params);
    if (length < 2 || length > 512 || params[0] != '{' || params[length - 1] != '}')
        return false;
    for (size_t i = 0; i < length; ++i) {
        char c = params[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '"' || c == ':' || c == ',' || c == '{' || c == '}'
            || c == '#' || c == '.' || c == '-' || c == '_';
        if (!ok)
            return false;
    }
    return true;
}

}

extern "C" char* websix_core_reader_page(websix_core* core, const char* params)
{
    if (!core || !params || !valid_params(params))
        return nullptr;
    std::string script = std::string("var __yzParams = ") + params + ";\n" + readability_library + "\n" + reader_script;
    std::string html;
    if (!run(core, script, html) || html.empty())
        return nullptr;
    return copy_out(html);
}

extern "C" char* websix_core_page_snapshot(websix_core* core, size_t budget_bytes)
{
    if (!core)
        return nullptr;
    // the budget is the size of what is put inside, the text of the page comes on top
    char params[64];
    std::snprintf(params, sizeof params, "{\"budget\":%zu}", budget_bytes > (96u << 20) ? static_cast<size_t>(96u << 20) : budget_bytes);
    std::string script = std::string("var __yzParams = ") + params + ";\n" + snapshot_script;
    std::string html;
    if (!run(core, script, html) || html.empty())
        return nullptr;
    return copy_out(html);
}
