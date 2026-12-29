#include "config.h"
#include "WebSixSites.h"
#include "WebSixPrivateSession.h"
#include "../websix_log.h"
#include <cerrno>
#include <cstring>
#include <pthread.h>

namespace {

constexpr size_t kind_count = 4;
// a person does not decide for more sites than this, the oldest decision goes first
constexpr size_t site_limit = 512;

struct Table {
    const char* header;
    const char* category;
    websix_sitegrants* grants { nullptr };
    std::string path;
};

Table tables[kind_count] = {
    { "webkit6-geolocation 1", "geo", nullptr, { } },
    { "webkit6-notifications 1", "notify", nullptr, { } },
    { "webkit6-adblock-sites 1", "adblock", nullptr, { } },
    { "webkit6-script-sites 1", "script", nullptr, { } },
};

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// with the lock held. the table is made on first use, NULL when memory is out
Table* table_of(websix_site_kind kind)
{
    if (static_cast<int>(kind) < 0 || static_cast<size_t>(kind) >= kind_count)
        return nullptr;
    Table& table = tables[kind];
    if (!table.grants)
        table.grants = websix_sitegrants_create(table.header, site_limit);
    return table.grants ? &table : nullptr;
}

// the origin of a sandboxed frame or a local file is written "null", the same text for every such page, so no
// decision is kept for it
bool usable(const std::string& key)
{
    return !key.empty() && key != "null";
}

void save(Table& table)
{
    if (table.path.empty())
        return;
    if (websix_sitegrants_save(table.grants, table.path.c_str()) != 0)
        websix_log(WEBSIX_LOG_ERROR, table.category, "decisions cannot be saved: %s", std::strerror(errno));
}

}

namespace WebSixSites {

void setFile(websix_site_kind kind, const std::string& path)
{
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        table->path = path;
        if (!path.empty() && websix_sitegrants_load(table->grants, path.c_str()) != 0)
            websix_log(WEBSIX_LOG_ERROR, table->category, "decisions cannot be read: %s", std::strerror(errno));
    }
    pthread_mutex_unlock(&lock);
}

websix_grant get(websix_site_kind kind, const std::string& key)
{
    websix_grant result = WEBSIX_GRANT_NONE;
    if (!usable(key))
        return result;
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind))
        result = websix_sitegrants_get(table->grants, key.c_str());
    pthread_mutex_unlock(&lock);
    return result;
}

websix_grant getForHost(websix_site_kind kind, const std::string& host)
{
    websix_grant result = WEBSIX_GRANT_NONE;
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        size_t at = 0;
        // each suffix that starts at a label, the last label alone is not a site
        while (result == WEBSIX_GRANT_NONE && host.find('.', at) != std::string::npos) {
            result = websix_sitegrants_get(table->grants, host.c_str() + at);
            at = host.find('.', at) + 1;
        }
    }
    pthread_mutex_unlock(&lock);
    return result;
}

bool remember(websix_site_kind kind, const std::string& key, websix_grant grant)
{
    bool stored = false;
    if (WebSixPrivateSession::active() || !usable(key))
        return false;
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        stored = websix_sitegrants_set(table->grants, key.c_str(), grant) == 0;
        if (stored)
            save(*table);
    }
    pthread_mutex_unlock(&lock);
    return stored;
}

}

extern "C" size_t websix_site_count(websix_site_kind kind)
{
    size_t count = 0;
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind))
        count = websix_sitegrants_count(table->grants);
    pthread_mutex_unlock(&lock);
    return count;
}

extern "C" int websix_site_entry(websix_site_kind kind, size_t index, char* key, size_t capacity, int* allowed)
{
    int found = 0;
    if (!key || !capacity)
        return 0;
    key[0] = '\0';
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        // newest first: the list of the interface shows what was decided last at the top
        size_t count = websix_sitegrants_count(table->grants);
        if (index < count) {
            size_t at = count - 1 - index;
            const char* name = websix_sitegrants_key_at(table->grants, at);
            if (name && std::strlen(name) < capacity) {
                std::memcpy(key, name, std::strlen(name) + 1);
                if (allowed)
                    *allowed = websix_sitegrants_grant_at(table->grants, at) == WEBSIX_GRANT_ALLOW ? 1 : 0;
                found = 1;
            }
        }
    }
    pthread_mutex_unlock(&lock);
    return found;
}

extern "C" void websix_site_remove(websix_site_kind kind, const char* key)
{
    if (!key)
        return;
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        if (websix_sitegrants_remove(table->grants, key))
            save(*table);
    }
    pthread_mutex_unlock(&lock);
}

extern "C" void websix_site_clear(websix_site_kind kind)
{
    pthread_mutex_lock(&lock);
    if (Table* table = table_of(kind)) {
        websix_sitegrants_clear(table->grants);
        save(*table);
    }
    pthread_mutex_unlock(&lock);
}
