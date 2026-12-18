// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_API_API_SERVICE_H_
#define SECONDHAND_API_API_SERVICE_H_

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "secondhand/service/app_context.h"

namespace secondhand {
namespace api {

struct ApiAccount {
  std::string id;
  int64_t user_id = 0;
  std::string username;
  std::string display_name;
  std::string role;
  std::string status;
  bool is_initial_admin = false;
};

struct ApiItem {
  std::string id;
  int64_t goods_id = 0;
  int64_t value_cents = 0;
};

struct ApiError {
  int http_status = 500;
  std::string code = "INTERNAL_ERROR";
  std::string message = "Internal server error";
  std::string www_authenticate;
};

template <typename T>
struct ApiResult {
  bool ok = false;
  std::optional<T> data;
  ApiError error;

  static ApiResult<T> Success(T value) {
    ApiResult<T> r;
    r.ok = true;
    r.data = std::move(value);
    return r;
  }

  static ApiResult<T> Failure(int status, const std::string& code,
                              const std::string& msg,
                              const std::string& www_auth = "") {
    ApiResult<T> r;
    r.ok = false;
    r.error = ApiError{status, code, msg, www_auth};
    return r;
  }
};

template <>
struct ApiResult<void> {
  bool ok = false;
  ApiError error;

  static ApiResult<void> Success() {
    ApiResult<void> r;
    r.ok = true;
    return r;
  }

  static ApiResult<void> Failure(int status, const std::string& code,
                                 const std::string& msg,
                                 const std::string& www_auth = "") {
    ApiResult<void> r;
    r.ok = false;
    r.error = ApiError{status, code, msg, www_auth};
    return r;
  }
};

class ApiService {
 public:
  explicit ApiService(AppContext* ctx);

  bool IsReady() const;
  bool IsInitialized() const;
  bool IsSupportedRole(const std::string& role) const;
  bool IsInitialAdminId(const std::string& account_id) const;

  ApiResult<ApiAccount> BootstrapAdmin(const std::string& username,
                                       const std::string& password);

  ApiResult<ApiAccount> RegisterAccount(
      const std::string& username, const std::string& password,
      const std::optional<std::string>& display_name);

  ApiResult<std::pair<std::string, ApiAccount>> Login(
      const std::string& username, const std::string& password);

  ApiResult<void> Logout(const std::string& token);

  ApiResult<ApiAccount> AuthenticateBearer(const std::string& token) const;

  ApiResult<std::vector<ApiAccount>> ListAccounts() const;

  ApiResult<ApiAccount> UpdateAccountAccess(const ApiAccount& actor,
                                            const std::string& target_id,
                                            const std::string& new_role,
                                            const std::string& new_status);

  ApiResult<ApiItem> CreateItem(const ApiAccount& actor, int64_t value_cents);
  ApiResult<std::vector<ApiItem>> ListItems() const;
  ApiResult<ApiItem> GetItem(const std::string& item_id) const;
  ApiResult<ApiItem> UpdateItem(const ApiAccount& actor,
                                const std::string& item_id,
                                int64_t value_cents);
  ApiResult<void> DeleteItem(const ApiAccount& actor,
                             const std::string& item_id);

 private:
  bool IsInitializedUnlocked() const;
  std::optional<ApiAccount> FindAccountByIdUnlocked(
      const std::string& account_id) const;
  std::optional<ApiAccount> FindAccountByUsernameUnlocked(
      const std::string& username, std::string* password_hash_out) const;
  std::optional<int64_t> EnsureDefaultLeafCategoryUnlocked(
      const ApiAccount& actor, std::string* error_out);
  std::string GenerateAccessToken() const;

  AppContext* ctx_;
  mutable std::mutex mu_;
};

}  // namespace api
}  // namespace secondhand

#endif  // SECONDHAND_API_API_SERVICE_H_
