#import <UIKit/UIKit.h>
#include "yozora_core.h"

/* icons on the home screen: UIWebClip reads the head of a page out of the web view of the system, which is empty here. core_of answers with
   the page in the place of such a view, NULL when the view has its own. fetches: the icon and the picture for the start are loaded, for a
   clip that is being made */
void YZWebClipStart(yozora_core *(*core_of)(id view), BOOL fetches);
