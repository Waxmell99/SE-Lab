// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_API_HTTP_SERVER_H_
#define SECONDHAND_API_HTTP_SERVER_H_

#include <string>

#include "secondhand/api/api_service.h"

namespace secondhand {
namespace api {

class HttpServer {
 public:
  HttpServer(ApiService* service, std::string bootstrap_token);

  // Starts listening on host:port (blocking). Returns false on bind failure.
  bool Listen(const std::string& host, int port);

 private:
  ApiService* service_;
  std::string bootstrap_token_;
};

}  // namespace api
}  // namespace secondhand

#endif  // SECONDHAND_API_HTTP_SERVER_H_
