#ifndef ENGINE_SAFETY_H_
#define ENGINE_SAFETY_H_

namespace network::mojom {
class NetworkService;
}

namespace engine {

void SetUpNetwork(network::mojom::NetworkService* service);
void SetUpCertificates();

}

#endif
