// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/api/api_service.h"

#include <sqlite3.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "secondhand/common/security.h"
#include "secondhand/repository/database.h"

namespace secondhand {
namespace api {

namespace {

std::string Base64UrlEncode(const uint8_t* data, size_t len) {
  static constexpr char kAlphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  out.reserve((len * 4 + 2) / 3);
  size_t i = 0;
  while (i + 3 <= len) {
    uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                 (static_cast<uint32_t>(data[i + 1]) << 8) |
                 static_cast<uint32_t>(data[i + 2]);
    out.push_back(kAlphabet[(n >> 18) & 0x3F]);
    out.push_back(kAlphabet[(n >> 12) & 0x3F]);
    out.push_back(kAlphabet[(n >> 6) & 0x3F]);
    out.push_back(kAlphabet[n & 0x3F]);
    i += 3;
  }
  if (i < len) {
    uint32_t n = static_cast<uint32_t>(data[i]) << 16;
    if (i + 1 < len) {
      n |= static_cast<uint32_t>(data[i + 1]) << 8;
    }
    out.push_back(kAlphabet[(n >> 18) & 0x3F]);
    out.push_back(kAlphabet[(n >> 12) & 0x3F]);
    if (i + 1 < len) {
      out.push_back(kAlphabet[(n >> 6) & 0x3F]);
    }
  }
  return out;
}

UserRole ApiRoleToDomainRole(const std::string& role) {
  if (role == "admin") {
    return UserRole::kAdmin;
  }
  return UserRole::kBuyer;
}

AccountStatus ApiStatusToDomainStatus(const std::string& status) {
  if (status == "disabled") {
    return AccountStatus::kBanned;
  }
  return AccountStatus::kActive;
}

}  // namespace

ApiService::ApiService(AppContext* ctx) : ctx_(ctx) {}

bool ApiService::IsSupportedRole(const std::string& role) const {
  return role == "admin" || role == "buyer" || role == "seller";
}

bool ApiService::IsReady() const {
  std::lock_guard<std::mutex> lock(mu_);
  if (ctx_ == nullptr || !ctx_->db()->IsOpen()) {
    return false;
  }
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT name FROM sqlite_master WHERE type='table' AND "
                 "name='api_accounts';");
  if (!stmt.Valid()) {
    return false;
  }
  return stmt.Step() == SQLITE_ROW;
}

bool ApiService::IsInitializedUnlocked() const {
  if (ctx_ == nullptr || !ctx_->db()->IsOpen()) {
    return false;
  }
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT value FROM api_meta WHERE key = 'initialized';");
  if (!stmt.Valid()) {
    return false;
  }
  if (stmt.Step() == SQLITE_ROW) {
    return stmt.ColumnText(0) == "true";
  }
  return false;
}

bool ApiService::IsInitialized() const {
  std::lock_guard<std::mutex> lock(mu_);
  return IsInitializedUnlocked();
}

bool ApiService::IsInitialAdminId(const std::string& account_id) const {
  std::lock_guard<std::mutex> lock(mu_);
  if (ctx_ == nullptr || !ctx_->db()->IsOpen()) {
    return false;
  }
  Statement stmt(
      ctx_->db()->Handle(),
      "SELECT is_initial_admin FROM api_accounts WHERE id = ?;");
  if (!stmt.Valid()) {
    return false;
  }
  stmt.BindText(1, account_id);
  if (stmt.Step() == SQLITE_ROW) {
    return stmt.ColumnInt(0) != 0;
  }
  return false;
}

std::optional<ApiAccount> ApiService::FindAccountByIdUnlocked(
    const std::string& account_id) const {
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT id, user_id, username, display_name, role, status, "
                 "is_initial_admin FROM api_accounts WHERE id = ?;");
  if (!stmt.Valid()) {
    return std::nullopt;
  }
  stmt.BindText(1, account_id);
  if (stmt.Step() != SQLITE_ROW) {
    return std::nullopt;
  }
  ApiAccount acc;
  acc.id = stmt.ColumnText(0);
  acc.user_id = stmt.ColumnInt64(1);
  acc.username = stmt.ColumnText(2);
  acc.display_name = stmt.ColumnText(3);
  acc.role = stmt.ColumnText(4);
  acc.status = stmt.ColumnText(5);
  acc.is_initial_admin = stmt.ColumnInt(6) != 0;
  return acc;
}

std::optional<ApiAccount> ApiService::FindAccountByUsernameUnlocked(
    const std::string& username, std::string* password_hash_out) const {
  Statement stmt(
      ctx_->db()->Handle(),
      "SELECT a.id, a.user_id, a.username, a.display_name, a.role, a.status, "
      "a.is_initial_admin, u.password_hash "
      "FROM api_accounts a JOIN users u ON a.user_id = u.id "
      "WHERE a.username = ?;");
  if (!stmt.Valid()) {
    return std::nullopt;
  }
  stmt.BindText(1, username);
  if (stmt.Step() != SQLITE_ROW) {
    return std::nullopt;
  }
  ApiAccount acc;
  acc.id = stmt.ColumnText(0);
  acc.user_id = stmt.ColumnInt64(1);
  acc.username = stmt.ColumnText(2);
  acc.display_name = stmt.ColumnText(3);
  acc.role = stmt.ColumnText(4);
  acc.status = stmt.ColumnText(5);
  acc.is_initial_admin = stmt.ColumnInt(6) != 0;
  if (password_hash_out != nullptr) {
    *password_hash_out = stmt.ColumnText(7);
  }
  return acc;
}

std::string ApiService::GenerateAccessToken() const {
  std::array<uint8_t, 32> buf{};
  bool filled = false;
  std::ifstream urandom("/dev/urandom", std::ios::binary);
  if (urandom) {
    urandom.read(reinterpret_cast<char*>(buf.data()), buf.size());
    if (urandom.gcount() == static_cast<std::streamsize>(buf.size())) {
      filled = true;
    }
  }
  if (!filled) {
    std::random_device rd;
    for (auto& b : buf) {
      b = static_cast<uint8_t>(rd() & 0xFF);
    }
  }
  return Base64UrlEncode(buf.data(), buf.size());
}

ApiResult<ApiAccount> ApiService::BootstrapAdmin(const std::string& username,
                                                 const std::string& password) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to begin transaction: " + err);
  }

  if (IsInitializedUnlocked()) {
    return ApiResult<ApiAccount>::Failure(409, "ALREADY_INITIALIZED",
                                          "Service is already initialized");
  }
  {
    Statement cnt_stmt(ctx_->db()->Handle(),
                       "SELECT COUNT(*) FROM api_accounts;");
    if (!cnt_stmt.Valid() || cnt_stmt.Step() != SQLITE_ROW) {
      return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                            "Failed to query account count");
    }
    if (cnt_stmt.ColumnInt64(0) > 0) {
      return ApiResult<ApiAccount>::Failure(
          409, "ALREADY_INITIALIZED",
          "Account storage is not empty; already initialized");
    }
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  User user;
  user.phone = "api:" + username;
  user.nickname = "api:" + username;
  user.password_hash = HashPassword(password);
  user.role = UserRole::kAdmin;
  user.status = AccountStatus::kActive;
  user.registered_at = now;

  auto inserted = ctx_->user_repo()->Insert(user);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ApiResult<ApiAccount>::Failure(
        500, "INTERNAL_ERROR", "Failed to insert user: " + inserted.message);
  }

  ApiAccount acc;
  acc.id = "u" + std::to_string(*inserted.data);
  acc.user_id = *inserted.data;
  acc.username = username;
  acc.display_name = "课程业务管理员";
  acc.role = "admin";
  acc.status = "active";
  acc.is_initial_admin = true;

  {
    Statement ins(
        ctx_->db()->Handle(),
        "INSERT INTO api_accounts "
        "(id, user_id, username, display_name, role, status, is_initial_admin, "
        "created_at) VALUES (?, ?, ?, ?, ?, ?, 1, ?);");
    if (!ins.Valid()) {
      return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                            "Failed to prepare account insert");
    }
    ins.BindText(1, acc.id);
    ins.BindInt64(2, acc.user_id);
    ins.BindText(3, acc.username);
    ins.BindText(4, acc.display_name);
    ins.BindText(5, acc.role);
    ins.BindText(6, acc.status);
    ins.BindInt64(7, now);
    if (ins.Step() != SQLITE_DONE) {
      return ApiResult<ApiAccount>::Failure(
          409, "ALREADY_INITIALIZED",
          "Failed to create initial admin: " + ins.LastError());
    }
  }

  {
    Statement meta(
        ctx_->db()->Handle(),
        "INSERT OR REPLACE INTO api_meta (key, value) VALUES ('initialized', "
        "'true');");
    if (!meta.Valid() || meta.Step() != SQLITE_DONE) {
      return ApiResult<ApiAccount>::Failure(
          500, "INTERNAL_ERROR", "Failed to persist initialized flag");
    }
  }

  ctx_->log_service()->RecordOperation(
      acc.user_id, "管理员", "USER", acc.user_id, "初始化业务管理员", "",
      "ACTIVE", "username=" + acc.username, "", "127.0.0.1");

  if (!tx.Commit(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to commit: " + err);
  }
  return ApiResult<ApiAccount>::Success(acc);
}

ApiResult<ApiAccount> ApiService::RegisterAccount(
    const std::string& username, const std::string& password,
    const std::optional<std::string>& display_name) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to begin transaction: " + err);
  }

  if (!IsInitializedUnlocked()) {
    return ApiResult<ApiAccount>::Failure(409, "NOT_INITIALIZED",
                                          "Service has not been initialized");
  }

  if (FindAccountByUsernameUnlocked(username, nullptr).has_value()) {
    return ApiResult<ApiAccount>::Failure(409, "USERNAME_TAKEN",
                                          "Username is already taken");
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  User user;
  user.phone = "api:" + username;
  user.nickname = "api:" + username;
  user.password_hash = HashPassword(password);
  user.role = UserRole::kBuyer;
  user.status = AccountStatus::kActive;
  user.registered_at = now;

  auto inserted = ctx_->user_repo()->Insert(user);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ApiResult<ApiAccount>::Failure(409, "USERNAME_TAKEN",
                                          "Username is already taken");
  }

  ApiAccount acc;
  acc.id = "u" + std::to_string(*inserted.data);
  acc.user_id = *inserted.data;
  acc.username = username;
  acc.display_name = display_name.has_value() ? *display_name : username;
  acc.role = "buyer";
  acc.status = "active";
  acc.is_initial_admin = false;

  {
    Statement ins(
        ctx_->db()->Handle(),
        "INSERT INTO api_accounts "
        "(id, user_id, username, display_name, role, status, is_initial_admin, "
        "created_at) VALUES (?, ?, ?, ?, ?, ?, 0, ?);");
    if (!ins.Valid()) {
      return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                            "Failed to prepare account insert");
    }
    ins.BindText(1, acc.id);
    ins.BindInt64(2, acc.user_id);
    ins.BindText(3, acc.username);
    ins.BindText(4, acc.display_name);
    ins.BindText(5, acc.role);
    ins.BindText(6, acc.status);
    ins.BindInt64(7, now);
    if (ins.Step() != SQLITE_DONE) {
      return ApiResult<ApiAccount>::Failure(409, "USERNAME_TAKEN",
                                            "Username is already taken");
    }
  }

  ctx_->log_service()->RecordOperation(
      acc.user_id, "买家", "USER", acc.user_id, "注册账号", "", "ACTIVE",
      "username=" + acc.username, "", "127.0.0.1");

  if (!tx.Commit(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to commit: " + err);
  }
  return ApiResult<ApiAccount>::Success(acc);
}

ApiResult<std::pair<std::string, ApiAccount>> ApiService::Login(
    const std::string& username, const std::string& password) {
  std::lock_guard<std::mutex> lock(mu_);
  std::string stored_hash;
  auto acc = FindAccountByUsernameUnlocked(username, &stored_hash);
  if (!acc.has_value() || acc->status != "active" ||
      !VerifyPassword(password, stored_hash)) {
    return ApiResult<std::pair<std::string, ApiAccount>>::Failure(
        401, "INVALID_CREDENTIALS", "Invalid username, password, or account status",
        "CourseLogin realm=\"common-v1\"");
  }

  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<std::pair<std::string, ApiAccount>>::Failure(
        500, "INTERNAL_ERROR", "Failed to begin transaction: " + err);
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  std::string token;
  bool inserted = false;
  for (int attempt = 0; attempt < 5; ++attempt) {
    token = GenerateAccessToken();
    Statement ins(ctx_->db()->Handle(),
                  "INSERT INTO api_tokens (token, account_id, created_at) "
                  "VALUES (?, ?, ?);");
    if (!ins.Valid()) {
      break;
    }
    ins.BindText(1, token);
    ins.BindText(2, acc->id);
    ins.BindInt64(3, now);
    if (ins.Step() == SQLITE_DONE) {
      inserted = true;
      break;
    }
  }
  if (!inserted) {
    return ApiResult<std::pair<std::string, ApiAccount>>::Failure(
        500, "INTERNAL_ERROR", "Failed to issue access token");
  }

  if (!tx.Commit(&err)) {
    return ApiResult<std::pair<std::string, ApiAccount>>::Failure(
        500, "INTERNAL_ERROR", "Failed to commit token: " + err);
  }
  return ApiResult<std::pair<std::string, ApiAccount>>::Success(
      std::make_pair(token, *acc));
}

ApiResult<ApiAccount> ApiService::AuthenticateBearer(
    const std::string& token) const {
  std::lock_guard<std::mutex> lock(mu_);
  if (token.empty()) {
    return ApiResult<ApiAccount>::Failure(401, "UNAUTHENTICATED",
                                          "Missing bearer token", "Bearer");
  }
  Statement stmt(
      ctx_->db()->Handle(),
      "SELECT a.id, a.user_id, a.username, a.display_name, a.role, a.status, "
      "a.is_initial_admin "
      "FROM api_tokens t JOIN api_accounts a ON t.account_id = a.id "
      "WHERE t.token = ?;");
  if (!stmt.Valid()) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Database query error");
  }
  stmt.BindText(1, token);
  if (stmt.Step() != SQLITE_ROW) {
    return ApiResult<ApiAccount>::Failure(401, "UNAUTHENTICATED",
                                          "Invalid or revoked bearer token",
                                          "Bearer");
  }
  ApiAccount acc;
  acc.id = stmt.ColumnText(0);
  acc.user_id = stmt.ColumnInt64(1);
  acc.username = stmt.ColumnText(2);
  acc.display_name = stmt.ColumnText(3);
  acc.role = stmt.ColumnText(4);
  acc.status = stmt.ColumnText(5);
  acc.is_initial_admin = stmt.ColumnInt(6) != 0;
  if (acc.status != "active") {
    return ApiResult<ApiAccount>::Failure(401, "UNAUTHENTICATED",
                                          "Account is disabled", "Bearer");
  }
  return ApiResult<ApiAccount>::Success(acc);
}

ApiResult<void> ApiService::Logout(const std::string& token) {
  std::lock_guard<std::mutex> lock(mu_);
  if (token.empty()) {
    return ApiResult<void>::Failure(401, "UNAUTHENTICATED",
                                    "Missing bearer token", "Bearer");
  }
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to begin transaction: " + err);
  }

  Statement check(
      ctx_->db()->Handle(),
      "SELECT a.status FROM api_tokens t JOIN api_accounts a ON t.account_id = "
      "a.id WHERE t.token = ?;");
  if (!check.Valid()) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to prepare token check");
  }
  check.BindText(1, token);
  if (check.Step() != SQLITE_ROW || check.ColumnText(0) != "active") {
    return ApiResult<void>::Failure(401, "UNAUTHENTICATED",
                                    "Invalid or revoked bearer token",
                                    "Bearer");
  }

  Statement del(ctx_->db()->Handle(),
                "DELETE FROM api_tokens WHERE token = ?;");
  if (!del.Valid()) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to prepare token delete");
  }
  del.BindText(1, token);
  if (del.Step() != SQLITE_DONE) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to revoke token");
  }

  if (!tx.Commit(&err)) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to commit logout: " + err);
  }
  return ApiResult<void>::Success();
}

ApiResult<std::vector<ApiAccount>> ApiService::ListAccounts() const {
  std::lock_guard<std::mutex> lock(mu_);
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT id, user_id, username, display_name, role, status, "
                 "is_initial_admin FROM api_accounts ORDER BY id ASC;");
  if (!stmt.Valid()) {
    return ApiResult<std::vector<ApiAccount>>::Failure(
        500, "INTERNAL_ERROR", "Failed to query accounts");
  }
  std::vector<ApiAccount> items;
  while (stmt.Step() == SQLITE_ROW) {
    ApiAccount acc;
    acc.id = stmt.ColumnText(0);
    acc.user_id = stmt.ColumnInt64(1);
    acc.username = stmt.ColumnText(2);
    acc.display_name = stmt.ColumnText(3);
    acc.role = stmt.ColumnText(4);
    acc.status = stmt.ColumnText(5);
    acc.is_initial_admin = stmt.ColumnInt(6) != 0;
    items.push_back(std::move(acc));
  }
  return ApiResult<std::vector<ApiAccount>>::Success(std::move(items));
}

ApiResult<ApiAccount> ApiService::UpdateAccountAccess(
    const ApiAccount& actor, const std::string& target_id,
    const std::string& new_role, const std::string& new_status) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to begin transaction: " + err);
  }

  auto target = FindAccountByIdUnlocked(target_id);
  if (!target.has_value()) {
    return ApiResult<ApiAccount>::Failure(404, "NOT_FOUND",
                                          "Target account not found");
  }
  if (target->id == actor.id || target->is_initial_admin) {
    return ApiResult<ApiAccount>::Failure(
        403, "FORBIDDEN",
        "Cannot modify self or initial business administrator");
  }

  const bool changed =
      (target->role != new_role) || (target->status != new_status);
  if (changed) {
    {
      Statement upd(ctx_->db()->Handle(),
                    "UPDATE api_accounts SET role = ?, status = ? WHERE id = ?;");
      if (!upd.Valid()) {
        return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                              "Failed to prepare account update");
      }
      upd.BindText(1, new_role);
      upd.BindText(2, new_status);
      upd.BindText(3, target_id);
      if (upd.Step() != SQLITE_DONE) {
        return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                              "Failed to update account access");
      }
    }
    {
      Statement upd_user(ctx_->db()->Handle(),
                         "UPDATE users SET role = ?, status = ? WHERE id = ?;");
      if (upd_user.Valid()) {
        upd_user.BindText(1, ToDbString(ApiRoleToDomainRole(new_role)));
        upd_user.BindText(2, ToDbString(ApiStatusToDomainStatus(new_status)));
        upd_user.BindInt64(3, target->user_id);
        upd_user.Step();
      }
    }
    {
      Statement del_tok(ctx_->db()->Handle(),
                        "DELETE FROM api_tokens WHERE account_id = ?;");
      if (!del_tok.Valid()) {
        return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                              "Failed to prepare token revoke");
      }
      del_tok.BindText(1, target_id);
      if (del_tok.Step() != SQLITE_DONE) {
        return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                              "Failed to revoke target tokens");
      }
    }
    target->role = new_role;
    target->status = new_status;
  }

  if (!tx.Commit(&err)) {
    return ApiResult<ApiAccount>::Failure(500, "INTERNAL_ERROR",
                                          "Failed to commit update: " + err);
  }
  return ApiResult<ApiAccount>::Success(*target);
}

std::optional<int64_t> ApiService::EnsureDefaultLeafCategoryUnlocked(
    const ApiAccount& /*actor*/, std::string* error_out) {
  {
    Statement find_leaf(ctx_->db()->Handle(),
                        "SELECT id FROM categories WHERE level = 2 AND enabled "
                        "= 1 ORDER BY id ASC LIMIT 1;");
    if (find_leaf.Valid() && find_leaf.Step() == SQLITE_ROW) {
      return find_leaf.ColumnInt64(0);
    }
  }

  int64_t root_id = 0;
  {
    Statement find_root(ctx_->db()->Handle(),
                        "SELECT id FROM categories WHERE level = 1 AND enabled "
                        "= 1 ORDER BY id ASC LIMIT 1;");
    if (find_root.Valid() && find_root.Step() == SQLITE_ROW) {
      root_id = find_root.ColumnInt64(0);
    }
  }
  if (root_id == 0) {
    Category root;
    root.name = "默认分类";
    root.parent_id = 0;
    root.level = 1;
    root.enabled = true;
    auto res = ctx_->category_repo()->Insert(root);
    if (!res.ok || !res.data.has_value()) {
      if (error_out) *error_out = res.message;
      return std::nullopt;
    }
    root_id = *res.data;
  }

  Category leaf;
  leaf.name = "二手闲置";
  leaf.parent_id = root_id;
  leaf.level = 2;
  leaf.enabled = true;
  auto res = ctx_->category_repo()->Insert(leaf);
  if (!res.ok || !res.data.has_value()) {
    if (error_out) *error_out = res.message;
    return std::nullopt;
  }
  return *res.data;
}

ApiResult<ApiItem> ApiService::CreateItem(const ApiAccount& actor,
                                          int64_t value_cents) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                       "Failed to begin transaction: " + err);
  }

  auto leaf_cat_id = EnsureDefaultLeafCategoryUnlocked(actor, &err);
  if (!leaf_cat_id.has_value()) {
    return ApiResult<ApiItem>::Failure(
        500, "INTERNAL_ERROR", "Failed to prepare default category: " + err);
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  Goods goods;
  goods.seller_id = actor.user_id;
  goods.category_id = *leaf_cat_id;
  goods.title = "二手商品";
  goods.description = "通过公共API发布的商品";
  goods.price = static_cast<double>(value_cents) / 100.0;
  goods.condition = "九成新";
  goods.location = "校区内";
  goods.images = {};
  goods.status = GoodsStatus::kPublished;
  goods.version = 1;
  goods.created_at = now;
  goods.published_at = now;

  auto inserted = ctx_->goods_repo()->Insert(goods);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ApiResult<ApiItem>::Failure(
        500, "INTERNAL_ERROR", "Failed to insert goods: " + inserted.message);
  }
  const int64_t goods_id = *inserted.data;
  const std::string item_id = "I" + std::to_string(goods_id);

  {
    Statement upd_title(ctx_->db()->Handle(),
                        "UPDATE goods SET title = ? WHERE id = ?;");
    if (upd_title.Valid()) {
      upd_title.BindText(1, "二手商品 #" + std::to_string(goods_id));
      upd_title.BindInt64(2, goods_id);
      upd_title.Step();
    }
  }

  {
    Statement ins(ctx_->db()->Handle(),
                  "INSERT INTO api_items "
                  "(id, goods_id, value_cents, deleted, created_at, updated_at) "
                  "VALUES (?, ?, ?, 0, ?, ?);");
    if (!ins.Valid()) {
      return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                         "Failed to prepare item insert");
    }
    ins.BindText(1, item_id);
    ins.BindInt64(2, goods_id);
    ins.BindInt64(3, value_cents);
    ins.BindInt64(4, now);
    ins.BindInt64(5, now);
    if (ins.Step() != SQLITE_DONE) {
      return ApiResult<ApiItem>::Failure(
          500, "INTERNAL_ERROR", "Failed to insert api_item: " + ins.LastError());
    }
  }

  ctx_->log_service()->RecordOperation(
      actor.user_id, "管理员", "GOODS", goods_id, "API新增商品", "",
      "PUBLISHED", "value_cents=" + std::to_string(value_cents), "",
      "127.0.0.1");

  if (!tx.Commit(&err)) {
    return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                       "Failed to commit item: " + err);
  }
  return ApiResult<ApiItem>::Success(ApiItem{item_id, goods_id, value_cents});
}

ApiResult<std::vector<ApiItem>> ApiService::ListItems() const {
  std::lock_guard<std::mutex> lock(mu_);
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT id, goods_id, value_cents FROM api_items "
                 "WHERE deleted = 0 ORDER BY goods_id ASC;");
  if (!stmt.Valid()) {
    return ApiResult<std::vector<ApiItem>>::Failure(500, "INTERNAL_ERROR",
                                                    "Failed to query items");
  }
  std::vector<ApiItem> items;
  while (stmt.Step() == SQLITE_ROW) {
    ApiItem it;
    it.id = stmt.ColumnText(0);
    it.goods_id = stmt.ColumnInt64(1);
    it.value_cents = stmt.ColumnInt64(2);
    items.push_back(std::move(it));
  }
  return ApiResult<std::vector<ApiItem>>::Success(std::move(items));
}

ApiResult<ApiItem> ApiService::GetItem(const std::string& item_id) const {
  std::lock_guard<std::mutex> lock(mu_);
  Statement stmt(ctx_->db()->Handle(),
                 "SELECT id, goods_id, value_cents FROM api_items "
                 "WHERE id = ? AND deleted = 0;");
  if (!stmt.Valid()) {
    return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                       "Failed to query item");
  }
  stmt.BindText(1, item_id);
  if (stmt.Step() != SQLITE_ROW) {
    return ApiResult<ApiItem>::Failure(404, "NOT_FOUND", "Item not found");
  }
  ApiItem it;
  it.id = stmt.ColumnText(0);
  it.goods_id = stmt.ColumnInt64(1);
  it.value_cents = stmt.ColumnInt64(2);
  return ApiResult<ApiItem>::Success(it);
}

ApiResult<ApiItem> ApiService::UpdateItem(const ApiAccount& actor,
                                          const std::string& item_id,
                                          int64_t value_cents) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                       "Failed to begin transaction: " + err);
  }

  int64_t goods_id = 0;
  int64_t old_value = 0;
  {
    Statement find(ctx_->db()->Handle(),
                   "SELECT goods_id, value_cents FROM api_items "
                   "WHERE id = ? AND deleted = 0;");
    if (!find.Valid()) {
      return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                         "Failed to prepare item lookup");
    }
    find.BindText(1, item_id);
    if (find.Step() != SQLITE_ROW) {
      return ApiResult<ApiItem>::Failure(404, "NOT_FOUND", "Item not found");
    }
    goods_id = find.ColumnInt64(0);
    old_value = find.ColumnInt64(1);
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  {
    Statement upd(ctx_->db()->Handle(),
                  "UPDATE api_items SET value_cents = ?, updated_at = ? "
                  "WHERE id = ?;");
    if (!upd.Valid()) {
      return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                         "Failed to prepare item update");
    }
    upd.BindInt64(1, value_cents);
    upd.BindInt64(2, now);
    upd.BindText(3, item_id);
    if (upd.Step() != SQLITE_DONE) {
      return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                         "Failed to update item");
    }
  }
  {
    Statement upd_goods(ctx_->db()->Handle(),
                        "UPDATE goods SET price = ?, version = version + 1 "
                        "WHERE id = ?;");
    if (upd_goods.Valid()) {
      upd_goods.BindDouble(1, static_cast<double>(value_cents) / 100.0);
      upd_goods.BindInt64(2, goods_id);
      upd_goods.Step();
    }
  }

  ctx_->log_service()->RecordOperation(
      actor.user_id, "管理员", "GOODS", goods_id, "API修改商品金额",
      std::to_string(old_value), std::to_string(value_cents), "", "",
      "127.0.0.1");

  if (!tx.Commit(&err)) {
    return ApiResult<ApiItem>::Failure(500, "INTERNAL_ERROR",
                                       "Failed to commit item update: " + err);
  }
  return ApiResult<ApiItem>::Success(ApiItem{item_id, goods_id, value_cents});
}

ApiResult<void> ApiService::DeleteItem(const ApiAccount& actor,
                                       const std::string& item_id) {
  std::lock_guard<std::mutex> lock(mu_);
  ScopedTransaction tx(ctx_->db());
  std::string err;
  if (!tx.Begin(&err)) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to begin transaction: " + err);
  }

  int64_t goods_id = 0;
  {
    Statement find(ctx_->db()->Handle(),
                   "SELECT goods_id FROM api_items WHERE id = ? AND deleted = 0;");
    if (!find.Valid()) {
      return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                      "Failed to prepare item lookup");
    }
    find.BindText(1, item_id);
    if (find.Step() != SQLITE_ROW) {
      return ApiResult<void>::Failure(404, "NOT_FOUND", "Item not found");
    }
    goods_id = find.ColumnInt64(0);
  }

  const int64_t now = ctx_->clock()->NowEpochSeconds();
  {
    Statement del(ctx_->db()->Handle(),
                  "UPDATE api_items SET deleted = 1, updated_at = ? WHERE id = ?;");
    if (!del.Valid()) {
      return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                      "Failed to prepare item delete");
    }
    del.BindInt64(1, now);
    del.BindText(2, item_id);
    if (del.Step() != SQLITE_DONE) {
      return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                      "Failed to delete item");
    }
  }
  {
    Statement upd_goods(ctx_->db()->Handle(),
                        "UPDATE goods SET status = 'TAKEN_DOWN', version = "
                        "version + 1 WHERE id = ?;");
    if (upd_goods.Valid()) {
      upd_goods.BindInt64(1, goods_id);
      upd_goods.Step();
    }
  }

  ctx_->log_service()->RecordOperation(
      actor.user_id, "管理员", "GOODS", goods_id, "API删除商品", "PUBLISHED",
      "TAKEN_DOWN", "", "", "127.0.0.1");

  if (!tx.Commit(&err)) {
    return ApiResult<void>::Failure(500, "INTERNAL_ERROR",
                                    "Failed to commit item delete: " + err);
  }
  return ApiResult<void>::Success();
}

}  // namespace api
}  // namespace secondhand
