#include "third_party/blink/public/web/web_still.h"

#include "base/no_destructor.h"
#include "cc/trees/image_animation_controller.h"
#include "cc/trees/layer_tree_host.h"
#include "third_party/blink/renderer/core/animation/document_timeline.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/web_frame_widget_impl.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/page/page.h"
#include "third_party/blink/renderer/core/page/still.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_set.h"
#include "third_party/blink/renderer/platform/heap/disallow_new_wrapper.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"

namespace blink {

namespace {

HeapHashSet<WeakMember<Page>>& StillPages() {
  using Holder = DisallowNewWrapper<HeapHashSet<WeakMember<Page>>>;
  static base::NoDestructor<Persistent<Holder>> pages(
      MakeGarbageCollected<Holder>());
  return (*pages)->Value();
}

}

bool IsStill(ExecutionContext* context) {
  auto* window = DynamicTo<LocalDOMWindow>(context);
  return window && window->GetFrame() &&
         StillPages().Contains(window->GetFrame()->GetPage());
}

void HoldStill(WebLocalFrame* frame, bool on) {
  LocalFrame* local = To<WebLocalFrameImpl>(frame)->GetFrame();
  if (!local || !local->GetPage() || !local->GetDocument()) {
    return;
  }
  local->GetDocument()->Timeline().SetPlaybackRate(on ? 0 : 1);
  StillMedia(local->GetDocument(), on);
  if (WebFrameWidgetImpl* widget =
          WebLocalFrameImpl::FromFrame(local->LocalFrameRoot())
              ->FrameWidgetImpl()) {
    if (cc::LayerTreeHost* host = widget->LayerTreeHostForTesting()) {
      cc::HoldPictures(host->GetId(), on);
    }
  }
  if (on) {
    StillPages().insert(local->GetPage());
  } else {
    StillPages().erase(local->GetPage());
  }
  local->GetPage()->SetPaused(on);
}

}
