// Copyright 2026 SE-Lab Second-Hand Trading System
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "secondhand/api/api_service.h"
#include "secondhand/api/http_server.h"
#include "secondhand/service/app_context.h"

namespace {

std::string GetEnvOrDefault(const char* name, const std::string& fallback) {
  const char* val = std::getenv(name);
  if (val == nullptr || val[0] == '\0') {
    return fallback;
  }
  return std::string(val);
}

}  // namespace

int main() {
  const std::string data_dir = GetEnvOrDefault("DATA_DIR", "/data");
  const std::string host = GetEnvOrDefault("HOST", "0.0.0.0");
  const int port = std::stoi(GetEnvOrDefault("PORT", "8080"));
  const std::string bootstrap_token =
      GetEnvOrDefault("COURSE_BOOTSTRAP_TOKEN", "");

  std::error_code ec;
  std::filesystem::create_directories(data_dir, ec);
  if (ec) {
    std::cerr << "[secondhand_server] Failed to ensure data directory '"
              << data_dir << "': " << ec.message() << std::endl;
    return 1;
  }

  const std::string db_path =
      (std::filesystem::path(data_dir) / "secondhand.db").string();
  const std::string backup_dir =
      (std::filesystem::path(data_dir) / "backups").string();

  secondhand::AppContext ctx(db_path, backup_dir);
  std::string err;
  if (!ctx.Initialize(&err)) {
    std::cerr << "[secondhand_server] Failed to initialize database '"
              << db_path << "': " << err << std::endl;
    return 1;
  }

  secondhand::api::ApiService api_service(&ctx);
  secondhand::api::HttpServer server(&api_service, bootstrap_token);
  if (!server.Listen(host, port)) {
    std::cerr << "[secondhand_server] Failed to bind " << host << ":" << port
              << std::endl;
    return 1;
  }
  return 0;
}
