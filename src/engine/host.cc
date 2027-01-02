#include "engine/host.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/browser_thread.h"
#include "engine/tab.h"

namespace engine {

bool& Asking();

namespace {

constexpr size_t kFileKey = 32;
constexpr uint64_t kRequests = uint64_t{1} << 51;
constexpr ptrdiff_t kMostOpen = 40;
constexpr double kAtOnce = 60;
constexpr double kEachSecond = 10;
constexpr size_t kLongestDetail = 72 << 20;

struct State {
  EngineHost host = {};
  base::FilePath folder;
  std::string languages;
  std::vector<uint8_t> key;
};

struct Question {
  EngineTab tab;
  std::optional<EngineQuestion> kind;
  Answer answer;
  Reply reply;
  std::string site;
  std::string detail;
  Trial trial = {};
};

State& GetState() {
  static base::NoDestructor<State> state;
  return *state;
}

std::set<std::string, std::less<>>& Chords() {
  static base::NoDestructor<std::set<std::string, std::less<>>> all(
      std::initializer_list<std::string>{"q", "w", "t", "n", "shift+w",
                                         "shift+t", "shift+n"});
  return *all;
}

std::map<EngineRequest, Question>& Questions() {
  static base::NoDestructor<std::map<EngineRequest, Question>> questions;
  return *questions;
}

struct Pace {
  double left = kAtOnce;
  base::TimeTicks at = base::TimeTicks::Now();
};

std::map<EngineTab, Pace>& Paces() {
  static base::NoDestructor<std::map<EngineTab, Pace>> all;
  return *all;
}

bool Repeats(EngineTab tab,
             EngineQuestion kind,
             std::string_view site,
             std::string_view detail) {
  const bool single = kind == EngineAskApp || kind == EngineAskHandler ||
                      kind == EngineAskScreen || kind == EngineAskShare;
  const bool same = kind == EngineAskPermission || kind == EngineAskFolder;
  return (single || same) &&
         std::ranges::any_of(Questions(), [&](const auto& one) {
           return one.second.tab == tab && one.second.kind == kind &&
                  (single ||
                   (one.second.site == site && one.second.detail == detail));
         });
}

bool Floods(EngineTab tab) {
  Pace& pace = Paces()[tab];
  const base::TimeTicks now = base::TimeTicks::Now();
  pace.left = std::min(
      kAtOnce, pace.left + (now - pace.at).InSecondsF() * kEachSecond);
  pace.at = now;
  if (pace.left < 1 ||
      std::ranges::count_if(Questions(), [&](const auto& one) {
        return one.second.tab == tab && one.second.kind;
      }) >= kMostOpen) {
    return true;
  }
  --pace.left;
  return false;
}

void Drop(base::FunctionRef<bool(const Question&)> match, bool tell) {
  std::vector<std::pair<EngineRequest, Question>> dropped;
  std::erase_if(Questions(), [&](auto& entry) {
    if (!match(entry.second)) {
      return false;
    }
    dropped.emplace_back(entry.first, std::move(entry.second));
    return true;
  });
  for (auto& [request, question] : dropped) {
    if (tell) {
      Host().dropped(request);
    }
    base::OnceClosure over =
        question.answer ? base::BindOnce(std::move(question.answer), false,
                                         std::string(kLater))
                        : base::BindOnce(std::move(question.reply),
                                         std::vector<uint8_t>(),
                                         std::vector<uint8_t>());
    if (Asking()) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, std::move(over));
    } else {
      std::move(over).Run();
    }
  }
}

}

bool& Asking() {
  static bool asking = false;
  return asking;
}

bool SetHost(const EngineHost* host) {
  if (!host || host->version != ENGINE_VERSION || !host->ready ||
      !host->changed || !host->opened || !host->closed || !host->ask ||
      !host->menu || !host->serve || !host->dropped || !host->notice ||
      !host->unnotice || !host->download || !host->printed ||
      !host->passkey || !host->sign ||
      !host->unlock || !host->visited ||
      !host->said || !host->updated || !host->floated || !host->swiped || !host->play ||
      !host->want || !host->addon || !host->stage || !host->place) {
    return false;
  }
  State& state = GetState();
  state.folder = base::FilePath(View(host->folder));
  state.languages = std::string(View(host->languages));
  if (!state.folder.IsAbsolute() || state.folder.ReferencesParent()) {
    return false;
  }
  if (host->key.length != 0 && host->key.length != kFileKey) {
    return false;
  }
  state.key = Bytes(host->key);
  if (state.languages.empty()) {
    state.languages = "en";
  }
  state.host = *host;
  state.host.folder = {};
  state.host.languages = {};
  state.host.key = {};
  return true;
}

const EngineHost& Host() {
  return GetState().host;
}

const base::FilePath& Folder() {
  return GetState().folder;
}

const std::string& Languages() {
  return GetState().languages;
}

const std::vector<uint8_t>& FileKey() {
  return GetState().key;
}

std::string_view View(EngineText text) {
  if (!text.bytes) {
    return {};
  }
  std::string_view view(text.bytes, text.length);
  return base::IsStringUTF8AllowingNoncharacters(view) ? view
                                                       : std::string_view();
}

std::vector<uint8_t> Bytes(EngineText text) {
  return text.bytes ? base::ToVector(base::as_byte_span(
                          std::string_view(text.bytes, text.length)))
                    : std::vector<uint8_t>();
}

EngineText Text(std::string_view text) {
  return {text.data(), text.size()};
}

bool IsMemory(std::string_view name) {
  constexpr std::string_view kShape = "00000000_0000_0000_0000_000000000000";
  if (name.size() != kShape.size()) {
    return false;
  }
  for (size_t at = 0; at < name.size(); ++at) {
    if (kShape[at] == '_' ? name[at] != '_' : !base::IsHexDigit(name[at])) {
      return false;
    }
  }
  return true;
}

std::string Joined(const std::vector<std::string>& parts) {
  std::string text;
  for (const std::string& part : parts) {
    if (&part != &parts.front()) {
      text += '\0';
    }
    std::ranges::copy_if(part, std::back_inserter(text),
                         [](char one) { return one != '\0'; });
  }
  return text;
}

EngineRequest NextRequest() {
  static EngineRequest next = 1 + base::RandGenerator(kRequests);
  return next++;
}

EngineRequest Ask(EngineTab tab,
                  EngineQuestion question,
                  std::string_view site,
                  std::string_view detail,
                  Answer answer) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const EngineRequest request = NextRequest();
  if ((tab && !Tab::Find(tab)) || detail.size() > kLongestDetail ||
      (tab && question != EngineAskDownload &&
       (Repeats(tab, question, site, detail) || Floods(tab)))) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(answer), false, std::string(kLater)));
    return request;
  }
  Questions().emplace(request,
                      Question{tab, question, std::move(answer), {},
                               std::string(site), std::string(detail)});
  base::AutoReset<bool> asking(&Asking(), true);
  Host().ask(tab, request, question, Text(site), Text(detail));
  return request;
}

void AskAll() {
  std::vector<EngineRequest> all;
  for (const auto& [request, question] : Questions()) {
    all.push_back(request);
  }
  for (const EngineRequest request : all) {
    auto it = Questions().find(request);
    if (it != Questions().end() && it->second.kind) {
      const std::string site = it->second.site;
      const std::string detail = it->second.detail;
      Host().ask(it->second.tab, request, *it->second.kind, Text(site),
                 Text(detail));
    }
  }
}

EngineRequest Expect(EngineTab tab, Reply reply) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const EngineRequest request = NextRequest();
  Questions().emplace(request, Question{tab, std::nullopt, {}, std::move(reply), {}, {}});
  return request;
}

void Update(EngineRequest request, std::string_view detail) {
  if (auto it = Questions().find(request); it != Questions().end()) {
    it->second.detail = std::string(detail);
    base::AutoReset<bool> asking(&Asking(), true);
    Host().updated(request, Text(detail));
  }
}

void Heed(EngineRequest request, Trial trial) {
  if (auto it = Questions().find(request); it != Questions().end()) {
    it->second.trial = std::move(trial);
  }
}

void Forget(EngineRequest request) {
  if (Questions().erase(request)) {
    Host().dropped(request);
  }
}

void ForgetQuestions(EngineTab tab) {
  Paces().erase(tab);
  Drop([&](const Question& question) { return question.tab == tab; }, true);
}

void LeaveReplies() {
  Drop([](const Question& question) { return !question.kind; }, false);
}

bool Reserved(const std::string& keys, bool fullscreen) {
  return Chords().contains(keys) && (!fullscreen || keys == "q");
}

void LeaveQuestions(EngineTab tab) {
  Drop(
      [&](const Question& question) {
        return question.tab == tab && question.kind != EngineAskDownload &&
               question.kind != EngineAskSavePassword;
      },
      true);
}

void LeaveDialogs(EngineTab tab) {
  Drop(
      [&](const Question& question) {
        return question.tab == tab && (question.kind == EngineAskAlert ||
                                       question.kind == EngineAskConfirm ||
                                       question.kind == EngineAskPrompt ||
                                       question.kind == EngineAskLeave);
      },
      true);
}

}

void EngineReserve(EngineText keys) {
  engine::Chords().clear();
  for (std::string_view one :
       base::SplitStringPiece(engine::View(keys), " \n", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    engine::Chords().insert(base::ToLowerASCII(one));
  }
}

void EngineAnswer(EngineRequest request, bool yes, EngineText text) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (engine::Asking()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](EngineRequest request, bool yes, const std::string& text) {
              EngineAnswer(request, yes, engine::Text(text));
            },
            request, yes, std::string(engine::View(text))));
    return;
  }
  auto found = engine::Questions().find(request);
  if (found != engine::Questions().end() && found->second.answer) {
    auto node = engine::Questions().extract(found);
    std::move(node.mapped().answer)
        .Run(yes, std::string(engine::View(text)));
  }
}

void EngineTry(EngineRequest request, EngineText text) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (engine::Asking()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](EngineRequest request, const std::string& text) {
                         EngineTry(request, engine::Text(text));
                       },
                       request, std::string(engine::View(text))));
    return;
  }
  auto found = engine::Questions().find(request);
  if (found != engine::Questions().end() && found->second.trial) {
    engine::Trial trial = found->second.trial;
    trial.Run(std::string(engine::View(text)));
  }
}

void EngineReply(EngineRequest request, EngineText key, EngineText data) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](EngineRequest request, std::vector<uint8_t> key,
             std::vector<uint8_t> data) {
            auto found = engine::Questions().find(request);
            if (found != engine::Questions().end() && found->second.reply) {
              auto node = engine::Questions().extract(found);
              std::move(node.mapped().reply)
                  .Run(std::move(key), std::move(data));
            }
          },
          request, engine::Bytes(key), engine::Bytes(data)));
}
