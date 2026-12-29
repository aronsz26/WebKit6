#pragma once

#include "websix_core.h"
#include <wtf/URL.h>

namespace WebCore {
class JSDOMGlobalObject;
class Page;
}

// large scripts are left out: parsing a megabyte of script takes seconds on a phone of 2011 and the page cannot be touched meanwhile. a script is refused
// by its own size and by what the page has already taken. the person can allow a site,
// sign-ins, chats, checks for robots and youtube are allowed from the start
namespace WebSixScriptLimits {

// core thread. true when a script of `bytes` (as far as they are known) must not run on the page, `counted` of them count against the page already
bool refuses(WebCore::Page*, const WTF::URL& firstParty, size_t bytes, size_t counted = 0, const WTF::URL& script = { });
// more of a script is known and counts against its page
// `own` gathers what of it was the site's own, for the way back
void took(WebCore::Page*, size_t bytes, const WTF::URL& script = { }, size_t* own = nullptr);
void gaveBack(WebCore::Page*, size_t bytes, size_t own);
// a script has arrived whole, written to the log when WEBSIX_SCRIPT_TRACE is set
void ran(WebCore::Page*, const WTF::URL& script, size_t bytes);
// the skipped script, for the count in the menu and the log
void skipped(WebCore::Page*, const WTF::URL& script, size_t bytes);
// the page asks once more for a script it did not get. google does every second
bool refusedBefore(WebCore::Page*, const WTF::URL& script);
// a small script that does the work of a large one, null when there is none or the page gets the large one
const char* standIn(WebCore::Page*, const WTF::URL& firstParty, const WTF::URL& script);
// the main frame began to load something else
void reset(websix_core&);
// the page has loaded: puts in the pictures a skipped script would have loaded
void fillPictures(websix_core&);
// ends a script that keeps the page for longer than the time limit. once, after the vm exists
void installTimeLimit();
// asks for the script that runs right now
bool endsNow();
// webassembly of a page nobody has touched yet gets some seconds in all, however it cuts them up. rottentomatoes.com looks for robots with it for a minute.
// `seconds` were worked in a call that is over, `running` in the one that is not
void wasmWorked(WebCore::JSDOMGlobalObject*, double seconds);
bool wasmIsOver(WebCore::JSDOMGlobalObject*, double running);
// the page has loaded: when its own framework gives up over an error, all that is left is one line of text. what the server had sent was the whole
// page, so it comes again without scripts
void noteGivenUp(websix_core&);
// with every pass while the page loads: did the server send content, before the scripts make it their own
void noteContent(websix_core&);
// the page has loaded: looks a moment later whether anything is on it, for websix_core_empty_page
void noteEmptyPage(websix_core&);

// the private session is over
void forgetPrivate();

// a new tab stands behind what the core thread does, a script that is over its time ends then
void tabWaits(bool);

}
