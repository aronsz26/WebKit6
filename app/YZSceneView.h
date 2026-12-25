#import <UIKit/UIKit.h>
#include "yozora_core.h"

/* renderInContext: of a layer with the tiles of a page in it. Core Animation leaves out a layer that shows an IOSurface */
void YZRenderLayer(CALayer *layer, CGContextRef context);

@interface YZSceneView : UIView {
    yozora_scene *_scene;
    NSMutableDictionary *_nodes;
    /* the nodes of _scene in the order of its layers, held by _nodes. NULL when the scene was not shown whole */
    void **_row;
    CGFloat _rowScale;
    /* where in the row the parent of each stands, -1 without one */
    int *_up;
    /* where scrollWithCore: put the layers of _scene */
    yozora_scroll_state _scroll;
    BOOL _placed;
}
- (void)showScene:(yozora_scene *)scene;
- (void)scrollWithCore:(yozora_core *)core;
- (void)clearScene;
/* the layer that carries the tiles of the scene layer with this id, nil when there is none. a picture put
   into it lies over that layer's tiles and under the layers above */
- (CALayer *)contentsLayerForLayerID:(uint64_t)identifier;
@end
