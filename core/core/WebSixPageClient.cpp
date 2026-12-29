#include "config.h"
#include <sys/socket.h>
#include <net/if.h>
#include <atomic>
#include <curl/curl.h>
#include <string.h>
#include "WebSixCoreInternal.h"
#include "WebSixCoreThread.h"
#include "../websix_log.h"
#include "WebSixScene.h"
#include "WebSixCookies.h"
#include "WebSixDownloads.h"
#include "WebSixIDB.h"
#include "DatabaseProvider.h"
#include "WebSixStorage.h"
#include "WebSixWebSocketChannel.h"
#include "WebSixAdblock.h"
#include "WebSixScriptLimits.h"
#include "WebSixCacheStorage.h"
#include "CacheStorageProvider.h"
#include "UserContentController.h"
#include "CryptoClient.h"
#include "CryptoKey.h"
#include "CryptoKeyData.h"
#include "SerializedCryptoKeyWrap.h"
#include "SerializedScriptValue.h"
#include "WrappedCryptoKey.h"
#if defined(WEBSIX_WASM_ENGINE)
#include "WebSixWasm.h"
#include "ScriptController.h"
#include <JavaScriptCore/APICast.h>
#endif
#include "AuthenticationChallenge.h"
#include "BackForwardClient.h"
#include "BackForwardController.h"
#include "AuthenticationClient.h"
#include "CookieJar.h"
#include "DOMWrapperWorld.h"
#include "Document.h"
#include "DocumentPage.h"
#include "DocumentView.h"
#include "DocumentLoader.h"
#include "ColorChooser.h"
#include "ColorChooserClient.h"
#include "DateTimeChooser.h"
#include "DateTimeChooserClient.h"
#include "Editor.h"
#include "EditorClient.h"
#include "EmptyClients.h"
#include "ViewportArguments.h"
#include "websix_useragent.h"
#include "WebSixUserscripts.h"
#include "WebSixGamepad.h"
#include "websix_zoom.h"
#include "EmptyFrameLoaderClient.h"
#include "FileChooser.h"
#include "FrameDestructionObserverInlines.h"
#include "FrameLoadRequest.h"
#include "HTMLAnchorElement.h"
#include "HitTestResult.h"
#include "FrameLoader.h"
#include "FrameLoaderTypes.h"
#include "WindowFeatures.h"
#include "FrameTree.h"
#include "HistoryController.h"
#include "HistoryItem.h"
#include "ExceptionOr.h"
#include "HTMLFrameOwnerElement.h"
#include "HTMLScriptElement.h"
#include "HTMLVideoElement.h"
#include "Event.h"
#include "EventNames.h"
#include "KeyboardEvent.h"
#include "LocalFrame.h"
#include "PolicyChecker.h"
#include "JSDOMWindow.h"
#include "LocalFrameInlines.h"
#include "LocalFrameView.h"
#include "MIMETypeRegistry.h"
#include "NodeDocument.h"
#include "PageConfiguration.h"
#include "PlatformKeyboardEvent.h"
#include "PopupMenu.h"
#include "PopupMenuClient.h"
#include "ProgressTracker.h"
#include "ProgressTrackerClient.h"
#include "ResourceError.h"
#include "ResourceRequest.h"
#include "ResourceResponse.h"
#include "SocketProvider.h"
#include "ThreadableWebSocketChannel.h"
#include "WebTransportSession.h"
#include "StorageSessionProvider.h"
#include "Scrollbar.h"
#include "StringWithDirection.h"
#include "TextCheckerClient.h"
#include "WindowsKeyboardCodes.h"
#include <pal/SessionID.h>
#include <wtf/NeverDestroyed.h>
#include <wtf/RefCounted.h>

using namespace WebCore;
using namespace WTF::StringLiterals;

class WebSixTextCheckerClient final : public TextCheckerClient {
    bool shouldEraseMarkersAfterChangeSelection(TextCheckingType) const final { return true; }
    void ignoreWordInSpellDocument(const String&) final { }
    void learnWord(const String&) final { }
    void checkSpellingOfString(StringView, int*, int*) final { }
    void checkGrammarOfString(StringView, Vector<GrammarDetail>&, int*, int*) final { }
#if USE(UNIFIED_TEXT_CHECKING)
    Vector<TextCheckingResult> checkTextOfParagraph(StringView, OptionSet<TextCheckingType>, const VisibleSelection&) final { return { }; }
#endif
    void getGuessesForWord(const String&, const String&, const VisibleSelection&, Vector<String>&) final { }
    void requestCheckingOfString(TextCheckingRequest&, const VisibleSelection&) final { }
    void requestExtendedCheckingOfString(TextCheckingRequest&, const VisibleSelection&) final { }
};

// the empty editor client refuses every edit and ignores keys, so no caret moves and no typed text arrives
class WebSixEditorClient final : public EditorClient {
    WTF_MAKE_TZONE_ALLOCATED_INLINE(WebSixEditorClient);
    // the base class deletes through its own destroying operator delete, which calls the complete destructor
    // of the abstract EditorClient, clang compiles that to a trap on armv7 so destroying a core aborted the
    // process
    WTF_OVERRIDE_DELETE_FOR_CHECKED_PTR(WebSixEditorClient);
public:
    WebSixEditorClient() = default;
private:
    bool shouldDeleteRange(const std::optional<SimpleRange>&) final { return true; }
    bool smartInsertDeleteEnabled() final { return false; }
    bool isSelectTrailingWhitespaceEnabled() const final { return false; }
    bool isContinuousSpellCheckingEnabled() final { return false; }
    void toggleContinuousSpellChecking() final { }
    bool isGrammarCheckingEnabled() final { return false; }
    void toggleGrammarChecking() final { }
    int spellCheckerDocumentTag() final { return -1; }

    bool shouldBeginEditing(const SimpleRange&) final { return true; }
    bool shouldEndEditing(const SimpleRange&) final { return true; }
    bool shouldInsertNode(Node&, const std::optional<SimpleRange>&, EditorInsertAction) final { return true; }
    bool shouldInsertText(const String&, const std::optional<SimpleRange>&, EditorInsertAction) final { return true; }
    bool shouldChangeSelectedRange(const std::optional<SimpleRange>&, const std::optional<SimpleRange>&, Affinity, bool) final { return true; }

    bool shouldApplyStyle(const StyleProperties&, const std::optional<SimpleRange>&) final { return true; }
    void didApplyStyle() final { }
    bool shouldMoveRangeAfterDelete(const SimpleRange&, const SimpleRange&) final { return true; }

    void didBeginEditing() final { }
    void respondToChangedContents() final { }
    void respondToChangedSelection(LocalFrame*) final { }
    void updateEditorStateAfterLayoutIfEditabilityChanged() final { }
    void discardedComposition(const Document&) final { }
    void canceledComposition() final { }
    void didUpdateComposition() final { }
    void didEndEditing() final { }
    void didEndUserTriggeredSelectionChanges() final { }
    void willWriteSelectionToPasteboard(const std::optional<SimpleRange>&) final { }
    void didWriteSelectionToPasteboard() final { }
    void getClientPasteboardData(const std::optional<SimpleRange>&, Vector<std::pair<String, RefPtr<SharedBuffer>>>&) final { }
    void requestCandidatesForSelection(const VisibleSelection&) final { }
    void handleAcceptedCandidateWithSoftSpaces(TextCheckingResult) final { }

    void registerUndoStep(UndoStep&) final { }
    void registerRedoStep(UndoStep&) final { }
    void clearUndoRedoOperations() final { }

    DOMPasteAccessResponse requestDOMPasteAccess(DOMPasteAccessCategory, FrameIdentifier, const String&) final { return DOMPasteAccessResponse::DeniedForGesture; }

    bool canCopyCut(LocalFrame*, bool defaultValue) const final { return defaultValue; }
    bool canPaste(LocalFrame*, bool defaultValue) const final { return defaultValue; }
    bool canUndo() const final { return false; }
    bool canRedo() const final { return false; }

    void undo() final { }
    void redo() final { }

    // keys reach here only when the page did not take them, a text field already turns return into a form submit
    void handleKeyboardEvent(KeyboardEvent& event) final
    {
        auto* key = event.underlyingPlatformEvent();
        RefPtr node = dynamicDowncast<Node>(event.target());
        RefPtr frame = node ? node->document().frame() : nullptr;
        if (!key || !frame)
            return;
        Editor& editor = frame->editor();
        if (!editor.canEdit())
            return;
        if (event.type() == eventNames().keydownEvent) {
            auto* name = key->windowsVirtualKeyCode() == VK_BACK ? "DeleteBackward" : key->windowsVirtualKeyCode() == VK_DELETE ? "DeleteForward" : nullptr;
            if (name && editor.command(String::fromLatin1(name)).execute())
                event.setDefaultHandled();
            return;
        }
        if (event.type() != eventNames().keypressEvent)
            return;
        String text = key->text();
        bool handled = false;
        if (text == "\r"_s)
            handled = editor.command("InsertNewline"_s).execute();
        else if (!text.isEmpty() && text[0] >= ' ')
            handled = editor.insertText(text, &event);
        if (handled)
            event.setDefaultHandled();
    }
    void handleInputMethodKeydown(KeyboardEvent&) final { }

    void textFieldDidBeginEditing(Element&) final { }
    void textFieldDidEndEditing(Element&) final { }
    void textDidChangeInTextField(Element&) final { }
    bool doTextFieldCommandFromEvent(Element&, KeyboardEvent*) final { return false; }
    void textWillBeDeletedInTextField(Element&) final { }
    void textDidChangeInTextArea(Element&) final { }
    void overflowScrollPositionChanged() final { }
    void subFrameScrollPositionChanged() final { }

    TextCheckerClient* textChecker() final { return &m_textChecker; }
    void updateSpellingUIWithGrammarString(const String&, const GrammarDetail&) final { }
    void updateSpellingUIWithMisspelledWord(const String&) final { }
    void showSpellingUI(bool) final { }
    bool spellingUIIsShowing() final { return false; }
    void setInputMethodState(Element*) final { }

    bool performTwoStepDrop(DocumentFragment&, const SimpleRange&, bool) final { return false; }

    WebSixTextCheckerClient m_textChecker;
};

static std::atomic<bool> standalone_pages { false };
extern "C" void websix_set_standalone(int enabled)
{
    standalone_pages = enabled != 0;
}

// webkitgtk is built without orientation events, pages for the phone ask for them: window.orientation and orientationchange
static std::atomic<int> page_orientation { 0 };
static void tell_orientation(LocalFrame& frame, bool turned)
{
    auto degrees = String::number(page_orientation.load());
    // a page that already has it hears nothing
    frame.script().executeScriptIgnoringException(makeString("if(window.orientation!=="_s, degrees, "){Object.defineProperty(window,'orientation',{value:"_s, degrees, ",enumerable:true,configurable:true});"_s,
        turned ? "(function(){var e=new Event('orientationchange'),f=window.onorientationchange;if(typeof f=='function')try{f.call(window,e)}catch(x){setTimeout(function(){throw x})}window.dispatchEvent(e)})()}"_s
            : "if(!('onorientationchange' in window))window.onorientationchange=null}"_s), JSC::SourceTaintedOrigin::Untainted);
}
extern "C" void websix_core_set_orientation(websix_core* core, int degrees)
{
    if (!core || (degrees != 0 && degrees != 90 && degrees != -90 && degrees != 180))
        return;
    page_orientation = degrees;
    WebSixCoreThread::post([core] {
        if (!websix_core_is_live(core) || !core->page)
            return;
        Vector<Ref<LocalFrame>> frames;
        for (RefPtr<Frame> frame = core->page->localMainFrame(); frame; frame = frame->tree().traverseNext()) {
            if (RefPtr local = dynamicDowncast<LocalFrame>(frame.get()))
                frames.append(local.releaseNonNull());
        }
        for (auto& frame : frames)
            tell_orientation(frame, true);
    });
}

static std::atomic<unsigned> bound_interface { 0 };
extern "C" void websix_set_interface(const char* name)
{
    bound_interface = name && *name ? if_nametoindex(name) : 0;
}
extern "C" unsigned websix_bound_interface(void)
{
    return bound_interface.load();
}

// the user agent the person chose, empty text means the one of the port. a string is never freed once published: the stream
// proxy keeps the pointer it was given, a request on a network thread may still read an older one, and a person changes
// the setting a few times in a lifetime, so the few hundred bytes of each choice are not worth a lock on every request
static std::atomic<const char*> s_custom_user_agent { nullptr };

extern "C" int websix_set_user_agent(const char* text)
{
    if (!text || !*text) {
        s_custom_user_agent.store(nullptr);
        return WEBSIX_USER_AGENT_OK;
    }
    char clean[WEBSIX_USER_AGENT_MAX + 1];
    auto status = websix_user_agent_normalize(text, clean, sizeof clean);
    if (status != WEBSIX_USER_AGENT_OK)
        return status;
    const char* current = s_custom_user_agent.load();
    if (current && !strcmp(current, clean))
        return WEBSIX_USER_AGENT_OK;
    char* copy = strdup(clean);
    if (!copy)
        return WEBSIX_USER_AGENT_BAD_ARGUMENT;
    s_custom_user_agent.store(copy);
    return WEBSIX_USER_AGENT_OK;
}

extern "C" const char* websix_user_agent(void)
{
    if (const char* custom = s_custom_user_agent.load())
        return custom;
    return "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1 WebKit6/1";
}

// Safari on a Mac as sites that serve a desktop layout expect it: the platform token is frozen at 10_15_7 by Safari itself.
// a user agent the person chose wins over it, the desktop mode then only widens the layout
static const char* websix_desktop_user_agent(void)
{
    if (const char* custom = s_custom_user_agent.load())
        return custom;
    return "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15 WebKit6/1";
}

namespace WebCore {
String websix_site_user_agent(const URL&);
}

class WebSixStorageSessionProvider final : public StorageSessionProvider {
public:
    // the one the page began with: a private page is taken apart after the switch, and its last scripts still set cookies
    NetworkStorageSession* storageSession() const final { return &m_session; }
private:
    NetworkStorageSession& m_session { WebSixCookies::current() };
};

class WebSixChromeClient final : public EmptyChromeClient {
public:
    explicit WebSixChromeClient(websix_core& core) : m_core(core) { }
    RefPtr<Page> createWindow(LocalFrame& frame, const String& name, const WindowFeatures& features, const NavigationAction& action) final
    {
        if (!action.processingUserGesture()) {
            websix_core_message(m_core, "Всплывающее окно заблокировано");
            return nullptr;
        }
        auto* child = core_create_popup(m_core, frame, !features.wantsNoOpener());
        if (child && !features.wantsNoOpener() && !name.isEmpty())
            child->page->localMainFrame()->tree().setSpecifiedName(AtomString(name));
        return child ? child->page : nullptr;
    }
    void closeWindow() final
    {
        pthread_mutex_lock(&m_core.lock);
        m_core.shared.close_requested = true;
        pthread_mutex_unlock(&m_core.lock);
    }
    // a video plays on the page until the page asks for full screen: the controls button
    // (webkitEnterFullscreen) or the fullscreen api of the video or of a script player's container. the
    // interface player presents itself and tells the core when closed. called for the main document each time
    // its viewport tag is read, also for one with none (width is auto then)
    void dispatchViewportPropertiesDidChange(const ViewportArguments& arguments) const final { core_viewport_changed(m_core, websix_zoom_viewport_width(static_cast<int>(m_core.width), arguments.width, arguments.zoom, arguments.minZoom, arguments.maxZoom)); }
    // a finger does not stay where it tapped, what moves under that place is not hovered
    bool shouldDispatchFakeMouseMoveEvents() const final { return false; }
    // pages choose their touch layout with (pointer: coarse), the empty client has no pointer at all
    std::optional<PointerCharacteristics> pointerCharacteristicsOfPrimaryPointingDevice() const final { return PointerCharacteristics::Coarse; }
    OptionSet<PointerCharacteristics> pointerCharacteristicsOfAllAvailablePointingDevices() const final { return PointerCharacteristics::Coarse; }
    bool isStandalone() const final { return standalone_pages; }
    bool supportsVideoFullscreen(HTMLMediaElementEnums::VideoFullscreenMode mode) final { return mode == HTMLMediaElementEnums::VideoFullscreenModeStandard; }
    bool canEnterVideoFullscreen(HTMLVideoElement& video, HTMLMediaElementEnums::VideoFullscreenMode) const final { return websix_media_can_fullscreen(video); }
    void enterVideoFullscreenForVideoElement(HTMLVideoElement& video, HTMLMediaElementEnums::VideoFullscreenMode, bool) final
    {
        websix_media_set_fullscreen(m_core, video, true);
        // nothing else reports that the mode changed, the element would wait for it and refuse the next request
        video.didBecomeFullscreenElement();
    }
    void exitVideoFullscreenForVideoElement(HTMLVideoElement& video, CompletionHandler<void(bool)>&& completionHandler) final
    {
        websix_media_set_fullscreen(m_core, video, false);
        video.didStopBeingFullscreenElement();
        completionHandler(true);
    }
#if ENABLE(FULLSCREEN_API)
    bool supportsFullScreenForElement(const Element& element, bool) final { return websix_media_can_fullscreen(element); }
    void enterFullScreenForElement(Element& element, HTMLMediaElementEnums::VideoFullscreenMode, CompletionHandler<void(ExceptionOr<void>)>&& willEnterFullscreen, CompletionHandler<bool(bool)>&& didEnterFullscreen) final
    {
        if (!websix_media_set_fullscreen(m_core, element, true)) {
            willEnterFullscreen(Exception { ExceptionCode::TypeError, "The element holds no video that the player can take."_s });
            didEnterFullscreen(false);
            return;
        }
        willEnterFullscreen({ });
        didEnterFullscreen(true);
    }
    void exitFullScreenForElement(Element* element, CompletionHandler<void()>&& completionHandler) final
    {
        if (element)
            websix_media_set_fullscreen(m_core, *element, false);
        completionHandler();
    }
#endif
    // a select, a file field and a date field become questions of the interface, EmptyChromeClient would drop them
    RefPtr<PopupMenu> createPopupMenu(PopupMenuClient& client) const override { return websix_create_popup_menu(m_core, client); }
    RefPtr<ColorChooser> createColorChooser(ColorChooserClient& client, const Color& color) override { return websix_create_color_chooser(m_core, client, color); }
    RefPtr<DateTimeChooser> createDateTimeChooser(DateTimeChooserClient& client) override { return websix_create_date_chooser(m_core, client); }
    void runOpenPanel(LocalFrame&, FileChooser& chooser) override { websix_open_file_panel(m_core, chooser); }
    GraphicsLayerFactory* graphicsLayerFactory() const final { return &websixGraphicsLayerFactory(); }
    void attachRootGraphicsLayer(LocalFrame& frame, GraphicsLayer* layer) final
    {
        if (frame.isMainFrame())
            m_core.graphics_root = layer;
        m_core.dirty = true;
    }
    void attachViewOverlayGraphicsLayer(GraphicsLayer*) final { }
    void setNeedsOneShotDrawingSynchronization() final
    {
        m_core.dirty = true;
        WebSixCoreThread::wake();
    }
    void triggerRenderingUpdate() final
    {
        m_core.rendering = true;
        WebSixCoreThread::wake();
    }
    void invalidateContentsAndRootView(const IntRect&) final
    {
        m_core.dirty = true;
        WebSixCoreThread::wake();
    }
    void addMessageToConsole(JSC::MessageSource, JSC::MessageLevel level, const String& message, unsigned line, unsigned, const String& source) final
    {
        const char* names[] = { "log", "warning", "error", "debug", "info" };
        auto text = message.utf8();
        auto where = source.utf8();
        char buffer[512];
        std::snprintf(buffer, sizeof(buffer), "%s: %s (%s:%u)", names[std::min<size_t>(static_cast<size_t>(level), 4)], text.data(), where.data(), line);
        websix_core_console(m_core, buffer);
    }
    void runJavaScriptAlert(LocalFrame& frame, const String& message) final
    {
        // codeberg.org says its files can not be loaded when we leave out a large script
        auto* window = toJSDOMWindow(frame, mainThreadNormalWorldSingleton());
        if (RefPtr event = window ? window->currentEvent() : nullptr; event && event->isTrusted() && event->type() == eventNames().errorEvent) {
            if (RefPtr script = dynamicDowncast<HTMLScriptElement>(event->target()); script && m_core.refused_scripts.contains(script->src()))
                return;
        }
        String unused;
        core_ask(m_core, frame, WEBSIX_DIALOG_ALERT, message, { }, unused);
    }
    bool runJavaScriptConfirm(LocalFrame& frame, const String& message) final
    {
        String unused;
        return core_ask(m_core, frame, WEBSIX_DIALOG_CONFIRM, message, { }, unused);
    }
    bool runJavaScriptPrompt(LocalFrame& frame, const String& message, const String& value, String& result) final
    {
        return core_ask(m_core, frame, WEBSIX_DIALOG_PROMPT, message, value, result);
    }
    void invalidateContentsForSlowScroll(const IntRect&) final
    {
        m_core.dirty = true;
        WebSixCoreThread::wake();
    }
    bool scheduleRenderingUpdate() final
    {
        m_core.rendering = true;
        WebSixCoreThread::wake();
        return true;
    }
private:
    websix_core& m_core;
};

class WebSixProgressClient final : public ProgressTrackerClient {
public:
    explicit WebSixProgressClient(websix_core& core) : m_core(core) { }
    void progressStarted(LocalFrame&) final { m_core.progress = 0.05f; }
    void progressEstimateChanged(LocalFrame& frame) final
    {
        if (RefPtr page = frame.page())
            m_core.progress = static_cast<float>(page->progress().estimatedProgress());
    }
    void progressFinished(LocalFrame&) final { m_core.progress = 1; }
private:
    websix_core& m_core;
};

// the back and forward list as the page sees it. the list itself is websix_navigation, here are the entries the open document made itself, by
// history.pushState or a link to a place on the page: going to one of them is an event for the page and no load. an entry of another document
// is a stand-in with the address only, going to it is left to core_go
class WebSixBackForwardClient final : public BackForwardClient {
public:
    explicit WebSixBackForwardClient(websix_core& core)
        : m_core(core) { }

    void documentCommitted(HistoryItem* item)
    {
        m_items.clear();
        m_others.clear();
        m_current = 0;
        if (item)
            m_items.append(*item);
    }
    bool isOwn(const HistoryItem& item) const { return find(item) != notFound; }
    // the way to another document's entry
    bool goToOther(HistoryItem& item)
    {
        for (auto& [index, other] : m_others) {
            if (other.ptr() == &item)
                return core_history_leave(m_core, static_cast<int>(index) - static_cast<int>(place()));
        }
        return false;
    }
    RefPtr<HistoryItem> own(int offset) const
    {
        int64_t index = static_cast<int64_t>(m_current) + offset;
        return index >= 0 && index < static_cast<int64_t>(m_items.size()) ? RefPtr { m_items[index].ptr() } : nullptr;
    }
    // entries that a page added without a touch are skipped on the way back, otherwise a page could keep the person
    int backOffset() const
    {
        if (m_items.isEmpty() || !m_items[m_current]->wasCreatedByJSWithoutUserInteraction())
            return -1;
        size_t index = m_current;
        while (index && m_items[index]->wasCreatedByJSWithoutUserInteraction())
            --index;
        int offset = static_cast<int>(index) - 1 - static_cast<int>(m_current);
        return static_cast<int>(place()) + offset < 0 ? -1 : offset;
    }

private:
    void addItem(Ref<HistoryItem>&& item) final
    {
        // the first entry of a document comes with its commit
        if (m_items.isEmpty() || m_items[m_current]->documentSequenceNumber() != item->documentSequenceNumber())
            return;
        if (websix_navigation_push(m_core.navigation, item->urlString().utf8().data(), static_cast<int64_t>(WallTime::now().secondsSinceEpoch().milliseconds())) != WEBSIX_OK)
            return;
        m_items.shrink(m_current + 1);
        m_items.append(WTF::move(item));
        m_current = m_items.size() - 1;
        // the list drops its oldest entry when it is full
        while (m_current > place()) {
            m_items.removeAt(0);
            --m_current;
        }
        m_others.clear();
        core_history_changed(m_core);
    }
    void setChildItem(BackForwardFrameItemIdentifier, Ref<HistoryItem>&&) final { }
    void goToItem(HistoryItem& item) final
    {
        size_t index = find(item);
        if (index == notFound || index == m_current)
            return;
        if (websix_navigation_step(m_core.navigation, static_cast<int>(index) - static_cast<int>(m_current)) != WEBSIX_OK)
            return;
        m_current = index;
        core_history_changed(m_core);
    }
    Vector<Ref<HistoryItem>> allItems(FrameIdentifier) final { return m_items; }
    RefPtr<HistoryItem> itemAtIndex(int offset, FrameIdentifier) final
    {
        if (auto item = own(offset))
            return item;
        int64_t index = static_cast<int64_t>(place()) + offset;
        if (!offset || index < 0)
            return nullptr;
        const char* url = websix_navigation_entry(m_core.navigation, static_cast<uint32_t>(index));
        if (!url)
            return nullptr;
        for (auto& [known, other] : m_others) {
            if (known == index)
                return other.ptr();
        }
        m_others.append({ static_cast<uint32_t>(index), HistoryItem::create(m_core.page->historyItemClient(), String::fromUTF8(url)) });
        return m_others.last().second.ptr();
    }
    unsigned backListCount() const final { return place(); }
    unsigned forwardListCount() const final
    {
        unsigned count = 0;
        while (websix_navigation_entry(m_core.navigation, place() + 1 + count))
            ++count;
        return count;
    }
    bool containsItem(const HistoryItem& item) const final
    {
        return isOwn(item) || m_others.containsIf([&](auto& other) { return other.second.ptr() == &item; });
    }
    void close() final { documentCommitted(nullptr); }

    size_t find(const HistoryItem& item) const
    {
        return m_items.findIf([&](auto& own) { return own.ptr() == &item; });
    }
    uint32_t place() const { return websix_navigation_current(m_core.navigation); }

    websix_core& m_core;
    Vector<Ref<HistoryItem>> m_items;
    size_t m_current { 0 };
    Vector<std::pair<uint32_t, Ref<HistoryItem>>> m_others;
};

int core_history_back_offset(websix_core& core) { return core.own_history->backOffset(); }

bool core_history_go_own(websix_core& core, int offset)
{
    RefPtr item = offset ? core.own_history->own(offset) : nullptr;
    RefPtr frame = core.page->localMainFrame();
    if (!item || !frame)
        return false;
    core.page->goToItem(*frame, *item, FrameLoadType::IndexedBackForward, ShouldTreatAsContinuingLoad::No);
    return true;
}

class WebSixFrameLoaderClient final : public EmptyFrameLoaderClient {
public:
    WebSixFrameLoaderClient(LocalFrame& frame, FrameLoader& loader, websix_core& core)
        : EmptyFrameLoaderClient(loader), m_frame(frame), m_core(core) { }
    bool hasWebView() const final { return true; }
    bool isEmptyFrameLoaderClient() const final { return false; }
    LocalFrame* dispatchCreatePage(const NavigationAction& action, NewFrameOpenerPolicy openerPolicy, const String&) final
    {
        if (!action.processingUserGesture())
            return nullptr;
        auto* child = core_create_popup(m_core, m_frame, openerPolicy == NewFrameOpenerPolicy::Allow);
        return child ? child->page->localMainFrame() : nullptr;
    }
    // a fresh page global: this slice's JavaScriptCore may have no WebAssembly object, then it gets the one of core/wasm, other worlds (the
    // translator) do not. the user scripts that fit the address run in the main frame right after, before any script of the page
    void dispatchDidClearWindowObjectInWorld(DOMWrapperWorld& world) final
    {
        if (!world.isNormal())
            return;
#if defined(WEBSIX_WASM_ENGINE)
        if (auto* global = m_frame.script().globalObject(world))
            websix_wasm_js_install(::toRef(static_cast<JSC::JSGlobalObject*>(global)));
#endif
        websix_install_gamepad(m_frame, world);
        tell_orientation(m_frame, false);
        // every page of an iphone finds it, false in a browser
        if (m_frame.isMainFrame())
            m_frame.script().executeScriptIgnoringException(standalone_pages ? "Object.defineProperty(navigator,'standalone',{value:true,enumerable:true})"_s : "Object.defineProperty(navigator,'standalone',{value:false,enumerable:true})"_s, JSC::SourceTaintedOrigin::Untainted);
        WebSixUserscripts::inject(m_frame);
    }
    bool canHandleRequest(const ResourceRequest& request) const final
    {
        return request.url().protocolIsInHTTPFamily() || request.url().isAboutBlank() || request.url().isAboutSrcDoc()
            // made by the page itself. webcore keeps data addresses of a page out of the main frame
            || request.url().protocolIsBlob() || request.url().protocolIsData();
    }
    bool canShowMIMEType(const String& type) const final
    {
        return MIMETypeRegistry::isSupportedImageMIMEType(type) || MIMETypeRegistry::isSupportedNonImageMIMEType(type);
    }
    bool canShowMIMETypeAsHTML(const String& type) const final { return type == "text/html"_s || type == "application/xhtml+xml"_s; }
    String userAgent(const URL& url) const final
    {
        auto custom = websix_site_user_agent(url);
        return custom.isEmpty() ? String::fromUTF8(m_core.desktop ? websix_desktop_user_agent() : websix_user_agent()) : custom;
    }
    // a page of the desktop site read "iPhone" from navigator.platform, the value NavigatorBase has for the port, next
    // to the user agent of Safari on a Mac above, so a site that reads both saw two devices. a document loader carries
    // a custom platform for this, which the desktop website mode of Safari on the iPad sets to MacIntel as well. the
    // loader of the main frame answers for its frames, workers and the phone site keep the platform of the port, and
    // the loaders are made as the empty client makes them
    Ref<DocumentLoader> createDocumentLoader(ResourceRequest&& request, SubstituteData&& substituteData, ResourceRequest&& originalRequest) final
    {
        return withPlatform(DocumentLoader::create(WTF::move(request), WTF::move(substituteData), WTF::move(originalRequest)));
    }
    Ref<DocumentLoader> createDocumentLoader(ResourceRequest&& request, SubstituteData&& substituteData) final
    {
        return withPlatform(DocumentLoader::create(WTF::move(request), WTF::move(substituteData), { }));
    }
    Ref<DocumentLoader> withPlatform(Ref<DocumentLoader>&& loader) const
    {
        // a chosen user agent names the device, and navigator.platform has to name the same one
        auto custom = websix_site_user_agent(loader->url()).utf8();
        if (const char* platform = websix_user_agent_platform(custom.length() ? custom.data() : s_custom_user_agent.load()))
            loader->setCustomNavigatorPlatform(String::fromUTF8(platform));
        else if (m_core.desktop)
            loader->setCustomNavigatorPlatform("MacIntel"_s);
        return WTF::move(loader);
    }
    void dispatchDecidePolicyForNavigationAction(const NavigationAction& action, const ResourceRequest& request, const ResourceResponse&, FormState*, const String&, std::optional<NavigationIdentifier>, std::optional<HitTestResult>&&, bool, NavigationUpgradeToHTTPSBehavior, SandboxFlags, PolicyDecisionMode mode, FramePolicyFunction&& decision) final
    {
        // a link to a .user.js file is offered to the person as an install, the page does not open it as text
        if (m_frame.isMainFrame() && request.httpMethod() == "GET"_s && WebSixUserscripts::offer(request.url())) {
            decision(PolicyAction::Ignore);
            return;
        }
        if (core_offer_external(m_core, action, request, m_frame.isMainFrame(), mode == PolicyDecisionMode::Asynchronous, decision))
            return;
        // webcore leaves the attribute out when the file is of another origin
        if (!action.downloadAttribute().isNull() && (request.url().protocolIsInHTTPFamily() || request.url().protocolIsData() || request.url().protocolIsBlob())) {
            decision(PolicyAction::Download);
            return;
        }
        bool allowed = canHandleRequest(request) && request.url().user().isEmpty() && request.url().password().isEmpty() && (request.url().protocolIsData() || request.url().string().length() < 4096);
        if (!allowed)
            websix_core_message(m_core, "Неподдерживаемый адрес страницы");
        decision(allowed ? PolicyAction::Use : PolicyAction::Ignore);
    }
    void dispatchDecidePolicyForResponse(const ResourceResponse& response, const ResourceRequest&, const String&, FramePolicyFunction&& decision) final
    {
        // an answer without content leaves the open page as it is, it was offered as an empty file
        if (response.httpStatusCode() == 204 || response.httpStatusCode() == 205) {
            decision(PolicyAction::Ignore);
            if (m_frame.isMainFrame())
                core_nav_downloaded(m_core);
            return;
        }
        bool supported = canShowMIMEType(response.mimeType());
        // a file the page offers as an attachment, or one that no viewer here can show, is saved. a frame inside a page only ignores it
        bool download = m_frame.isMainFrame() && (response.isAttachment() || !supported);
        if (download) {
            decision(PolicyAction::Download);
            return;
        }
        if (!supported)
            websix_core_message(m_core, "Этот тип документа пока не поддерживается");
        decision(supported ? PolicyAction::Use : PolicyAction::Ignore);
    }
    // keep the form submission and explicit opener policy in webcore for sign-in windows
    void dispatchDecidePolicyForNewWindowAction(const NavigationAction& action, const ResourceRequest& request, FormState* form, const String& frameName, std::optional<HitTestResult>&& hit, FramePolicyFunction&& decision) final
    {
        if (!action.processingUserGesture()) {
            decision(PolicyAction::Ignore);
            websix_core_message(m_core, "Всплывающее окно заблокировано");
            return;
        }
        RefPtr anchor = hit ? dynamicDowncast<HTMLAnchorElement>(hit->URLElement()) : nullptr;
        if (form || (anchor && anchor->hasRel(Relation::Opener))
            || (!frameName.isEmpty() && !frameName.startsWith('_'))) {
            decision(PolicyAction::Use);
            return;
        }
        decision(PolicyAction::Ignore);
        FrameLoadRequest load(m_frame, ResourceRequest(request));
        load.setIsRequestFromClientOrUserInput();
        m_core.window_link = m_core.ask_navigation && m_frame.isMainFrame();
        m_frame.loader().load(WTF::move(load));
    }
    void dispatchDidStartProvisionalLoad() final
    {
        if (!m_frame.isMainFrame())
            return;
        m_core.blocked_on_page = 0;
        WebSixScriptLimits::reset(m_core);
        if (RefPtr loader = m_frame.loader().provisionalDocumentLoader())
            core_nav_started(m_core, loader->url());
        websix_core_message(m_core, "Загрузка…");
    }
    void dispatchDidReceiveServerRedirectForProvisionalLoad() final
    {
        if (!m_frame.isMainFrame())
            return;
        if (RefPtr loader = m_frame.loader().provisionalDocumentLoader())
            core_nav_redirected(m_core, m_frame, loader->url());
    }
    // only the main frame has entries, the pages of the frames inside it come and go without one
    RefPtr<HistoryItem> createHistoryItemTree(bool clip, BackForwardItemIdentifier identifier) const final
    {
        return m_frame.isMainFrame() ? m_frame.loader().history().createItemTree(m_frame, clip, identifier) : nullptr;
    }
    ShouldGoToHistoryItem shouldGoToHistoryItem(HistoryItem& item, IsSameDocumentNavigation) const final
    {
        if (m_core.own_history->isOwn(item))
            return ShouldGoToHistoryItem::Yes;
        m_core.own_history->goToOther(item);
        return ShouldGoToHistoryItem::No;
    }
    // fragment links and the history api change the address without a load
    void dispatchDidChangeLocationWithinPage() final { updateAddress(); }
    void dispatchDidPushStateWithinPage() final { updateAddress(); }
    void dispatchDidReplaceStateWithinPage() final { updateAddress(); }
    void dispatchDidPopStateWithinPage() final { updateAddress(); }
    void dispatchDidCommitLoad(std::optional<HasInsecureContent>, std::optional<UsedLegacyTLS>, std::optional<WasPrivateRelayed>) final
    {
        if (m_frame.isMainFrame()) {
            if (auto* document = m_frame.document()) {
                core_nav_committed(m_core, document->url());
                m_core.own_history->documentCommitted(m_frame.loader().history().currentItem());
                if (RefPtr page = m_frame.page())
                    WebSixAdblock::documentCommitted(*page, document->url());
            }
        }
        m_core.dirty = true;
    }
    void dispatchDidReceiveTitle(const StringWithDirection& title) final
    {
        if (!m_frame.isMainFrame())
            return;
        core_set_title(m_core, title.string);
        websix_core_message(m_core, title.string);
    }
    void dispatchDidFailProvisionalLoad(const ResourceError& error, WillContinueLoading, WillInternallyHandleFailure) final { fail(error); }
    void dispatchDidFailLoad(const ResourceError& error) final { fail(error); }
    void dispatchDidFinishLoad() final
    {
        // a page that is thrown away takes its frames down first, and the last one of them ends the load of a page that is no longer there
        if (!m_core.page)
            return;
        m_core.dirty = true;
        if (!m_frame.isMainFrame())
            return;
        if (m_frame.document() && !m_frame.document()->title().isEmpty())
            core_set_title(m_core, m_frame.document()->title());
        core_nav_finished(m_core);
        websix_core_message(m_core, "Готово");
    }
    // layout reports what changed through the chrome client, a whole repaint per data chunk would starve the loads
    void committedLoad(DocumentLoader* loader, const SharedBuffer& buffer) final { loader->commitData(buffer); }
    // the document loader finishes itself before this notification
    void finishedLoading(DocumentLoader*) final { }
    void transitionToCommittedForNewPage(InitializingIframe) final
    {
        if (!m_frame.view()) {
            m_frame.setView(LocalFrameView::create(m_frame, { 1, 1 }));
            if (m_frame.isMainFrame())
                m_frame.view()->setParentVisible(true);
        }
        m_core.dirty = true;
    }
    void dispatchUnableToImplementPolicy(const ResourceError& error) final { fail(error); }
    void setMainDocumentError(DocumentLoader*, const ResourceError& error) final { if (!error.isNull()) report(error); }
    void dispatchDidFailLoading(DocumentLoader*, ResourceLoaderIdentifier, const ResourceError& error) final { report(error); }
    void dispatchDidReceiveAuthenticationChallenge(DocumentLoader*, ResourceLoaderIdentifier, const AuthenticationChallenge& challenge) final
    {
        websix_core_message(m_core, "HTTP-аутентификация пока недоступна");
        if (auto* client = challenge.authenticationClient())
            client->receivedCancellation(challenge);
    }
    void dispatchWillSendRequest(DocumentLoader*, ResourceLoaderIdentifier, ResourceRequest& request, const ResourceResponse&) final
    {
        request.setTimeoutInterval(30);
        request.setHTTPUserAgent(userAgent(request.url()));
    }
    void startDownload(const ResourceRequest& request, const String& suggestedName, FromDownloadAttribute) final { beginDownload(request, suggestedName); }
    void convertMainResourceLoadToDownload(DocumentLoader*, const ResourceRequest& request, const ResourceResponse& response) final
    {
        if (m_core.handoff) {
            core_nav_downloaded(m_core);
            pthread_mutex_lock(&m_core.lock);
            m_core.shared.handoff_url = response.url().string().utf8().data();
            pthread_mutex_unlock(&m_core.lock);
            return;
        }
        beginDownload(request, response.suggestedFilename());
        core_nav_downloaded(m_core);
    }
    void beginDownload(const ResourceRequest& request, const String& suggestedName)
    {
        bool started = WebSixDownloads::start(request, suggestedName);
        core_download_event(m_core, started);
        if (started)
            websix_core_message(m_core, "Загрузка файла началась");
        else
            websix_core_message(m_core, "Этот файл не удалось загрузить");
    }
    RefPtr<LocalFrame> createFrame(const AtomString& name, HTMLFrameOwnerElement& owner) final
    {
        RefPtr page = m_frame.page();
        if (!page)
            return nullptr;
        // a nested challenge keeps both its own restrictions and those inherited from its parent
        auto sandbox = owner.sandboxFlags();
        sandbox.add(m_frame.effectiveSandboxFlags());
        auto policy = owner.referrerPolicy();
        if (policy == ReferrerPolicy::EmptyString && m_frame.document())
            policy = m_frame.document()->referrerPolicy();
        Ref frame = LocalFrame::createSubframe(*page, [core = &m_core](LocalFrame& child, FrameLoader& loader) {
            return makeUniqueRefWithoutRefCountedCheck<WebSixFrameLoaderClient>(child, loader, *core);
        }, generateFrameIdentifier(), sandbox, policy, owner, FrameTreeSyncData::create());
        frame->tree().setSpecifiedName(name);
        frame->init();
        // initializing about:blank may run script that removes the iframe
        if (!frame->page() || !frame->tree().parent())
            return nullptr;
        return frame;
    }
private:
    void updateAddress()
    {
        if (!m_frame.isMainFrame())
            return;
        if (auto* document = m_frame.document()) {
            m_core.url = document->url().string().utf8();
            const char* entry = websix_navigation_entry(m_core.navigation, websix_navigation_current(m_core.navigation));
            if (entry && strcmp(entry, m_core.url.data()) && websix_navigation_rename(m_core.navigation, m_core.url.data()) == WEBSIX_OK)
                core_history_changed(m_core);
        }
    }
    void fail(const ResourceError& error)
    {
        // WebCore ends the load that became a download with an interruption, the page that was shown stays as it is
        if (m_frame.isMainFrame() && m_core.download_handoff && error.domain() == "WebSixNetwork"_s && error.errorCode() == 14) {
            m_core.download_handoff = false;
            return;
        }
        if (m_frame.isMainFrame() && !error.isCancellation()) {
            websix_log(WEBSIX_LOG_WARN, "nav", "load failed: %s code %d: %s", error.domain().utf8().data(), static_cast<int>(error.errorCode()), error.localizedDescription().utf8().data());
            m_core.page_error = WEBSIX_PAGE_ERROR_OTHER;
            if (error.isTimeout())
                m_core.page_error = WEBSIX_PAGE_ERROR_TIMEOUT;
            else if (error.domain() == "CurlErrorDomain"_s) {
                switch (error.errorCode()) {
                case CURLE_COULDNT_RESOLVE_HOST: m_core.page_error = WEBSIX_PAGE_ERROR_DNS; break;
                case CURLE_COULDNT_CONNECT: m_core.page_error = WEBSIX_PAGE_ERROR_CONNECTION; break;
                case CURLE_OPERATION_TIMEDOUT: m_core.page_error = WEBSIX_PAGE_ERROR_TIMEOUT; break;
                case CURLE_PEER_FAILED_VERIFICATION:
                    m_core.page_error = WEBSIX_PAGE_ERROR_CERTIFICATE;
                    m_core.refused = error.failingURL().string().utf8();
                    break;
                case CURLE_SSL_CONNECT_ERROR:
                case CURLE_SSL_CERTPROBLEM: m_core.page_error = WEBSIX_PAGE_ERROR_TLS; break;
                case CURLE_RECV_ERROR:
                case CURLE_SEND_ERROR:
                case CURLE_PARTIAL_FILE:
                case CURLE_GOT_NOTHING: m_core.page_error = WEBSIX_PAGE_ERROR_INTERRUPTED; break;
                default: break;
                }
            }
        }
        if (m_frame.isMainFrame() && m_core.page)
            core_nav_failed(m_core, error.isCancellation());
        report(error);
    }
    void report(const ResourceError& error)
    {
        if (!error.isCancellation())
            websix_core_message(m_core, error.localizedDescription());
    }
    LocalFrame& m_frame;
    websix_core& m_core;
};

class WebSixSocketProvider final : public SocketProvider {
public:
    RefPtr<ThreadableWebSocketChannel> createWebSocketChannel(Document& document, WebSocketChannelClient& client, IsInitiatedByDedicatedWorker) final
    {
        return WebSix::createWebSocketChannel(document, client);
    }
    std::pair<RefPtr<WebTransportSession>, Ref<WebTransportSessionPromise>> initializeWebTransportSession(ScriptExecutionContext&, WebTransportSessionClient&, const URL&, const WebTransportOptions&) final
    {
        return { nullptr, WebTransportSessionPromise::createAndReject() };
    }
#if USE(LIBRICE)
    RefPtr<RiceBackend> createRiceBackend(RiceBackendClient&) final { return nullptr; }
#endif
};

// a CryptoKey that a page puts into IndexedDB, or hands to structuredClone or postMessage, is serialized through the
// crypto client of the page. the empty client of the default configuration answers nothing, so every such clone threw
// DataCloneError and web.whatsapp.com, which keeps its keys in IndexedDB, stopped at the start of its storage. the
// WebKit ports answer in their UI process (WebPageProxy::serializeAndWrapCryptoKey and unwrapCryptoKey), with one
// process the page takes the same steps itself: the key is made again from its data, checked, serialized and wrapped.
// the wrap is the OpenSSL one of WebCore (crypto/openssl/SerializedCryptoKeyWrapOpenSSL.cpp, already in the port), it
// keeps the serialized key as it is and takes no master key, as on the GTK and WPE ports, so a stored key rests in the
// IndexedDB of the profile like the rest of the data of the site
class WebSixCryptoClient final : public CryptoClient {
    WTF_MAKE_TZONE_ALLOCATED_INLINE(WebSixCryptoClient);
public:
    WebSixCryptoClient() = default;
private:
    std::optional<Vector<uint8_t>> serializeAndWrapCryptoKey(CryptoKeyData&& data) const final
    {
        RefPtr key = CryptoKey::create(WTF::move(data));
        if (!key || !key->isValid() || key->algorithmIdentifier() == CryptoAlgorithmIdentifier::DEPRECATED_SHA_224)
            return std::nullopt;
        Vector<uint8_t> wrapped;
        if (!wrapSerializedCryptoKey({ }, SerializedScriptValue::serializeCryptoKey(*key), wrapped))
            return std::nullopt;
        return wrapped;
    }
    std::optional<Vector<uint8_t>> unwrapCryptoKey(const Vector<uint8_t>& wrappedKey) const final
    {
        auto key = readSerializedCryptoKey(wrappedKey);
        if (!key)
            return std::nullopt;
        return WebCore::unwrapCryptoKey({ }, *key);
    }
};

PageConfiguration websix_page_configuration(websix_core& core)
{
    auto configuration = pageConfigurationWithEmptyClients(PageIdentifier::generate(), PAL::SessionID::defaultSessionID());
    Ref history = adoptRef(*new WebSixBackForwardClient(core));
    core.own_history = history.ptr();
    configuration.backForwardClient = WTF::move(history);
    configuration.socketProvider = adoptRef(*new WebSixSocketProvider);
    configuration.cryptoClient = makeUniqueRef<WebSixCryptoClient>();
    // the provider of the default configuration rejects every call, the engine of WebSixCacheStorage.cpp answers
    // window.caches and the caches of workers
    configuration.cacheStorageProvider = WebSixCacheStorage::provider();
    // the sheet that hides ad slots reaches every document of the page through the provider, the empty one of
    // the default configuration ignores it
    configuration.userContentProvider = UserContentController::create();
    configuration.chromeClient = makeUniqueRef<WebSixChromeClient>(core);
    configuration.cookieJar = CookieJar::create(adoptRef(*new WebSixStorageSessionProvider));
    configuration.storageNamespaceProvider = WebSixStorage::createProvider();
    configuration.databaseProvider = WebSixIDB::provider();
    configuration.editorClient = makeUniqueRef<WebSixEditorClient>();
    configuration.progressTrackerClient = makeUniqueRef<WebSixProgressClient>(core);
    configuration.mainFrameCreationParameters = PageConfiguration::LocalMainFrameCreationParameters {
        CompletionHandler<UniqueRef<LocalFrameLoaderClient>(LocalFrame&, FrameLoader&)> {
            [&core](LocalFrame& frame, FrameLoader& loader) {
                return makeUniqueRefWithoutRefCountedCheck<WebSixFrameLoaderClient>(frame, loader, core);
            }
        }, { }, ReferrerPolicy::StrictOriginWhenCrossOrigin
    };
    return configuration;
}
