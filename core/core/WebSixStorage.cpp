#include "config.h"
#include "WebSixStorage.h"
#include "WebSixPrivateSession.h"
#include "Page.h"
#include "SecurityOrigin.h"
#include "SecurityOriginData.h"
#include "StorageArea.h"
#include "StorageNamespace.h"
#include "StorageNamespaceProvider.h"
#include "StorageType.h"
#include <cstdio>
#include <string>
#include <unistd.h>
#include <pal/SessionID.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <wtf/WorkQueue.h>
#include <wtf/HashMap.h>
#include <wtf/RunLoop.h>
#include <wtf/text/MakeString.h>
#include <wtf/text/StringBuilder.h>

using namespace WebCore;

namespace {

// the page quota of the storage specification, counted in bytes of keys and values as UTF-16
constexpr size_t quota_bytes = 5 * 1024 * 1024;
// a change is written this long after the last one, a page that stores on every keystroke writes once
constexpr Seconds write_delay { 2_s };

class Persistence;
Persistence& persistence();

class Area final : public StorageArea {
public:
    Area(StorageType type, String&& origin, bool persistent) : m_type(type), m_origin(WTF::move(origin)), m_persistent(persistent) { }
    unsigned length() final { return m_items.size(); }
    String key(unsigned index) final { return index < m_items.size() ? m_items[index].first : String(); }
    String item(const String& key) final
    {
        for (auto& entry : m_items) {
            if (entry.first == key)
                return entry.second;
        }
        return { };
    }
    void setItem(LocalFrame&, const String& key, const String& value, bool& quotaException) final;
    void removeItem(LocalFrame&, const String& key) final;
    void clear(LocalFrame&) final;
    bool contains(const String& key) final { return !item(key).isNull(); }
    StorageType storageType() const final { return m_type; }
    size_t memoryBytesUsedByCache() final { return m_bytes; }

    const String& origin() const { return m_origin; }
    const Vector<std::pair<String, String>>& items() const { return m_items; }
    // loading from the file: no quota, no write back
    void load(const String& key, const String& value)
    {
        m_items.append({ key, value });
        m_bytes += (key.length() + value.length()) * 2;
    }
    void wipe() { m_items.clear(); m_bytes = 0; }

private:
    void changed();
    StorageType m_type;
    String m_origin;
    // an area of the private session never schedules a write of the profile file
    bool m_persistent;
    Vector<std::pair<String, String>> m_items;
    size_t m_bytes { 0 };
};

class Namespace final : public StorageNamespace {
public:
    Namespace(StorageType type, PAL::SessionID sessionID, bool persistent = true) : m_type(type), m_sessionID(sessionID), m_persistent(persistent) { }
    Ref<StorageArea> storageArea(const SecurityOrigin& origin) final
    {
        auto key = origin.data().toString();
        auto found = m_areas.find(key);
        if (found != m_areas.end())
            return found->value.copyRef();
        auto area = adoptRef(*new Area(m_type, String(key), m_persistent));
        m_areas.add(key, area.copyRef());
        return area;
    }
    const SecurityOrigin* topLevelOrigin() const final { return nullptr; }
    // a window opened by the page starts with the storage of its opener
    Ref<StorageNamespace> copy(Page&) final
    {
        auto result = adoptRef(*new Namespace(m_type, m_sessionID, m_persistent));
        for (auto& entry : m_areas) {
            auto area = adoptRef(*new Area(m_type, String(entry.key), m_persistent));
            for (auto& item : entry.value->items())
                area->load(item.first, item.second);
            result->m_areas.add(entry.key, WTF::move(area));
        }
        return result;
    }
    PAL::SessionID sessionID() const final { return m_sessionID; }
    void setSessionIDForTesting(PAL::SessionID id) final { m_sessionID = id; }
    HashMap<String, Ref<Area>>& areas() { return m_areas; }

private:
    StorageType m_type;
    PAL::SessionID m_sessionID;
    bool m_persistent;
    HashMap<String, Ref<Area>> m_areas;
};

class Persistence {
public:
    Namespace& local(PAL::SessionID sessionID)
    {
        if (!m_local) {
            m_local = adoptRef(*new Namespace(StorageType::Local, sessionID));
            read();
        }
        return *m_local;
    }
    // the local storage of the private session: the same kind of namespace, with no file behind it
    Namespace& privateLocal(PAL::SessionID sessionID)
    {
        if (!m_private)
            m_private = adoptRef(*new Namespace(StorageType::Local, sessionID, false));
        return *m_private;
    }
    void clearPrivate()
    {
        if (!m_private)
            return;
        for (auto& entry : m_private->areas())
            entry.value->wipe();
    }
    void setFile(const char* path) { m_path = path ? path : ""; }
    void changed()
    {
        m_dirty = true;
        if (m_path.empty() || m_scheduled)
            return;
        m_scheduled = true;
        RunLoop::currentSingleton().dispatchAfter(write_delay, [this] {
            m_scheduled = false;
            write(false);
        });
    }
    // waits for the file when the app may end next
    void write(bool wait);
    void clear()
    {
        if (m_local) {
            for (auto& entry : m_local->areas())
                entry.value->wipe();
        }
        // one that is being written must not come back after this
        writer().dispatchSync([] { });
        m_dirty = false;
        if (!m_path.empty()) {
            unlink(m_path.c_str());
            unlink((m_path + ".tmp").c_str());
        }
    }

private:
    using Items = Vector<std::pair<String, String>>;
    static void escape(const String&, std::string& out);
    static bool put(const String&, FILE*);
    static String unescape(std::span<const char>);
    static bool save(const std::string& path, const Vector<std::pair<String, Items>>&);
    void read();

    RefPtr<Namespace> m_local;
    RefPtr<Namespace> m_private;
    std::string m_path;
    bool m_scheduled { false };
    std::atomic<bool> m_dirty { false };
    std::atomic<bool> m_writing { false };
    // the file is made and written there. a page that keeps megabytes stood still with each change of them
    // made with the first change: a thread from before the core is up takes the place of the main one
    static WorkQueue& writer()
    {
        static std::once_flag once;
        static WorkQueue* queue;
        std::call_once(once, [] { queue = &WorkQueue::create("websix local storage"_s).leakRef(); });
        return *queue;
    }
};

Persistence& persistence()
{
    static Persistence* instance = new Persistence;
    return *instance;
}

void Area::changed()
{
    if (m_type == StorageType::Local && m_persistent)
        persistence().changed();
}

void Area::setItem(LocalFrame&, const String& key, const String& value, bool& quotaException)
{
    quotaException = false;
    size_t old_bytes = 0;
    for (auto& entry : m_items) {
        if (entry.first == key) {
            old_bytes = (entry.first.length() + entry.second.length()) * 2;
            if (entry.second == value)
                return;
            break;
        }
    }
    size_t new_bytes = (key.length() + value.length()) * 2;
    if (m_bytes - old_bytes + new_bytes > quota_bytes) {
        quotaException = true;
        return;
    }
    for (auto& entry : m_items) {
        if (entry.first == key) {
            entry.second = value;
            m_bytes = m_bytes - old_bytes + new_bytes;
            changed();
            return;
        }
    }
    m_items.append({ key, value });
    m_bytes += new_bytes;
    changed();
}

void Area::removeItem(LocalFrame&, const String& key)
{
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].first == key) {
            m_bytes -= (m_items[i].first.length() + m_items[i].second.length()) * 2;
            m_items.removeAt(i);
            changed();
            return;
        }
    }
}

void Area::clear(LocalFrame&)
{
    if (m_items.isEmpty())
        return;
    wipe();
    changed();
}

// one line for each entry: origin, key and value, tab separated, with tabs, newlines and percent signs escaped
void Persistence::write(bool wait)
{
    if (m_path.empty() || !m_local)
        return;
    // all of it is copied for the other thread, one copy at a time is enough
    if (wait)
        writer().dispatchSync([] { });
    else if (m_writing) {
        changed();
        return;
    }
    if (!m_dirty.exchange(false))
        return;
    m_writing = true;
    // strings are not shared between threads
    Vector<std::pair<String, Items>> areas;
    for (auto& entry : m_local->areas()) {
        auto& items = entry.value->items();
        if (!items.isEmpty())
            areas.append({ entry.value->origin().isolatedCopy(), WTF::map(items, [](auto& item) { return std::pair { item.first.isolatedCopy(), item.second.isolatedCopy() }; }) });
    }
    auto work = [this, path = m_path, areas = WTF::move(areas)] {
        if (!save(path, areas))
            m_dirty = true;
        m_writing = false;
    };
    if (wait)
        writer().dispatchSync(WTF::move(work));
    else
        writer().dispatch(WTF::move(work));
}

void Persistence::escape(const String& text, std::string& out)
{
    auto utf8 = text.utf8();
    auto bytes = utf8.span();
    size_t from = 0;
    for (size_t i = 0; i < bytes.size(); ++i) {
        const char* code = bytes[i] == '%' ? "%25" : bytes[i] == '\t' ? "%09" : bytes[i] == '\n' ? "%0A" : bytes[i] == '\r' ? "%0D" : nullptr;
        if (!code)
            continue;
        out.append(bytes.data() + from, i - from);
        out.append(code);
        from = i + 1;
    }
    out.append(bytes.data() + from, bytes.size() - from);
}

// long values go out in parts, an emoji of two halves stays whole
bool Persistence::put(const String& text, FILE* file)
{
    constexpr unsigned part = 32 * 1024;
    std::string bytes;
    for (unsigned from = 0; from < text.length();) {
        unsigned count = std::min(part, text.length() - from);
        if (from + count < text.length() && U16_IS_LEAD(text[from + count - 1]))
            ++count;
        bytes.clear();
        escape(text.substring(from, count), bytes);
        if (std::fwrite(bytes.data(), 1, bytes.size(), file) != bytes.size())
            return false;
        from += count;
    }
    return true;
}

String Persistence::unescape(std::span<const char> text)
{
    std::string out;
    if (memchr(text.data(), '%', text.size())) {
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '%' && i + 2 < text.size() && isASCIIHexDigit(text[i + 1]) && isASCIIHexDigit(text[i + 2])) {
                out.push_back(static_cast<char>(toASCIIHexValue(text[i + 1], text[i + 2])));
                i += 2;
            } else
                out.push_back(text[i]);
        }
        text = std::span { out.data(), out.size() };
    }
    auto result = String::fromUTF8(text);
    return result.isNull() ? emptyString() : result;
}

bool Persistence::save(const std::string& path, const Vector<std::pair<String, Items>>& areas)
{
    std::string temporary = path + ".tmp";
    FILE* file = std::fopen(temporary.c_str(), "wb");
    if (!file) {
        std::fprintf(stderr, "webkit6: local storage not saved: %s\n", temporary.c_str());
        return false;
    }
    // entry by entry. the whole as one string took a piece of many megabytes, and a page that fills the address space left none
    bool ok = true;
    for (auto& area : areas) {
        std::string origin;
        escape(area.first, origin);
        for (auto& item : area.second) {
            ok = std::fwrite(origin.data(), 1, origin.size(), file) == origin.size() && ok;
            ok = std::fputc('\t', file) != EOF && ok;
            ok = put(item.first, file) && ok;
            ok = std::fputc('\t', file) != EOF && ok;
            ok = put(item.second, file) && ok;
            ok = std::fputc('\n', file) != EOF && ok;
        }
    }
    ok = std::fflush(file) == 0 && ok;
    ok = std::fclose(file) == 0 && ok;
    if (!ok || std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::fprintf(stderr, "webkit6: local storage not saved: %s\n", path.c_str());
        unlink(temporary.c_str());
        return false;
    }
    return true;
}

void Persistence::read()
{
    if (m_path.empty())
        return;
    FILE* file = std::fopen(m_path.c_str(), "rb");
    if (!file)
        return;
    std::string content;
    char buffer[65536];
    size_t count;
    // the file holds at most what a few sites may keep, a larger one is not ours
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0 && content.size() < 64 * 1024 * 1024)
        content.append(buffer, count);
    std::fclose(file);
    std::span<const char> all { content.data(), content.size() };
    auto next = [](std::span<const char>& rest, char end) {
        auto* found = rest.empty() ? nullptr : static_cast<const char*>(memchr(rest.data(), end, rest.size()));
        size_t length = found ? found - rest.data() : rest.size();
        auto part = rest.first(length);
        rest = rest.subspan(found ? length + 1 : length);
        return part;
    };
    std::span<const char> last_origin;
    RefPtr<Area> area;
    while (!all.empty()) {
        auto line = next(all, '\n');
        if (std::ranges::count(line, '\t') != 2)
            continue;
        auto origin = next(line, '\t');
        auto key = next(line, '\t');
        // the entries of an origin follow each other
        if (!area || !std::ranges::equal(origin, last_origin)) {
            auto name = unescape(origin);
            auto found = m_local->areas().find(name);
            if (found == m_local->areas().end())
                found = m_local->areas().add(name, adoptRef(*new Area(StorageType::Local, String(name), true))).iterator;
            area = found->value.ptr();
            last_origin = origin;
        }
        area->load(unescape(key), unescape(line));
    }
}

class Provider final : public StorageNamespaceProvider {
public:
    RefPtr<StorageNamespace> sessionStorageNamespace(const SecurityOrigin&, Page& page, ShouldCreateNamespace) final
    {
        if (!m_session)
            m_session = adoptRef(*new Namespace(StorageType::Session, page.sessionID()));
        return m_session;
    }
    void cloneSessionStorageNamespaceForPage(Page& source, Page& destination) final
    {
        auto& origin = static_cast<Provider&>(source.storageNamespaceProvider());
        auto& target = static_cast<Provider&>(destination.storageNamespaceProvider());
        if (origin.m_session)
            target.m_session = origin.m_session->copy(destination);
    }

private:
    Ref<StorageNamespace> createLocalStorageNamespace(unsigned, PAL::SessionID sessionID) final
    {
        // a page made while the private session runs keeps its local storage in the namespace that has no file
        if (WebSixPrivateSession::active())
            return Ref<StorageNamespace> { persistence().privateLocal(sessionID) };
        return Ref<StorageNamespace> { persistence().local(sessionID) };
    }
    Ref<StorageNamespace> createTransientLocalStorageNamespace(SecurityOrigin&, unsigned, PAL::SessionID sessionID) final
    {
        return adoptRef(*new Namespace(StorageType::TransientLocal, sessionID, false));
    }
    RefPtr<StorageNamespace> m_session;
};

}

namespace WebSixStorage {

Ref<StorageNamespaceProvider> createProvider() { return adoptRef(*new Provider); }
void flush() { persistence().write(true); }
void clear() { persistence().clear(); }
void clearPrivate() { persistence().clearPrivate(); }
void setFile(const char* path) { persistence().setFile(path); }

}
