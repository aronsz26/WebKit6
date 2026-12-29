#include "config.h"
#include "WebSixGamepad.h"
#include "WebSixCoreInternal.h"
#include "Document.h"
#include "DocumentInlines.h"
#include "DocumentPage.h"
#include "JSDOMWindowBase.h"
#include "LocalFrame.h"
#include "LocalFrameInlines.h"
#include "ScriptController.h"
#include <JavaScriptCore/APICast.h>
#include <JavaScriptCore/JavaScript.h>
#include <cstdio>

using namespace WebCore;

static int (*read_gamepad)(const websix_core*, websix_gamepad*);

extern "C" void websix_set_gamepad_reader(int (*reader)(const websix_core*, websix_gamepad*))
{
    read_gamepad = reader;
}

static JSValueRef sample_gamepad(JSContextRef context, JSObjectRef, JSObjectRef, size_t, const JSValueRef[], JSValueRef*)
{
    auto* window = dynamicDowncast<JSDOMWindowBase>(::toJS(context));
    auto* document = window ? window->scriptExecutionContext() : nullptr;
    if (!document || !document->isFullyActive() || !document->hasFocus() || !document->url().protocolIs("https"_s))
        return JSValueMakeNull(context);
    auto* core = websix_core_for_page(document->page());
    websix_gamepad pad { };
    if (!core || core->suspended || !read_gamepad(core, &pad))
        return JSValueMakeNull(context);
    JSValueRef values[21];
    size_t index = 0;
    for (float axis : pad.axes)
        values[index++] = JSValueMakeNumber(context, axis);
    for (float button : pad.buttons)
        values[index++] = JSValueMakeNumber(context, button);
    return JSObjectMakeArray(context, index, values, nullptr);
}

void websix_install_gamepad(LocalFrame& frame, DOMWrapperWorld& world)
{
    if (!read_gamepad || !frame.isMainFrame() || !frame.document() || !frame.document()->url().protocolIs("https"_s))
        return;
    auto* global = frame.script().globalObject(world);
    if (!global)
        return;
    JSContextRef context = ::toRef(static_cast<JSC::JSGlobalObject*>(global));
    static const char script[] =
#include "websix_gamepad_script.inc"
    ;
    JSStringRef source = JSStringCreateWithUTF8CString(script);
    JSValueRef installer = JSEvaluateScript(context, source, nullptr, nullptr, 1, nullptr);
    JSStringRelease(source);
    if (!installer || !JSValueIsObject(context, installer)) {
        std::fprintf(stderr, "webkit6: gamepad script failed to load\n");
        return;
    }
    JSObjectRef function = JSValueToObject(context, installer, nullptr);
    JSValueRef argument = JSObjectMakeFunctionWithCallback(context, nullptr, sample_gamepad);
    JSValueRef exception = nullptr;
    JSObjectCallAsFunction(context, function, nullptr, 1, &argument, &exception);
    if (exception)
        std::fprintf(stderr, "webkit6: gamepad installation failed\n");
}
