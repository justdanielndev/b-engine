#include "engine/speller.h"

#import <Cocoa/Cocoa.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/sys_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "components/spellcheck/common/spellcheck_result.h"
#include "components/spellcheck/common/spelling_marker.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

namespace engine {
namespace {

constexpr size_t kLongest = 64;

bool g_on = true;
NSOrthography* g_script = nil;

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
    __block auto done = base::BindPostTaskToCurrentDefault(base::BindOnce(
        &Speller::Checked, weak_.GetWeakPtr(), std::move(callback)));
    NSString* checked = base::SysUTF16ToNSString(text);
    [NSSpellChecker.sharedSpellChecker
        requestCheckingOfString:checked
                          range:NSMakeRange(0, checked.length)
                          types:NSTextCheckingTypeSpelling
                        options:nil
         inSpellDocumentWithTag:tag_
              completionHandler:^(NSInteger,
                                  NSArray<NSTextCheckingResult*>* found,
                                  NSOrthography* script, NSInteger) {
                std::vector<SpellCheckResult> results;
                for (NSTextCheckingResult* one in found) {
                  if (one.resultType == NSTextCheckingTypeSpelling) {
                    results.emplace_back(spellcheck::Decoration::SPELLING,
                                         one.range.location,
                                         one.range.length);
                  }
                }
                std::move(done).Run(std::move(results), script);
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
    std::move(callback).Run(Corrections(word));
  }

 private:
  void Checked(RequestTextCheckCallback callback,
               std::vector<SpellCheckResult> results,
               NSOrthography* script) {
    g_script = script;
    std::move(callback).Run(results);
  }

  const NSInteger tag_ = [NSSpellChecker uniqueSpellDocumentTag];
  base::WeakPtrFactory<Speller> weak_{this};
};

}

std::vector<std::u16string> Corrections(const std::u16string& word) {
  std::vector<std::u16string> words;
  if (!g_on || word.empty() || word.size() > kLongest) {
    return words;
  }
  NSSpellChecker* checker = NSSpellChecker.sharedSpellChecker;
  NSString* wrong = base::SysUTF16ToNSString(word);
  const NSRange all = NSMakeRange(0, wrong.length);
  NSString* language = g_script ? [checker languageForWordRange:all
                                                       inString:wrong
                                                    orthography:g_script]
                                : checker.language;
  for (NSString* one in [checker guessesForWordRange:all
                                            inString:wrong
                                            language:language
                              inSpellDocumentWithTag:0]) {
    words.push_back(base::SysNSStringToUTF16(one));
  }
  return words;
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
