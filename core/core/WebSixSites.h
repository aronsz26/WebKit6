#pragma once

#include "websix_core.h"
#include "websix_sitegrants.h"
#include <string>

// what the person decided for each site, one table per kind (see websix_site_kind): geolocation and
// notifications of an origin, the blocker pause for a host. shared by the tabs and read from the core thread
// and the interface, so each access takes the module lock
namespace WebSixSites {

// the file of a kind, read at once. an empty path keeps the table in memory
void setFile(websix_site_kind, const std::string& path);

websix_grant get(websix_site_kind, const std::string& key);
// the grant of the host or of the nearest parent of it that has one, never of the bare last label
websix_grant getForHost(websix_site_kind, const std::string& host);
// stores and saves the decision. in the private session nothing is stored, the site asks again, and false comes back
bool remember(websix_site_kind, const std::string& key, websix_grant);

}
