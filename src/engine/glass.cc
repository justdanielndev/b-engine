#include "engine/glass.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "engine/engine.h"
#include "engine/tab.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace engine {
namespace {

constexpr int kWide = 96;
constexpr int kDark = 72;
constexpr double kLeast = 0.25;
constexpr double kGood = 0.66;
constexpr double kPoor = 0.5;
constexpr base::TimeDelta kWaits[] = {
    base::Milliseconds(60), base::Milliseconds(700), base::Seconds(2),
    base::Seconds(6)};

}

void Glass::Set(content::WebContents* contents, double clear) {
  const int alpha =
      static_cast<int>(std::lround(255 * (1 - std::clamp(clear, 0., .9))));
  if (alpha == 255 && !FromWebContents(contents)) {
    return;
  }
  CreateForWebContents(contents);
  Glass* glass = FromWebContents(contents);
  glass->wanted_ = alpha < 255;
  contents->SetPageBaseBackgroundColor(
      glass->wanted_ ? std::optional(SkColorSetA(SK_ColorWHITE, alpha))
                     : std::nullopt);
  glass->Stir(true);
  glass->Show();
}

bool Glass::Is(content::WebContents* contents) {
  const Glass* glass = FromWebContents(contents);
  return glass && glass->on_;
}

Glass::Glass(content::WebContents* contents)
    : content::WebContentsObserver(contents),
      content::WebContentsUserData<Glass>(*contents) {}

Glass::~Glass() = default;

int Glass::Alpha() {
  const int alpha =
      SkColorGetA(web_contents()->GetBackgroundColor().value_or(SK_ColorWHITE));
  return wanted_ && alpha ? alpha : 255;
}

void Glass::Stir(bool fresh) {
  fresh_ |= fresh;
  step_ = 0;
  Wait();
}

void Glass::Wait() {
  if (wanted_ && step_ < std::size(kWaits)) {
    again_.Start(FROM_HERE, kWaits[step_++],
                 base::BindOnce(&Glass::Look, base::Unretained(this)));
  }
}

void Glass::Look() {
  content::RenderWidgetHostView* view =
      web_contents()->GetRenderWidgetHostView();
  const int alpha = Alpha();
  const gfx::Size size = view ? view->GetVisibleViewportSize() : gfx::Size();
  if (alpha == 255 || size.IsEmpty() ||
      web_contents()->GetVisibility() != content::Visibility::VISIBLE ||
      !web_contents()->CompletedFirstVisuallyNonEmptyPaint()) {
    Show();
    Wait();
    return;
  }
  base::AutoReset<bool> raw(&content::g_copies_raw, true);
  view->CopyFromSurface(
      gfx::Rect(),
      gfx::Size(kWide, std::clamp(kWide * size.height() / size.width(), 8, 384)),
      base::Seconds(2),
      base::BindOnce(
          [](base::WeakPtr<Glass> self, int alpha,
             const content::CopyFromSurfaceResult& copied) {
            if (!self) {
              return;
            }
            if (copied.has_value() && !copied->bitmap.drawsNothing() &&
                self->Alpha() == alpha) {
              self->Found(copied->bitmap, alpha);
            }
            self->Wait();
          },
          weak_.GetWeakPtr(), alpha));
}

void Glass::Found(const SkBitmap& picture, int alpha) {
  double clear = 0;
  double dark = 0;
  for (int y = 0; y < picture.height(); ++y) {
    for (int x = 0; x < picture.width(); ++x) {
      const SkColor color = picture.getColor(x, y);
      const double part = std::min(
          1., static_cast<double>(255 - SkColorGetA(color)) / (255 - alpha));
      clear += part;
      if (std::max({SkColorGetR(color), SkColorGetG(color),
                    SkColorGetB(color)}) <= kDark) {
        dark += 1 - part;
      }
    }
  }
  const double share = clear + dark > 0 ? clear / (clear + dark) : 0;
  const bool enough =
      clear >= kLeast * picture.width() * picture.height();
  if (enough && share >= kGood) {
    good_ = true;
    poor_ = 0;
  } else if (fresh_ || !enough || share < kPoor) {
    if (fresh_ || ++poor_ > 1) {
      good_ = false;
    }
  } else {
    poor_ = 0;
  }
  fresh_ = false;
  Show();
}

void Glass::Show() {
  const bool on = web_contents()->CompletedFirstVisuallyNonEmptyPaint()
                      ? good_ && Alpha() < 255
                      : on_;
  good_ = on;
  if (content::RenderWidgetHostView* view =
          web_contents()->GetRenderWidgetHostView()) {
    view->SetClear(on);
  }
  if (std::exchange(on_, on) != on) {
    if (Tab* tab = Tab::Find(Tab::IdOf(web_contents()))) {
      tab->Changed(EngineColor);
    }
  }
}

void Glass::RenderFrameHostChanged(content::RenderFrameHost* old_host,
                                   content::RenderFrameHost* new_host) {
  if (new_host->IsInPrimaryMainFrame()) {
    Show();
  }
}

void Glass::DidFirstVisuallyNonEmptyPaint() {
  Stir(true);
}

void Glass::DidStopLoading() {
  Stir(false);
}

void Glass::OnBackgroundColorChanged() {
  Show();
  Stir(false);
}

void Glass::DidGetUserInteraction(const blink::WebInputEvent& event) {
  Stir(false);
}

void Glass::OnVisibilityChanged(content::Visibility visibility) {
  if (visibility == content::Visibility::VISIBLE) {
    Show();
    Stir(false);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Glass);

}

void EngineGlass(EngineTab tab, double clear) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  engine::Tab* found = engine::Tab::Find(tab);
  if (found && std::isfinite(clear)) {
    engine::Glass::Set(found->web_contents(), clear);
  }
}
