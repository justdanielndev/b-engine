#include "engine/salts.h"

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/to_vector.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "base/values.h"
#include "engine/host.h"
#include "engine/kept.h"
#include "engine/sealed.h"
#include "third_party/blink/public/common/storage_key/storage_key.h"

namespace engine {
namespace {

constexpr size_t kMost = 1000;
constexpr size_t kLongest = 64;
constexpr base::TimeDelta kDay = base::Days(1);

struct Salt {
  std::string text;
  base::Time when;
  base::Time used;
};

class Salts {
 public:
  static Salts& Get() {
    static base::NoDestructor<Salts> all;
    return *all;
  }

  void For(const std::string& name,
           base::OnceCallback<void(const std::string&)> done) {
    if (!open_) {
      waiting_.push_back(base::BindOnce(&Salts::For, base::Unretained(this),
                                        name, std::move(done)));
      Open();
      return;
    }
    const base::Time now = base::Time::Now();
    Salt& salt = all_[name];
    const bool fresh = salt.text.empty();
    if (fresh) {
      salt.text = base::UnguessableToken::Create().ToString();
      salt.when = now;
    }
    const std::string mine = salt.text;
    const bool old = now - salt.used > kDay;
    salt.used = now;
    if (all_.size() > kMost) {
      all_.erase(std::ranges::min_element(
          all_, {}, [](const auto& one) { return one.second.used; }));
    }
    if (fresh || old) {
      Keep();
    }
    std::move(done).Run(mine);
  }

  void Forget(const std::string& domain, base::Time from) {
    if (!open_) {
      waiting_.push_back(base::BindOnce(
          &Salts::Forget, base::Unretained(this), domain, from));
      Open();
      return;
    }
    if (std::erase_if(all_, [&](const auto& one) {
          std::optional<blink::StorageKey> key =
              blink::StorageKey::Deserialize(std::string_view(one.first)
                                                 .substr(one.first.rfind(' ') +
                                                         1));
          return !key ||
                 (one.second.when >= from &&
                  (IsWithin(key->origin().host(), domain) ||
                   IsWithin(key->top_level_site().GetURL().GetHost(),
                            domain)));
        })) {
      Keep();
    }
  }

 private:
  static base::FilePath File() { return Folder().Append("Devices"); }

  void Open() {
    if (std::exchange(opening_, true)) {
      return;
    }
    runner_->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&ReadKept, File(), base::ToVector(KeyFor("devices"))),
        base::BindOnce(&Salts::Take, base::Unretained(this)));
  }

  void Take(const std::string& text) {
    if (std::optional<base::DictValue> read =
            base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC)) {
      for (const auto [key, value] : *read) {
        const base::DictValue* one = value.GetIfDict();
        const std::string* salt = one ? one->FindString("salt") : nullptr;
        if (salt && !salt->empty() && salt->size() <= kLongest &&
            all_.size() < kMost) {
          all_[key] = {*salt,
                       base::Time::FromSecondsSinceUnixEpoch(
                           one->FindDouble("when").value_or(0)),
                       base::Time::FromSecondsSinceUnixEpoch(
                           one->FindDouble("used").value_or(0))};
        }
      }
    }
    open_ = true;
    for (base::OnceClosure& one : std::exchange(waiting_, {})) {
      std::move(one).Run();
    }
  }

  void Keep() {
    base::DictValue all;
    for (const auto& [key, salt] : all_) {
      all.Set(key, base::DictValue()
                       .Set("salt", salt.text)
                       .Set("when", salt.when.InSecondsFSinceUnixEpoch())
                       .Set("used", salt.used.InSecondsFSinceUnixEpoch()));
    }
    if (std::optional<std::string> text = base::WriteJson(all)) {
      runner_->PostTask(
          FROM_HERE, base::BindOnce(&WriteKept, File(),
                                    base::ToVector(KeyFor("devices")), *text));
    }
  }

  std::map<std::string, Salt> all_;
  std::vector<base::OnceClosure> waiting_;
  bool open_ = false;
  bool opening_ = false;
  const scoped_refptr<base::SequencedTaskRunner> runner_ =
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
};

}

void SaltFor(const std::string& space,
             const blink::StorageKey& key,
             base::OnceCallback<void(const std::string&)> done) {
  Salts::Get().For(space + ' ' + key.Serialize(), std::move(done));
}

void ForgetSalts(std::string_view domain, base::Time from) {
  if (Seals()) {
    Salts::Get().Forget(std::string(domain), from);
  }
}

}
