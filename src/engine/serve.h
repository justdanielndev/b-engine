#ifndef ENGINE_SERVE_H_
#define ENGINE_SERVE_H_

#include "engine/engine.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "url/origin.h"

namespace engine {

void Intercept(EngineTab tab,
               const url::Origin& initiator,
               network::URLLoaderFactoryBuilder& builder);

void ServeNothing();
void ServeTools(network::URLLoaderFactoryBuilder& builder);

}

#endif
