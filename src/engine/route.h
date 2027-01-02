#ifndef ENGINE_ROUTE_H_
#define ENGINE_ROUTE_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mojo/public/cpp/bindings/remote_set.h"
#include "net/base/auth.h"
#include "net/base/ip_address.h"
#include "net/base/proxy_server.h"
#include "engine/engine.h"
#include "services/network/public/mojom/network_context.mojom.h"

class GURL;

namespace content {
class NavigationThrottleRegistry;
class RenderFrameHost;
class WebContents;
}

namespace engine {

class Routes {
 public:
  static Routes& Get();

  void Add(network::mojom::NetworkContextParams* params, bool secret);
  bool Server(std::string_view server,
              std::string_view user,
              std::string_view password);
  bool Site(const GURL& site, int seconds);
  bool Privately(std::string_view resolver, bool routed);
  void Lift();
  bool Has(const GURL& url, bool secret) const;
  bool Asks(bool secret) const;
  bool Shows(content::WebContents* contents) const;
  bool Covers(content::RenderFrameHost* frame) const;
  bool Knows(const std::string& host) const;
  bool Owns(const net::AuthChallengeInfo& challenge) const;
  const std::optional<net::AuthCredentials>& Login() const { return known_; }
  void Learn(const std::string& host,
             std::vector<net::IPAddress> addresses,
             bool lent,
             base::OnceClosure done);
  void Forget(std::string_view host);
  bool Lent(const std::string& host) const;
  std::vector<net::IPAddress> Left(const std::string& host,
                                   const net::IPAddress& bad);
  bool Kin(std::string_view ranges);
  std::vector<net::IPAddress> KinOf(
      const std::vector<net::IPAddress>& bad) const;
  std::vector<std::string> LendersOf(const std::vector<net::IPAddress>& bad,
                                     bool secret) const;
  std::vector<net::IPAddress> Within(
      const std::vector<net::IPAddress>& bad,
      const std::vector<net::IPAddress>& found) const;
  void Lend(const std::vector<net::IPAddress>& bad,
            const std::vector<net::IPAddress>& addresses);
  void Worked(const net::IPAddress& address);
  bool Doubts(content::WebContents* contents, const GURL& url) const;
  bool IsHonest(const std::string& host) const;
  void Honest(const std::string& host);

 private:
  struct Stay {
    base::TimeDelta after;
    base::TimeTicks seen;
  };
  struct Family {
    std::vector<std::pair<net::IPAddress, size_t>> ranges;
    std::vector<std::string> names;
    base::TimeTicks failed;
  };
  struct Answer {
    std::vector<net::IPAddress> addresses;
    base::TimeTicks until;
    bool lent = false;
    int again = 0;
  };

  static bool In(const Family& family, const net::IPAddress& one);
  static bool Hit(const Family& family, const std::vector<net::IPAddress>& bad);
  network::mojom::CustomProxyConfigPtr Config(bool secret);
  void Send(base::OnceClosure done);
  void Close();
  void Look();
  void Renew();
  std::set<EngineTab> Covered() const;
  void Turn(std::set<EngineTab> before);
  void Retry();
  void Fade();
  void Hear();

  net::ProxyServer server_;
  std::string login_;
  std::string token_;
  std::optional<net::AuthCredentials> known_;
  std::map<std::string, Stay> sites_;
  std::map<std::string, Answer> answers_;
  std::map<std::string, base::TimeTicks> honest_;
  std::vector<Family> kin_;
  std::vector<net::IPAddress> worked_;
  std::vector<net::IPAddress> given_;
  bool secret_ = false;
  bool heard_ = false;
  bool held_ = false;
  std::string resolver_;
  mojo::RemoteSet<network::mojom::CustomProxyConfigClient> clients_;
  mojo::RemoteSet<network::mojom::CustomProxyConfigClient> private_;
  base::RepeatingTimer timer_;
  base::RepeatingTimer fading_;
  base::OneShotTimer lifts_;
};

void WatchNames(content::NavigationThrottleRegistry& registry);

}

#endif
