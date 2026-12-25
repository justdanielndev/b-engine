#include "engine/snap.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/barrier_callback.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/hash/hash.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "engine/capture.h"
#include "engine/fields.mojom.h"
#include "engine/host.h"
#include "engine/shield.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr base::TimeDelta kLongest = base::Seconds(3);
constexpr int kTile = 32;
constexpr int kMostWide = 4096;
constexpr float kEdge = 2;

struct Seen {
  bool secret = true;
  std::vector<gfx::Rect> covers;
  std::optional<gfx::PointF> at;
};

class Before : public content::WebContentsUserData<Before> {
 public:
  double Change(const GURL& url, const SkBitmap& now) {
    std::vector<size_t> tiles;
    for (int top = 0; top < now.height(); top += kTile) {
      for (int left = 0; left < now.width(); left += kTile) {
        size_t hash = 0;
        const int wide = std::min(kTile, now.width() - left);
        for (int row = top; row < std::min(top + kTile, now.height()); ++row) {
          hash = base::HashCombine(
              hash, base::FastHash(base::as_bytes(base::span(
                        UNSAFE_BUFFERS(base::span(now.getAddr32(left, row),
                                                  static_cast<size_t>(
                                                      wide)))))));
        }
        tiles.push_back(hash);
      }
    }
    double changed = 1;
    if (url == url_ && tiles.size() == tiles_.size() && !tiles.empty()) {
      size_t other = 0;
      for (size_t i = 0; i < tiles.size(); ++i) {
        other += tiles[i] != tiles_[i];
      }
      changed = static_cast<double>(other) / tiles.size();
    }
    next_ = std::move(tiles);
    next_url_ = url;
    return changed;
  }

  void Keep() {
    tiles_ = std::move(next_);
    url_ = next_url_;
  }

 private:
  friend class content::WebContentsUserData<Before>;

  explicit Before(content::WebContents* contents)
      : content::WebContentsUserData<Before>(*contents) {}

  std::vector<size_t> tiles_;
  std::vector<size_t> next_;
  GURL url_;
  GURL next_url_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(Before);

class Taking : public base::RefCounted<Taking> {
 public:
  Taking(content::WebContents* contents,
         EngineTab tab,
         int width,
         double least,
         void* context,
         EngineSnapDone done)
      : contents_(contents->GetWeakPtr()),
        page_(contents->GetPrimaryMainFrame()->GetWeakDocumentPtr()),
        tab_(tab),
        width_(std::min(width, kMostWide)),
        least_(least),
        context_(context),
        done_(done) {}

  void Start() {
    late_.Start(FROM_HERE, kLongest,
                base::BindOnce(&Taking::End, this, "late"));
    Look(base::BindOnce(&Taking::Copy, this));
  }

 private:
  friend class base::RefCounted<Taking>;
  ~Taking() = default;

  std::string_view Refusal() const {
    content::RenderFrameHost* page = page_.AsRenderFrameHostIfValid();
    if (!contents_ || !page || !page->IsInPrimaryMainFrame()) {
      return "gone";
    }
    if (contents_->GetBrowserContext()->IsOffTheRecord()) {
      return "private";
    }
    const Tab* tab = Tab::Find(tab_);
    if (!tab || tab->locked()) {
      return "locked";
    }
    if (Shield::HasInside(page, "capture")) {
      return "shield";
    }
    if (!page->GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
      return "other";
    }
    if (contents_->GetVisibility() != content::Visibility::VISIBLE) {
      return "hidden";
    }
    if (contents_->IsLoading()) {
      return "loading";
    }
    if (Capturing(tab_)) {
      return "call";
    }
    if (contents_->HasActiveEffectivelyFullscreenVideo()) {
      return "film";
    }
    return {};
  }

  void Look(base::OnceClosure next) {
    if (const std::string_view why = Refusal(); !why.empty()) {
      End(why);
      return;
    }
    std::vector<content::RenderFrameHost*> frames;
    contents_->GetPrimaryMainFrame()->ForEachRenderFrameHost(
        [&frames](content::RenderFrameHost* frame) {
          if (frame->IsActive() && frame->IsRenderFrameLive()) {
            frames.push_back(frame);
          }
        });
    const auto each = base::BarrierCallback<Seen>(
        frames.size(),
        base::BindOnce(&Taking::Looked, this, std::move(next)));
    for (content::RenderFrameHost* frame : frames) {
      mojo::AssociatedRemote<mojom::Peek> peek;
      frame->GetRemoteAssociatedInterfaces()->GetInterface(&peek);
      mojom::Peek* raw = peek.get();
      raw->Look(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](mojo::AssociatedRemote<mojom::Peek> peek,
                 content::WeakDocumentPtr page,
                 base::OnceCallback<void(Seen)> done, bool secret,
                 const std::vector<gfx::Rect>& covers,
                 const std::optional<gfx::PointF>& at) {
                content::RenderFrameHost* frame =
                    page.AsRenderFrameHostIfValid();
                content::RenderWidgetHostView* view =
                    frame ? frame->GetView() : nullptr;
                Seen seen;
                seen.secret = secret || !view;
                for (gfx::Rect one : covers) {
                  if (view) {
                    one.set_origin(
                        view->TransformPointToRootCoordSpace(one.origin()));
                    seen.covers.push_back(one);
                  }
                }
                if (frame && !frame->GetParentOrOuterDocument()) {
                  seen.at = at;
                }
                std::move(done).Run(std::move(seen));
              },
              std::move(peek), frame->GetWeakDocumentPtr(), each),
          true, std::vector<gfx::Rect>(), std::nullopt));
    }
  }

  void Looked(base::OnceClosure next, std::vector<Seen> all) {
    if (ended_) {
      return;
    }
    for (const Seen& one : all) {
      if (one.secret) {
        End("secret");
        return;
      }
      for (const gfx::Rect& box : one.covers) {
        if (!std::ranges::contains(covers_, box)) {
          covers_.push_back(box);
        }
      }
      if (one.at) {
        at_ = *one.at;
      }
    }
    std::move(next).Run();
  }

  void Copy() {
    content::RenderWidgetHostView* view = contents_->GetRenderWidgetHostView();
    size_ = view ? view->GetVisibleViewportSize() : gfx::Size();
    if (width_ <= 0 || size_.IsEmpty()) {
      End(width_ <= 0 ? "" : "hidden");
      return;
    }
    was_ = at_;
    view->CopyFromSurface(
        gfx::Rect(),
        gfx::Size(width_,
                  std::max(1, width_ * size_.height() / size_.width())),
        kLongest,
        base::BindOnce(
            [](scoped_refptr<Taking> self,
               const content::CopyFromSurfaceResult& copied) {
              if (self->ended_) {
                return;
              }
              if (!copied.has_value() || copied->bitmap.drawsNothing()) {
                self->End("hidden");
                return;
              }
              self->picture_ = copied->bitmap;
              self->Look(base::BindOnce(&Taking::Give, self));
            },
            base::WrapRefCounted(this)));
  }

  void Give() {
    if (at_ != was_) {
      End("moving");
      return;
    }
    SkBitmap clean;
    if (!clean.tryAllocPixels(SkImageInfo::MakeN32(
            picture_.width(), picture_.height(), kOpaque_SkAlphaType))) {
      End("late");
      return;
    }
    SkCanvas canvas(clean);
    canvas.drawImage(picture_.asImage(), 0, 0);
    const float scale = static_cast<float>(picture_.width()) / size_.width();
    SkPaint paint;
    paint.setColor(SK_ColorGRAY);
    for (const gfx::Rect& one : covers_) {
      canvas.drawRect(
          SkRect::MakeXYWH(one.x() * scale, one.y() * scale,
                           one.width() * scale, one.height() * scale)
              .makeOutset(kEdge, kEdge),
          paint);
    }
    picture_ = SkBitmap();
    Before* before = Before::GetOrCreateForWebContents(contents_.get());
    const double changed =
        before->Change(contents_->GetLastCommittedURL(), clean);
    if (changed < least_) {
      End("same");
      return;
    }
    before->Keep();
    ended_ = true;
    late_.Stop();
    const std::string about =
        base::WriteJson(base::DictValue()
                            .Set("x", at_.x())
                            .Set("y", at_.y())
                            .Set("covered", static_cast<int>(covers_.size()))
                            .Set("changed", changed))
            .value_or(std::string());
    GiveSnap(context_, done_, clean, about);
  }

  void End(std::string_view why) {
    if (!std::exchange(ended_, true)) {
      late_.Stop();
      picture_ = SkBitmap();
      done_(context_, nullptr, Text(why));
    }
  }

  const base::WeakPtr<content::WebContents> contents_;
  const content::WeakDocumentPtr page_;
  const EngineTab tab_;
  const int width_;
  const double least_;
  const raw_ptr<void> context_;
  const EngineSnapDone done_;
  bool ended_ = false;
  std::vector<gfx::Rect> covers_;
  gfx::PointF at_;
  gfx::PointF was_;
  gfx::Size size_;
  SkBitmap picture_;
  base::OneShotTimer late_;
};

}

void Snap(content::WebContents* contents,
          EngineTab tab,
          int width,
          double least,
          void* context,
          EngineSnapDone done) {
  base::MakeRefCounted<Taking>(contents, tab, width, least, context, done)
      ->Start();
}

}

void EngineSnap(EngineTab tab,
                int32_t width,
                double changed,
                void* context,
                EngineSnapDone done) {
  engine::Tab* found = engine::Tab::Find(tab);
  if (!found) {
    done(context, nullptr, engine::Text("gone"));
    return;
  }
  engine::Snap(found->web_contents(), tab, width, changed, context, done);
}
