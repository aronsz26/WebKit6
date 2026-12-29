#pragma once

#include <wtf/URL.h>

namespace WebCore {
class LocalFrame;
}

// user scripts of the Tampermonkey format (core/websix_userscript.c): the library is a directory of .user.js files that the interface keeps,
// the core reads it on the first page after a change and runs the scripts whose rules fit the address of a main frame
namespace WebSixUserscripts {

// the window object of the main world of a frame was made: the scripts that fit its address are run, those that asked for document-start at once and
// the others when the document is parsed. a script with no grant (or "@grant none") runs in the world of the page, one with grants runs in a
// world of its own that holds the GM_* functions and sees the document but none of the variables of the page
void inject(WebCore::LocalFrame&);

// a main frame navigation to a .user.js address is stopped and queued for the interface to offer it as an install. returns whether it was queued
bool offer(const WTF::URL&);

}
