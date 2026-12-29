#pragma once

#include "websix_core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float axes[4];
    float buttons[17];
} websix_gamepad;

/* installed before the first page, called on the core thread */
void websix_set_gamepad_reader(int (*reader)(const websix_core *, websix_gamepad *));

#ifdef __cplusplus
}
namespace WebCore { class LocalFrame; class DOMWrapperWorld; }
void websix_install_gamepad(WebCore::LocalFrame&, WebCore::DOMWrapperWorld&);
#endif
