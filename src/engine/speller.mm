#include "engine/speller.h"

#import <Cocoa/Cocoa.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/strings/sys_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "components/spellcheck/common/spellcheck_result.h"
#include "components/spellcheck/common/spelling_marker.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

namespace engine {
namespace {

bool g_on = true;

class Speller : public spellcheck::mojom::SpellCheckHost {
 public:
  ~Speller() override {
    [NSSpellChecker.sharedSpellChecker closeSpellDocumentWithTag:tag_];
  }

  void NotifyChecked(const std::u16string& word, bool misspelled) override {}

  void RequestTextCheck(
      const std::u16string& text,
      const std::vector<spellcheck::SpellingMarker>& markers,
      RequestTextCheckCallback callback) override {
    if (!g_on || text.empty()) {
      std::move(callback).Run({});
      return;
    }
    __block auto done =
        base::BindPostTaskToCurrentDefault(std::move(callback));
    NSString* checked = base::SysUTF16ToNSString(text);
    [NSSpellChecker.sharedSpellChecker
        requestCheckingOfString:checked
                          range:NSMakeRange(0, checked.length)
                          types:NSTextCheckingTypeSpelling
                        options:nil
         inSpellDocumentWithTag:tag_
              completionHandler:^(NSInteger,
                                  NSArray<NSTextCheckingResult*>* found,
                                  NSOrthography*, NSInteger) {
                std::vector<SpellCheckResult> results;
                for (NSTextCheckingResult* one in found) {
                  if (one.resultType == NSTextCheckingTypeSpelling) {
                    results.emplace_back(spellcheck::Decoration::SPELLING,
                                         one.range.location,
                                         one.range.length);
                  }
                }
                std::move(done).Run(results);
              }];
  }

  void CheckSpelling(const std::u16string& word,
                     CheckSpellingCallback callback) override {
    std::move(callback).Run(
        !g_on || [NSSpellChecker.sharedSpellChecker
                     checkSpellingOfString:base::SysUTF16ToNSString(word)
                                startingAt:0
                                  language:nil
                                      wrap:NO
                    inSpellDocumentWithTag:tag_
                                 wordCount:nullptr]
                         .location == NSNotFound);
  }

  void FillSuggestionList(const std::u16string& word,
                          FillSuggestionListCallback callback) override {
    std::move(callback).Run({});
  }

 private:
  const NSInteger tag_ = [NSSpellChecker uniqueSpellDocumentTag];
};

}

void SetSpelling(bool on) {
  g_on = on;
}

void BindSpeller(
    mojo::PendingReceiver<spellcheck::mojom::SpellCheckHost> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<Speller>(),
                              std::move(receiver));
}

}
