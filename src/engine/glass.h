#ifndef ENGINE_GLASS_H_
#define ENGINE_GLASS_H_

#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

class SkBitmap;

namespace engine {

class Glass : public content::WebContentsObserver,
              public content::WebContentsUserData<Glass> {
 public:
  static void Set(content::WebContents* contents, double clear);
  static bool Is(content::WebContents* contents);

  ~Glass() override;

 private:
  friend class content::WebContentsUserData<Glass>;

  explicit Glass(content::WebContents* contents);

  int Alpha();
  void Stir(bool fresh);
  void Wait();
  void Look();
  void Found(const SkBitmap& picture, int alpha);
  void Show();

  void RenderFrameHostChanged(content::RenderFrameHost* old_host,
                              content::RenderFrameHost* new_host) override;
  void DidFirstVisuallyNonEmptyPaint() override;
  void DidStopLoading() override;
  void OnBackgroundColorChanged() override;
  void DidGetUserInteraction(const blink::WebInputEvent& event) override;
  void OnVisibilityChanged(content::Visibility visibility) override;

  bool wanted_ = false;
  bool good_ = false;
  bool on_ = false;
  bool fresh_ = true;
  int poor_ = 0;
  size_t step_ = 0;
  base::OneShotTimer again_;
  base::WeakPtrFactory<Glass> weak_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}

#endif
