#include "engine/tools.h"

#include <optional>
#include <string_view>
#include <utility>

#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "engine/addons_inside.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "engine/quiet.h"
#include "engine/tab.h"
#include "ui/base/window_open_disposition.h"
#include "ui/gfx/color_utils.h"
#include "url/gurl.h"

namespace engine {
namespace {

constexpr size_t kHeld = 4 << 20;
constexpr size_t kChunk = 32 << 20;
constexpr size_t kPortion = 192 << 10;
constexpr size_t kEach = 200;
constexpr SkColor kGround = SkColorSetRGB(0x1c, 0x1c, 0x1d);
constexpr float kLight = .6f;
constexpr float kDeep = .07f;

int g_stages = 0;

std::string Written(SkColor color) {
  return base::StringPrintf("%02x%02x%02x", SkColorGetR(color),
                            SkColorGetG(color), SkColorGetB(color));
}

std::string KeyOf(std::string_view text) {
  constexpr std::string_view kChanged = "{\"method\":\"DOM.attributeModified\",";
  constexpr std::string_view kCount = "{\"method\":\"DOM.childNodeCountUpdated\",";
  const bool changed = text.starts_with(kChanged);
  if (!changed && !text.starts_with(kCount)) {
    return std::string();
  }
  const size_t end = text.find(changed ? "\"value\":" : "\"childNodeCount\":");
  const size_t session = text.rfind("\"sessionId\":");
  if (end == std::string_view::npos) {
    return std::string();
  }
  return base::StrCat({text.substr(0, end),
                       session == std::string_view::npos
                           ? std::string_view()
                           : text.substr(session)});
}

std::optional<base::DictValue>& Preferences() {
  static base::NoDestructor<std::optional<base::DictValue>> preferences;
  return *preferences;
}

base::FilePath PreferencesFile() {
  return Folder().Append("Tools.json");
}

scoped_refptr<base::SequencedTaskRunner> Disk() {
  static base::NoDestructor<scoped_refptr<base::SequencedTaskRunner>> disk(
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN}));
  return *disk;
}

base::DictValue ReadPreferences() {
  std::string text;
  if (const auto kept = ReadPlain(PreferencesFile(), 16 << 20)) {
    text = std::string(base::as_string_view(*kept));
  }
  return base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC)
      .value_or(base::DictValue());
}

void WritePreferences() {
  if (std::optional<std::string> text = base::WriteJson(*Preferences())) {
    Disk()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](const std::string& text) {
              base::ImportantFileWriter::WriteFileAtomically(PreferencesFile(),
                                                             text);
            },
            *std::move(text)));
  }
}

}

class Tools::Page : public content::WebContentsObserver {
 public:
  Page(content::WebContents* page, Tools* tools)
      : content::WebContentsObserver(page), tools_(tools) {}

  void OnBackgroundColorChanged() override { tools_->Paint(); }

  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override {
    tools_->Unstage();
  }

  void DidToggleFullscreenModeForTab(bool entered, bool resizes) override {
    if (entered) {
      tools_->Unstage();
    }
  }

 private:
  const raw_ptr<Tools> tools_;
};

Tools* Tools::For(content::WebContents* page) {
  Tools* open = nullptr;
  Tab::ForEach(base::BindRepeating(
      [](content::WebContents* page, Tools** open,
         content::WebContents* contents) {
        Tools* tools = Tools::FromWebContents(contents);
        if (tools && tools->page_.get() == page) {
          *open = tools;
        }
      },
      page, &open));
  return open;
}

void Tools::Close(content::WebContents* page) {
  if (Tools* open = For(page)) {
    Tab::CloseAndTell(Tab::IdOf(open->web_contents()));
  }
}

void Tools::Unstage(content::WebContents* page) {
  if (Tools* open = For(page)) {
    open->Unstage();
  }
}

const Tools* Tools::Around(content::WebContents* contents) {
  if (const Tools* tools = Tools::FromWebContents(contents)) {
    return tools;
  }
  const Tools* found = nullptr;
  const EngineTab id = g_stages ? Tab::IdOf(contents) : 0;
  if (id) {
    Tab::ForEach(base::BindRepeating(
        [](EngineTab id, const Tools** found, content::WebContents* one) {
          const Tools* tools = Tools::FromWebContents(one);
          if (tools && tools->stage_ == id) {
            *found = tools;
          }
        },
        id, &found));
  }
  return found;
}

EngineTab Tools::Open(content::WebContents* page, int x, int y) {
  if (Tools::FromWebContents(page)) {
    return 0;
  }
  Tools* open = For(page);
  if (open) {
    if (open->host_ && x >= 0 && y >= 0) {
      open->host_->InspectElement(page->GetPrimaryMainFrame(), x, y);
    }
    return Tab::IdOf(open->web_contents());
  }
  Quiet::Begin(page);
  const EngineTab id = Tab::Open(page->GetBrowserContext());
  content::WebContents* contents = Tab::Find(id)->web_contents();
  Tools::CreateForWebContents(contents, page, x, y);
  UnwatchTab(contents);
  contents->GetController().LoadURLWithParams(
      content::NavigationController::LoadURLParams(GURL(base::StrCat(
          {"https://", kToolsHost, "/devtools_app.html?targetType=tab"}))));
  return id;
}

Tools::Tools(content::WebContents* contents,
             content::WebContents* page,
             int x,
             int y)
    : content::WebContentsObserver(contents),
      content::WebContentsUserData<Tools>(*contents),
      page_(page->GetWeakPtr()),
      watch_(std::make_unique<Page>(page, this)),
      x_(x),
      y_(y) {
  Paint();
}

Tools::~Tools() = default;

void Tools::PrimaryMainFrameRenderProcessGone(
    base::TerminationStatus status) {
  ready_ = false;
  Leave();
}

void Tools::WebContentsDestroyed() {
  ready_ = false;
  Unstage();
  if (page_) {
    Quiet::End(page_.get());
  }
  watch_.reset();
  weak_.InvalidateWeakPtrs();
  frontend_.reset();
  if (host_) {
    std::exchange(host_, nullptr)->DetachClient(this);
  }
}

void Tools::Attach() {
  if (!page_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&EngineClose, Tab::IdOf(web_contents())));
    return;
  }
  if (host_) {
    return;
  }
  host_ = content::DevToolsAgentHost::GetOrCreateForTab(page_.get());
  host_->AttachClient(this);
  if (x_ >= 0 && y_ >= 0) {
    host_->InspectElement(page_->GetPrimaryMainFrame(), x_, y_);
    x_ = y_ = -1;
  }
}

void Tools::Call(const std::string& method,
                 base::Value first,
                 base::Value second) {
  content::RenderFrameHost* frame = web_contents()->GetPrimaryMainFrame();
  frame->AllowInjectingJavaScript();
  base::ListValue arguments;
  if (!first.is_none()) {
    arguments.Append(std::move(first));
    if (!second.is_none()) {
      arguments.Append(std::move(second));
    }
  }
  frame->ExecuteJavaScriptMethod(u"DevToolsAPI", base::ASCIIToUTF16(method),
                                 std::move(arguments), base::NullCallback());
}

void Tools::Color(uint32_t color) {
  told_ = color == 0xffffffff
              ? std::nullopt
              : std::optional<SkColor>(SkColorSetA(color, SK_AlphaOPAQUE));
  Paint();
}

void Tools::Corner(int radius) {
  corner_ = radius;
  if (ready_) {
    Call("corner", base::Value(corner_));
  }
}

content::WebContents* Tools::Stage(
    std::unique_ptr<content::WebContents> contents) {
  if (stage_ || !page_) {
    return nullptr;
  }
  content::WebContents* stage = contents.get();
  self_ = Tab::IdOf(web_contents());
  seen_ = Tab::IdOf(page_.get());
  stage_ = Tab::Adopt(std::move(contents));
  UnwatchTab(stage);
  ++g_stages;
  placed_ = gfx::Rect();
  stage->SetPageBaseBackgroundColor(ground_);
  stage->OnWebPreferencesChanged();
  Host().stage(self_, seen_, stage_);
  return stage_ ? stage : nullptr;
}

void Tools::Unstage() {
  const EngineTab stage = std::exchange(stage_, 0);
  if (!stage) {
    return;
  }
  --g_stages;
  Host().stage(self_, seen_, 0);
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&Tab::Close, stage));
  if (ready_) {
    Call("unstaged");
  }
}

void Tools::Leave() {
  if (!stage_) {
    return;
  }
  Unstage();
  if (host_) {
    std::exchange(host_, nullptr)->DetachClient(this);
  }
}

void Tools::Place(const base::ListValue& bounds) {
  Tab* stage = stage_ ? Tab::Find(stage_) : nullptr;
  if (!stage || bounds.size() != 4) {
    return;
  }
  gfx::Rect wanted(bounds[0].GetIfInt().value_or(0),
                   bounds[1].GetIfInt().value_or(0),
                   bounds[2].GetIfInt().value_or(0),
                   bounds[3].GetIfInt().value_or(0));
  wanted.Intersect(
      gfx::Rect(stage->web_contents()->GetContainerBounds().size()));
  if (wanted.IsEmpty() || std::exchange(placed_, wanted) == wanted) {
    return;
  }
  Host().place(seen_, wanted.x(), wanted.y(), wanted.width(), wanted.height());
}

void Tools::Tell(std::string_view text) {
  if (ready_ && !Secret()) {
    Call("told", base::Value(text));
  }
}

SkColor Tools::Ground() const {
  SkColor color = told_.value_or(kGround);
  if (!told_ && page_) {
    const std::optional<SkColor> own = page_->GetBackgroundColor();
    const bool empty = page_->GetLastCommittedURL().is_empty() ||
                       page_->GetLastCommittedURL().IsAboutBlank();
    if (own && !(empty && *own == SK_ColorWHITE)) {
      color = color_utils::GetResultingPaintColor(*own, SK_ColorWHITE);
    }
  }
  if (color_utils::GetRelativeLuminance(color) >= kLight) {
    return color;
  }
  while (color_utils::GetRelativeLuminance(color) > kDeep) {
    color = color_utils::AlphaBlend(SK_ColorBLACK, color, .04f);
  }
  return color;
}

void Tools::Paint() {
  const SkColor ground = Ground();
  if (ground == ground_) {
    return;
  }
  ground_ = ground;
  Tab* stage = stage_ ? Tab::Find(stage_) : nullptr;
  web_contents()->SetPageBaseBackgroundColor(ground);
  if (stage) {
    stage->web_contents()->SetPageBaseBackgroundColor(ground);
  }
  const bool dark = color_utils::GetRelativeLuminance(ground) < kLight;
  if (std::exchange(dark_, dark) != dark) {
    web_contents()->OnWebPreferencesChanged();
    if (stage) {
      stage->web_contents()->OnWebPreferencesChanged();
    }
  }
  if (ready_) {
    Call("ground", base::Value(Written(ground)));
  }
}

bool Tools::Secret() {
  return web_contents()->GetBrowserContext()->IsOffTheRecord();
}

void Tools::Refuse(const std::string& asked) {
  std::optional<base::DictValue> message =
      base::JSONReader::ReadDict(asked, base::JSON_PARSE_RFC);
  if (!message) {
    return;
  }
  base::DictValue answer;
  answer.Set("id", message->FindInt("id").value_or(0));
  if (const std::string* session = message->FindString("sessionId")) {
    answer.Set("sessionId", *session);
  }
  answer.Set("error", base::DictValue()
                          .Set("code", -32000)
                          .Set("message", "Not in a private window"));
  DispatchProtocolMessage(host_.get(),
                          base::as_byte_span(*base::WriteJson(answer)));
}

void Tools::Acknowledge(int id, base::Value value) {
  if (id) {
    Call("embedderMessageAck", base::Value(id), std::move(value));
  }
}

void Tools::SendPreferences(int id, base::DictValue preferences) {
  if (!Preferences()) {
    Preferences() = std::move(preferences);
  }
  Acknowledge(id, base::Value(Preferences()->Clone()));
}

void Tools::Heard(base::DictValue message) {
  const std::string* method = message.FindString("method");
  const int id = message.FindInt("id").value_or(0);
  base::ListValue none;
  base::ListValue* params = message.FindList("params");
  if (!method) {
    return;
  }
  if (!params) {
    params = &none;
  }
  auto text = [&](size_t i) -> const std::string* {
    return i < params->size() ? (*params)[i].GetIfString() : nullptr;
  };
  if (*method == "dispatchProtocolMessage") {
    if (host_ && text(0)) {
      if (Secret() && text(0)->find("\"Debugger.setCourseRecording\"") !=
                          std::string::npos) {
        Refuse(*text(0));
        return;
      }
      host_->DispatchProtocolMessage(this, base::as_byte_span(*text(0)));
    }
    return;
  }
  if (*method == "took") {
    taking_ = false;
    Send();
    return;
  }
  if (*method == "getPreferences") {
    if (Preferences()) {
      SendPreferences(id, {});
    } else {
      Disk()->PostTaskAndReplyWithResult(
          FROM_HERE, base::BindOnce(&ReadPreferences),
          base::BindOnce(&Tools::SendPreferences, weak_.GetWeakPtr(), id));
    }
    return;
  }
  if (*method == "loadNetworkResource") {
    Acknowledge(id, base::Value(base::DictValue().Set("statusCode", 404)));
    return;
  }
  if (*method == "loadCompleted") {
    Call("setUseSoftMenu", base::Value(true));
  } else if (*method == "setPreference") {
    if (Preferences() && text(0) && text(1) && !Secret()) {
      Preferences()->Set(*text(0), *text(1));
      WritePreferences();
    }
  } else if (*method == "removePreference") {
    if (Preferences() && text(0) && !Secret()) {
      Preferences()->Remove(*text(0));
      WritePreferences();
    }
  } else if (*method == "requestFileSystems") {
    Call("fileSystemsLoaded", base::Value(base::ListValue()));
  } else if (*method == "reattach") {
    if (host_) {
      host_->DetachClient(this);
      host_->AttachClient(this);
    }
  } else if (*method == "openInNewTab") {
    const GURL url(text(0) ? *text(0) : std::string());
    if (url.is_valid() && url.SchemeIsHTTPOrHTTPS()) {
      content::OpenURLParams open(
          url, content::Referrer(), WindowOpenDisposition::kNewForegroundTab,
          ui::PAGE_TRANSITION_LINK, false);
      open.user_gesture = true;
      web_contents()->OpenURL(open, {});
    }
  } else if (*method == "getHostConfig") {
    ready_ = true;
    Acknowledge(
        id, base::Value(base::DictValue()
                            .Set("ground", Written(ground_))
                            .Set("corner", corner_)));
    return;
  } else if (*method == "place") {
    Place(*params);
  } else if (*method == "unstage") {
    Unstage();
  } else if (*method == "ask") {
    if (text(0) && Host().asked && !Secret()) {
      Host().asked(Tab::IdOf(web_contents()), Text(*text(0)));
    }
  } else if (*method == "still") {
    Quiet* quiet = page_ ? Quiet::FromWebContents(page_.get()) : nullptr;
    if (quiet && !params->empty()) {
      quiet->Still((*params)[0].GetIfBool().value_or(false));
    }
  } else if (*method == "closeWindow") {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&Tab::CloseAndTell, Tab::IdOf(web_contents())));
    return;
  }
  Acknowledge(id, base::Value(base::DictValue()));
}

void Tools::ReadyToCommitNavigation(content::NavigationHandle* handle) {
  if (!handle->IsInPrimaryMainFrame()) {
    return;
  }
  ready_ = false;
  Leave();
  frontend_.reset();
  waiting_.clear();
  size_ = 0;
  Release();
  latest_.clear();
  taking_ = false;
  if (handle->GetURL().host() == kToolsHost) {
    frontend_ = content::DevToolsFrontendHost::Create(
        handle->GetRenderFrameHost(),
        base::BindRepeating(&Tools::Heard, base::Unretained(this)));
  } else if (host_) {
    host_->DetachClient(this);
    host_.reset();
  }
}

void Tools::PrimaryMainDocumentElementAvailable() {
  if (frontend_) {
    Attach();
  }
}

void Tools::DispatchProtocolMessage(content::DevToolsAgentHost* host,
                                    base::span<const uint8_t> message) {
  const std::string_view text = base::as_string_view(message);
  if (text.size() < kChunk) {
    const std::string key = KeyOf(text);
    if (!key.empty()) {
      const size_t at = sent_ + waiting_.size();
      const auto [found, fresh] = latest_.try_emplace(key, at);
      if (!fresh) {
        std::string& old = waiting_[found->second - sent_];
        size_ -= old.size();
        std::string().swap(old);
        found->second = at;
      }
    }
    waiting_.emplace_back(text);
    size_ += text.size();
    if (!taking_) {
      Send();
    }
    return;
  }
  while (!waiting_.empty()) {
    Send();
  }
  for (size_t at = 0; at < text.size(); at += kChunk) {
    Call("dispatchMessageChunk", base::Value(text.substr(at, kChunk)),
         at ? base::Value() : base::Value(static_cast<int>(text.size())));
  }
}

void Tools::Send() {
  base::ListValue all;
  size_t size = 0;
  while (!waiting_.empty() && size < kPortion) {
    std::string one = std::move(waiting_.front());
    waiting_.pop_front();
    size_ -= one.size();
    ++sent_;
    if (const std::string key = KeyOf(one); !key.empty()) {
      latest_.erase(key);
    }
    if (!one.empty()) {
      size += one.size() + kEach;
      all.Append(std::move(one));
    }
  }
  if (!all.empty()) {
    taking_ = true;
    Call("dispatchMessages", base::Value(std::move(all)));
  }
  if (size_ < kHeld / 2) {
    Release();
  }
}

void Tools::WhenReady(base::OnceClosure done) {
  if (size_ < kHeld) {
    std::move(done).Run();
    return;
  }
  held_.push_back(std::move(done));
  if (!late_.IsRunning()) {
    late_.Start(FROM_HERE, base::Seconds(1), this, &Tools::Release);
  }
}

void Tools::Release() {
  late_.Stop();
  for (base::OnceClosure& one : std::exchange(held_, {})) {
    std::move(one).Run();
  }
}

void Tools::AgentHostClosed(content::DevToolsAgentHost* host) {
  host_.reset();
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&Tab::CloseAndTell, Tab::IdOf(web_contents())));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(Tools);

}
