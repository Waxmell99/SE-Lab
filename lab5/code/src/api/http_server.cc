// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/api/http_server.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace secondhand {
namespace api {

namespace {

using json = nlohmann::json;

std::string Trim(const std::string& s) {
  size_t start = 0;
  while (start < s.size() &&
         std::isspace(static_cast<unsigned char>(s[start]))) {
    ++start;
  }
  size_t end = s.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(s[end - 1]))) {
    --end;
  }
  return s.substr(start, end - start);
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

bool ConstantTimeEquals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) {
    return false;
  }
  unsigned char diff = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    diff |= static_cast<unsigned char>(a[i]) ^
            static_cast<unsigned char>(b[i]);
  }
  return diff == 0;
}

// Strict UTF-8 decoder returning Unicode scalar values.
bool DecodeUtf8(const std::string& input, std::vector<uint32_t>* out) {
  out->clear();
  size_t i = 0;
  const size_t n = input.size();
  while (i < n) {
    unsigned char c = static_cast<unsigned char>(input[i]);
    uint32_t cp = 0;
    size_t extra = 0;
    if (c <= 0x7F) {
      cp = c;
      extra = 0;
    } else if ((c & 0xE0) == 0xC0) {
      cp = c & 0x1F;
      extra = 1;
    } else if ((c & 0xF0) == 0xE0) {
      cp = c & 0x0F;
      extra = 2;
    } else if ((c & 0xF8) == 0xF0) {
      cp = c & 0x07;
      extra = 3;
    } else {
      return false;
    }
    if (i + extra >= n) {
      return false;
    }
    for (size_t j = 1; j <= extra; ++j) {
      unsigned char cc = static_cast<unsigned char>(input[i + j]);
      if ((cc & 0xC0) != 0x80) {
        return false;
      }
      cp = (cp << 6) | (cc & 0x3F);
    }
    // Reject overlong encodings, UTF-16 surrogates, and > U+10FFFF.
    if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
        (extra == 3 && cp < 0x10000) || (cp >= 0xD800 && cp <= 0xDFFF) ||
        cp > 0x10FFFF) {
      return false;
    }
    out->push_back(cp);
    i += extra + 1;
  }
  return true;
}

bool IsValidId(const std::string& s) {
  if (s.empty() || s.size() > 64) {
    return false;
  }
  unsigned char first = static_cast<unsigned char>(s[0]);
  if (!std::isalnum(first)) {
    return false;
  }
  for (size_t i = 1; i < s.size(); ++i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (!std::isalnum(c) && c != '_' && c != '-') {
      return false;
    }
  }
  return true;
}

bool IsValidUsername(const std::string& s) {
  if (s.size() < 3 || s.size() > 32) {
    return false;
  }
  if (s[0] < 'a' || s[0] > 'z') {
    return false;
  }
  for (size_t i = 1; i < s.size(); ++i) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
              c == '.' || c == '-';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool IsValidPassword(const std::string& s) {
  std::vector<uint32_t> cps;
  if (!DecodeUtf8(s, &cps)) {
    return false;
  }
  return cps.size() >= 8 && cps.size() <= 128;
}

bool IsValidDisplayName(const std::string& s) {
  std::vector<uint32_t> cps;
  if (!DecodeUtf8(s, &cps)) {
    return false;
  }
  if (cps.empty() || cps.size() > 80) {
    return false;
  }
  bool has_non_space = false;
  for (uint32_t cp : cps) {
    if (cp <= 0x1F || cp == 0x7F) {
      return false;
    }
    if (cp != 0x20) {
      has_non_space = true;
    }
  }
  return has_non_space;
}

bool ParseItemValue(const json& v, int64_t* out) {
  if (v.is_boolean() || v.is_string() || v.is_null() || v.is_array() ||
      v.is_object()) {
    return false;
  }
  if (v.is_number_integer()) {
    int64_t val = v.get<int64_t>();
    if (val < 0 || val > 1000000) {
      return false;
    }
    *out = val;
    return true;
  }
  if (v.is_number_unsigned()) {
    uint64_t val = v.get<uint64_t>();
    if (val > 1000000ULL) {
      return false;
    }
    *out = static_cast<int64_t>(val);
    return true;
  }
  if (v.is_number_float()) {
    double d = v.get<double>();
    if (!std::isfinite(d) || std::floor(d) != d || d < 0.0 || d > 1000000.0) {
      return false;
    }
    *out = static_cast<int64_t>(d);
    return true;
  }
  return false;
}

bool IsValidJsonContentType(const httplib::Request& req) {
  if (!req.has_header("Content-Type")) {
    return false;
  }
  std::string ct = req.get_header_value("Content-Type");
  size_t semi = ct.find(';');
  std::string media = ToLower(Trim(ct.substr(0, semi)));
  if (media != "application/json") {
    return false;
  }
  if (semi == std::string::npos) {
    return true;
  }
  // Validate optional parameters (if charset is provided, must be utf-8).
  size_t pos = semi + 1;
  while (pos < ct.size()) {
    size_t next = ct.find(';', pos);
    std::string param = Trim(ct.substr(
        pos, next == std::string::npos ? std::string::npos : next - pos));
    if (!param.empty()) {
      size_t eq = param.find('=');
      if (eq != std::string::npos) {
        std::string key = ToLower(Trim(param.substr(0, eq)));
        std::string val = Trim(param.substr(eq + 1));
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
          val = val.substr(1, val.size() - 2);
        }
        if (key == "charset" && ToLower(val) != "utf-8") {
          return false;
        }
      }
    }
    if (next == std::string::npos) {
      break;
    }
    pos = next + 1;
  }
  return true;
}

// SAX listener to reject duplicate object keys at any nesting level.
struct DuplicateKeyDetector : public nlohmann::json_sax<json> {
  std::vector<std::unordered_set<std::string>> stack;
  bool duplicate_found = false;
  bool parse_err = false;

  bool null() override { return true; }
  bool boolean(bool) override { return true; }
  bool number_integer(number_integer_t) override { return true; }
  bool number_unsigned(number_unsigned_t) override { return true; }
  bool number_float(number_float_t, const string_t&) override { return true; }
  bool string(string_t&) override { return true; }
  bool binary(binary_t&) override { return true; }

  bool start_object(std::size_t) override {
    stack.emplace_back();
    return true;
  }
  bool key(string_t& val) override {
    if (!stack.empty()) {
      auto res = stack.back().insert(val);
      if (!res.second) {
        duplicate_found = true;
        return false;
      }
    }
    return true;
  }
  bool end_object() override {
    if (!stack.empty()) {
      stack.pop_back();
    }
    return true;
  }
  bool start_array(std::size_t) override { return true; }
  bool end_array() override { return true; }
  bool parse_error(std::size_t, const std::string&,
                   const nlohmann::detail::exception&) override {
    parse_err = true;
    return false;
  }
};

void SendJson(httplib::Response& res, int status, const json& body) {
  res.status = status;
  res.set_content(body.dump(), "application/json; charset=utf-8");
}

void SendError(httplib::Response& res, int status, const std::string& code,
               const std::string& message,
               const std::string& www_authenticate = "") {
  if (!www_authenticate.empty()) {
    res.set_header("WWW-Authenticate", www_authenticate);
  }
  json body = {{"code", code}, {"message", message}};
  SendJson(res, status, body);
}

void SendApiError(httplib::Response& res, const ApiError& err) {
  SendError(res, err.http_status, err.code, err.message, err.www_authenticate);
}

json AccountToJson(const ApiAccount& acc) {
  return json{{"id", acc.id},
              {"username", acc.username},
              {"displayName", acc.display_name},
              {"role", acc.role},
              {"status", acc.status}};
}

json ItemToJson(const ApiItem& item) {
  return json{{"id", item.id}, {"value", item.value_cents}};
}

std::optional<std::string> ExtractBearerToken(const httplib::Request& req) {
  if (!req.has_header("Authorization")) {
    return std::nullopt;
  }
  std::string auth = req.get_header_value("Authorization");
  size_t sp = auth.find(' ');
  if (sp == std::string::npos) {
    return std::nullopt;
  }
  if (ToLower(auth.substr(0, sp)) != "bearer") {
    return std::nullopt;
  }
  size_t tok_start = sp + 1;
  while (tok_start < auth.size() && auth[tok_start] == ' ') {
    ++tok_start;
  }
  if (tok_start >= auth.size()) {
    return std::nullopt;
  }
  std::string token = auth.substr(tok_start);
  for (char c : token) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      return std::nullopt;
    }
  }
  return token;
}

// Parses UTF-8 application/json body strictly (Content-Type + UTF-8 + dup keys
// + top-level object). Returns false and writes HTTP error if invalid.
bool ParseStrictJsonObject(const httplib::Request& req, httplib::Response& res,
                           json* out) {
  if (!IsValidJsonContentType(req)) {
    SendError(res, 415, "UNSUPPORTED_MEDIA_TYPE",
              "Content-Type must be UTF-8 application/json");
    return false;
  }
  std::vector<uint32_t> utf8_check;
  if (!DecodeUtf8(req.body, &utf8_check)) {
    SendError(res, 400, "INVALID_JSON", "Request body is not valid UTF-8");
    return false;
  }
  DuplicateKeyDetector detector;
  bool sax_ok = json::sax_parse(req.body, &detector, json::input_format_t::json,
                                /*strict=*/true);
  if (!sax_ok || detector.duplicate_found || detector.parse_err) {
    SendError(res, 400, "INVALID_JSON",
              detector.duplicate_found ? "Duplicate key in JSON object"
                                       : "Malformed JSON body");
    return false;
  }
  json parsed = json::parse(req.body, nullptr, false);
  if (parsed.is_discarded()) {
    SendError(res, 400, "INVALID_JSON", "Malformed JSON body");
    return false;
  }
  if (!parsed.is_object()) {
    SendError(res, 422, "INVALID_REQUEST", "Request body must be a JSON object");
    return false;
  }
  *out = std::move(parsed);
  return true;
}

bool HasOnlyAllowedKeys(const json& obj,
                        const std::unordered_set<std::string>& allowed) {
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    if (allowed.find(it.key()) == allowed.end()) {
      return false;
    }
  }
  return true;
}

bool CheckExactlyIdQueryParam(const httplib::Request& req,
                              std::string* id_out) {
  if (req.params.size() != 1) {
    return false;
  }
  auto it = req.params.begin();
  if (it->first != "id") {
    return false;
  }
  if (!IsValidId(it->second)) {
    return false;
  }
  *id_out = it->second;
  return true;
}

}  // namespace

HttpServer::HttpServer(ApiService* service, std::string bootstrap_token)
    : service_(service), bootstrap_token_(std::move(bootstrap_token)) {}

bool HttpServer::Listen(const std::string& host, int port) {
  httplib::Server svr;

  // 1. GET /v1/ready
  svr.Get("/v1/ready", [this](const httplib::Request&, httplib::Response& res) {
    if (!service_->IsReady()) {
      SendError(res, 503, "NOT_READY", "Service storage is not ready");
      return;
    }
    json body = {{"ready", true},
                 {"contract", "common-v1"},
                 {"project", "market"},
                 {"initialized", service_->IsInitialized()}};
    SendJson(res, 200, body);
  });

  // 2. POST /v1/bootstrap
  svr.Post("/v1/bootstrap", [this](const httplib::Request& req,
                                   httplib::Response& res) {
    // Verify bootstrap Bearer token first.
    auto token = ExtractBearerToken(req);
    if (bootstrap_token_.empty() || !token.has_value() ||
        !ConstantTimeEquals(*token, bootstrap_token_)) {
      SendError(res, 401, "UNAUTHENTICATED",
                "Missing or invalid bootstrap token", "Bearer");
      return;
    }

    json body;
    if (!ParseStrictJsonObject(req, res, &body)) {
      return;
    }
    if (!HasOnlyAllowedKeys(body, {"username", "password"}) ||
        !body.contains("username") || !body.contains("password") ||
        !body["username"].is_string() || !body["password"].is_string()) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid fields for bootstrap request");
      return;
    }
    const std::string username = body["username"].get<std::string>();
    const std::string password = body["password"].get<std::string>();
    if (!IsValidUsername(username) || !IsValidPassword(password)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid username or password format");
      return;
    }

    auto result = service_->BootstrapAdmin(username, password);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    SendJson(res, 201, AccountToJson(*result.data));
  });

  // 3. POST /v1/accounts (Register ordinary account)
  svr.Post("/v1/accounts", [this](const httplib::Request& req,
                                  httplib::Response& res) {
    json body;
    if (!ParseStrictJsonObject(req, res, &body)) {
      return;
    }
    if (!HasOnlyAllowedKeys(body, {"username", "password", "displayName"}) ||
        !body.contains("username") || !body.contains("password") ||
        !body["username"].is_string() || !body["password"].is_string()) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid fields for account registration");
      return;
    }
    const std::string username = body["username"].get<std::string>();
    const std::string password = body["password"].get<std::string>();
    if (!IsValidUsername(username) || !IsValidPassword(password)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid username or password format");
      return;
    }

    std::optional<std::string> display_name;
    if (body.contains("displayName")) {
      if (!body["displayName"].is_string()) {
        SendError(res, 422, "INVALID_REQUEST",
                  "displayName must be a string");
        return;
      }
      std::string dn = body["displayName"].get<std::string>();
      if (!IsValidDisplayName(dn)) {
        SendError(res, 422, "INVALID_REQUEST", "Invalid displayName format");
        return;
      }
      display_name = std::move(dn);
    }

    auto result = service_->RegisterAccount(username, password, display_name);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    SendJson(res, 201, AccountToJson(*result.data));
  });

  // 4. GET /v1/accounts (List accounts - admin only)
  svr.Get("/v1/accounts", [this](const httplib::Request& req,
                                 httplib::Response& res) {
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    if (auth.data->role != "admin") {
      SendError(res, 403, "FORBIDDEN", "Administrator privileges required");
      return;
    }

    auto result = service_->ListAccounts();
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    json arr = json::array();
    for (const auto& acc : *result.data) {
      arr.push_back(AccountToJson(acc));
    }
    SendJson(res, 200, json{{"items", arr}});
  });

  // 5. POST /v1/auth/login
  svr.Post("/v1/auth/login", [this](const httplib::Request& req,
                                    httplib::Response& res) {
    json body;
    if (!ParseStrictJsonObject(req, res, &body)) {
      return;
    }
    if (!HasOnlyAllowedKeys(body, {"username", "password"}) ||
        !body.contains("username") || !body.contains("password") ||
        !body["username"].is_string() || !body["password"].is_string()) {
      SendError(res, 422, "INVALID_REQUEST", "Invalid login request fields");
      return;
    }
    const std::string username = body["username"].get<std::string>();
    const std::string password = body["password"].get<std::string>();
    if (!IsValidUsername(username) || !IsValidPassword(password)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid username or password format");
      return;
    }

    auto result = service_->Login(username, password);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    json resp = {{"accessToken", result.data->first},
                 {"tokenType", "Bearer"},
                 {"user", AccountToJson(result.data->second)}};
    SendJson(res, 200, resp);
  });

  // 6. POST /v1/auth/logout
  svr.Post("/v1/auth/logout", [this](const httplib::Request& req,
                                     httplib::Response& res) {
    auto token = ExtractBearerToken(req);
    if (!token.has_value()) {
      SendError(res, 401, "UNAUTHENTICATED", "Missing bearer token", "Bearer");
      return;
    }
    auto result = service_->Logout(*token);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    res.status = 204;
  });

  // 7. GET /v1/me
  svr.Get("/v1/me", [this](const httplib::Request& req,
                           httplib::Response& res) {
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    SendJson(res, 200, AccountToJson(*auth.data));
  });

  // 8. PUT /v1/accounts/{accountId}/access
  svr.Put(R"(/v1/accounts/([^/]+)/access)",
          [this](const httplib::Request& req, httplib::Response& res) {
            // 1. Authenticate
            auto token = ExtractBearerToken(req);
            auto auth = service_->AuthenticateBearer(token.value_or(""));
            if (!auth.ok) {
              SendApiError(res, auth.error);
              return;
            }
            // 2. Authorize (admin only)
            if (auth.data->role != "admin") {
              SendError(res, 403, "FORBIDDEN",
                        "Administrator privileges required");
              return;
            }
            const std::string account_id = req.matches[1];
            // Also enforce self / initial admin protection before body 422.
            if (account_id == auth.data->id ||
                service_->IsInitialAdminId(account_id)) {
              SendError(res, 403, "FORBIDDEN",
                        "Cannot modify self or initial business administrator");
              return;
            }

            // 3. Validate path parameter & JSON body
            if (!IsValidId(account_id)) {
              SendError(res, 422, "INVALID_REQUEST", "Invalid accountId format");
              return;
            }
            json body;
            if (!ParseStrictJsonObject(req, res, &body)) {
              return;
            }
            if (!HasOnlyAllowedKeys(body, {"role", "status"}) ||
                !body.contains("role") || !body.contains("status") ||
                !body["role"].is_string() || !body["status"].is_string()) {
              SendError(res, 422, "INVALID_REQUEST",
                        "Invalid fields for access update");
              return;
            }
            const std::string new_role = body["role"].get<std::string>();
            const std::string new_status = body["status"].get<std::string>();
            if (!service_->IsSupportedRole(new_role)) {
              SendError(res, 422, "INVALID_REQUEST", "Unsupported role");
              return;
            }
            if (new_status != "active" && new_status != "disabled") {
              SendError(res, 422, "INVALID_REQUEST", "Invalid status value");
              return;
            }

            auto result = service_->UpdateAccountAccess(
                *auth.data, account_id, new_role, new_status);
            if (!result.ok) {
              SendApiError(res, result.error);
              return;
            }
            SendJson(res, 200, AccountToJson(*result.data));
          });

  // 9. POST /v1/item
  svr.Post("/v1/item", [this](const httplib::Request& req,
                              httplib::Response& res) {
    // 1. Authenticate
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    // 2. Authorize (admin only)
    if (auth.data->role != "admin") {
      SendError(res, 403, "FORBIDDEN", "Administrator privileges required");
      return;
    }
    // 3. Validate query params (none allowed) & body
    if (!req.params.empty()) {
      SendError(res, 422, "INVALID_REQUEST",
                "Unexpected query parameters for POST /v1/item");
      return;
    }
    json body;
    if (!ParseStrictJsonObject(req, res, &body)) {
      return;
    }
    if (!HasOnlyAllowedKeys(body, {"value"}) || !body.contains("value")) {
      SendError(res, 422, "INVALID_REQUEST",
                "Request body must contain only integer field 'value'");
      return;
    }
    int64_t value_cents = 0;
    if (!ParseItemValue(body["value"], &value_cents)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Field 'value' must be an integer between 0 and 1000000");
      return;
    }

    auto result = service_->CreateItem(*auth.data, value_cents);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    SendJson(res, 201, json{{"id", result.data->id}});
  });

  // 10 & 11. GET /v1/item (list or detail by ?id=...)
  svr.Get("/v1/item", [this](const httplib::Request& req,
                             httplib::Response& res) {
    // 1. Authenticate
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    // 2. Authorize (admin, buyer, seller may read)
    if (auth.data->role != "admin" && auth.data->role != "buyer" &&
        auth.data->role != "seller") {
      SendError(res, 403, "FORBIDDEN", "Insufficient permissions to read items");
      return;
    }
    // 3. Validate query parameters
    if (req.params.empty()) {
      auto result = service_->ListItems();
      if (!result.ok) {
        SendApiError(res, result.error);
        return;
      }
      json arr = json::array();
      for (const auto& it : *result.data) {
        arr.push_back(ItemToJson(it));
      }
      SendJson(res, 200, json{{"items", arr}});
      return;
    }

    std::string item_id;
    if (!CheckExactlyIdQueryParam(req, &item_id)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Invalid, duplicate, or unknown query parameter");
      return;
    }
    auto result = service_->GetItem(item_id);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    SendJson(res, 200, ItemToJson(*result.data));
  });

  // 12. PATCH /v1/item?id=...
  svr.Patch("/v1/item", [this](const httplib::Request& req,
                               httplib::Response& res) {
    // 1. Authenticate
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    // 2. Authorize (admin only)
    if (auth.data->role != "admin") {
      SendError(res, 403, "FORBIDDEN", "Administrator privileges required");
      return;
    }
    // 3. Validate query params & body
    std::string item_id;
    if (!CheckExactlyIdQueryParam(req, &item_id)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Missing, invalid, duplicate, or unknown query parameter");
      return;
    }
    json body;
    if (!ParseStrictJsonObject(req, res, &body)) {
      return;
    }
    if (!HasOnlyAllowedKeys(body, {"value"}) || !body.contains("value")) {
      SendError(res, 422, "INVALID_REQUEST",
                "Request body must contain only integer field 'value'");
      return;
    }
    int64_t value_cents = 0;
    if (!ParseItemValue(body["value"], &value_cents)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Field 'value' must be an integer between 0 and 1000000");
      return;
    }

    auto result = service_->UpdateItem(*auth.data, item_id, value_cents);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    SendJson(res, 200, ItemToJson(*result.data));
  });

  // 13. DELETE /v1/item?id=...
  svr.Delete("/v1/item", [this](const httplib::Request& req,
                                httplib::Response& res) {
    // 1. Authenticate
    auto token = ExtractBearerToken(req);
    auto auth = service_->AuthenticateBearer(token.value_or(""));
    if (!auth.ok) {
      SendApiError(res, auth.error);
      return;
    }
    // 2. Authorize (admin only)
    if (auth.data->role != "admin") {
      SendError(res, 403, "FORBIDDEN", "Administrator privileges required");
      return;
    }
    // 3. Validate query params
    std::string item_id;
    if (!CheckExactlyIdQueryParam(req, &item_id)) {
      SendError(res, 422, "INVALID_REQUEST",
                "Missing, invalid, duplicate, or unknown query parameter");
      return;
    }

    auto result = service_->DeleteItem(*auth.data, item_id);
    if (!result.ok) {
      SendApiError(res, result.error);
      return;
    }
    res.status = 204;
  });

  std::cout << "[secondhand_server] Listening on " << host << ":" << port
            << std::endl;
  return svr.listen(host, port);
}

}  // namespace api
}  // namespace secondhand
