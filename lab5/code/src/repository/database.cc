// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/repository/database.h"

#include <string>

namespace secondhand {

Database::Database() : db_(nullptr) {}

Database::~Database() {
  Close();
}

bool Database::Open(const std::string& path, std::string* error_out) {
  Close();
  const int rc = sqlite3_open(path.c_str(), &db_);
  if (rc != SQLITE_OK) {
    if (error_out != nullptr) {
      *error_out = db_ != nullptr ? sqlite3_errmsg(db_) : "无法打开数据库";
    }
    Close();
    return false;
  }
  path_ = path;
  sqlite3_busy_timeout(db_, 5000);
  if (!Execute("PRAGMA journal_mode = WAL;", error_out)) {
    Close();
    return false;
  }
  if (!Execute("PRAGMA synchronous = NORMAL;", error_out)) {
    Close();
    return false;
  }
  if (!Execute("PRAGMA foreign_keys = ON;", error_out)) {
    Close();
    return false;
  }
  return true;
}

void Database::Close() {
  if (db_ != nullptr) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
}

bool Database::IsOpen() const {
  return db_ != nullptr;
}

const std::string& Database::Path() const {
  return path_;
}

bool Database::Execute(const std::string& sql, std::string* error_out) {
  if (db_ == nullptr) {
    if (error_out != nullptr) {
      *error_out = "数据库未打开";
    }
    return false;
  }
  char* errmsg = nullptr;
  const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errmsg);
  if (rc != SQLITE_OK) {
    if (error_out != nullptr) {
      *error_out = errmsg != nullptr ? errmsg : "SQL执行失败";
    }
    if (errmsg != nullptr) {
      sqlite3_free(errmsg);
    }
    return false;
  }
  return true;
}

bool Database::InitializeSchema(std::string* error_out) {
  static const char* kSchemaSql = R"SQL(
CREATE TABLE IF NOT EXISTS users (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  phone TEXT NOT NULL UNIQUE,
  nickname TEXT NOT NULL UNIQUE,
  password_hash TEXT NOT NULL,
  role TEXT NOT NULL DEFAULT 'BUYER',
  status TEXT NOT NULL DEFAULT 'ACTIVE',
  login_fail_count INTEGER NOT NULL DEFAULT 0,
  lock_until INTEGER NOT NULL DEFAULT 0,
  violation_count INTEGER NOT NULL DEFAULT 0,
  report_ban_until INTEGER NOT NULL DEFAULT 0,
  registered_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS categories (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL,
  parent_id INTEGER NOT NULL DEFAULT 0,
  level INTEGER NOT NULL DEFAULT 1,
  enabled INTEGER NOT NULL DEFAULT 1,
  UNIQUE(name, parent_id)
);

CREATE TABLE IF NOT EXISTS goods (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  seller_id INTEGER NOT NULL,
  category_id INTEGER NOT NULL,
  title TEXT NOT NULL,
  description TEXT NOT NULL,
  price REAL NOT NULL,
  condition_desc TEXT NOT NULL,
  location TEXT NOT NULL,
  images TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL DEFAULT 'DRAFT',
  review_opinion TEXT NOT NULL DEFAULT '',
  version INTEGER NOT NULL DEFAULT 1,
  created_at INTEGER NOT NULL,
  published_at INTEGER NOT NULL DEFAULT 0,
  FOREIGN KEY(seller_id) REFERENCES users(id),
  FOREIGN KEY(category_id) REFERENCES categories(id)
);

CREATE TABLE IF NOT EXISTS reservations (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  goods_id INTEGER NOT NULL,
  buyer_id INTEGER NOT NULL,
  seller_id INTEGER NOT NULL,
  status TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  seller_delivered_at INTEGER NOT NULL DEFAULT 0,
  meeting_time TEXT NOT NULL DEFAULT '',
  meeting_place TEXT NOT NULL DEFAULT '',
  buyer_message TEXT NOT NULL DEFAULT '',
  reject_reason TEXT NOT NULL DEFAULT '',
  cancelled_by INTEGER NOT NULL DEFAULT 0,
  cancelled_at INTEGER NOT NULL DEFAULT 0,
  completed_at INTEGER NOT NULL DEFAULT 0,
  deal_price REAL NOT NULL DEFAULT 0,
  request_id TEXT NOT NULL UNIQUE,
  version INTEGER NOT NULL DEFAULT 1,
  reminder_48h_sent INTEGER NOT NULL DEFAULT 0,
  FOREIGN KEY(goods_id) REFERENCES goods(id),
  FOREIGN KEY(buyer_id) REFERENCES users(id),
  FOREIGN KEY(seller_id) REFERENCES users(id)
);

-- REQ-013 & REQ-019: Database-level uniqueness guard for active reservations.
CREATE UNIQUE INDEX IF NOT EXISTS idx_reservations_one_active_per_goods
  ON reservations(goods_id)
  WHERE status IN ('WAIT_SELLER', 'WAIT_BUYER');

CREATE UNIQUE INDEX IF NOT EXISTS idx_reservations_one_active_per_buyer_goods
  ON reservations(goods_id, buyer_id)
  WHERE status IN ('WAIT_SELLER', 'WAIT_BUYER');

CREATE TABLE IF NOT EXISTS reports (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  reporter_id INTEGER NOT NULL,
  target_type TEXT NOT NULL,
  target_id INTEGER NOT NULL,
  reservation_id INTEGER NOT NULL DEFAULT 0,
  reason TEXT NOT NULL,
  description TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL DEFAULT 'PENDING',
  created_at INTEGER NOT NULL,
  responded_at INTEGER NOT NULL DEFAULT 0,
  handled_at INTEGER NOT NULL DEFAULT 0,
  handler_id INTEGER NOT NULL DEFAULT 0,
  result TEXT NOT NULL DEFAULT '',
  FOREIGN KEY(reporter_id) REFERENCES users(id)
);

CREATE TABLE IF NOT EXISTS penalties (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id INTEGER NOT NULL,
  type TEXT NOT NULL,
  reason TEXT NOT NULL,
  operator_id INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  revoked_at INTEGER NOT NULL DEFAULT 0,
  FOREIGN KEY(user_id) REFERENCES users(id)
);

CREATE TABLE IF NOT EXISTS appeals (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id INTEGER NOT NULL,
  penalty_id INTEGER NOT NULL DEFAULT 0,
  goods_id INTEGER NOT NULL DEFAULT 0,
  reason TEXT NOT NULL,
  status TEXT NOT NULL DEFAULT 'PENDING',
  reviewer_id INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL,
  reviewed_at INTEGER NOT NULL DEFAULT 0,
  FOREIGN KEY(user_id) REFERENCES users(id)
);

CREATE TABLE IF NOT EXISTS operation_logs (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  log_type TEXT NOT NULL DEFAULT 'OPERATION',
  operator_id INTEGER NOT NULL DEFAULT 0,
  operator_role TEXT NOT NULL,
  target_type TEXT NOT NULL,
  target_id INTEGER NOT NULL DEFAULT 0,
  action TEXT NOT NULL,
  before_state TEXT NOT NULL DEFAULT '',
  after_state TEXT NOT NULL DEFAULT '',
  reason TEXT NOT NULL DEFAULT '',
  internal_note TEXT NOT NULL DEFAULT '',
  source_ip TEXT NOT NULL DEFAULT '127.0.0.1',
  created_at INTEGER NOT NULL,
  revoke_deadline INTEGER NOT NULL DEFAULT 0,
  revoked_at INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS notifications (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id INTEGER NOT NULL,
  type TEXT NOT NULL,
  content TEXT NOT NULL,
  is_read INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL,
  expire_at INTEGER NOT NULL,
  FOREIGN KEY(user_id) REFERENCES users(id)
);

CREATE TABLE IF NOT EXISTS api_meta (
  key TEXT PRIMARY KEY,
  value TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS api_accounts (
  id TEXT PRIMARY KEY,
  user_id INTEGER NOT NULL UNIQUE,
  username TEXT NOT NULL UNIQUE,
  display_name TEXT NOT NULL,
  role TEXT NOT NULL,
  status TEXT NOT NULL,
  is_initial_admin INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL,
  FOREIGN KEY(user_id) REFERENCES users(id)
);

CREATE TABLE IF NOT EXISTS api_tokens (
  token TEXT PRIMARY KEY,
  account_id TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  FOREIGN KEY(account_id) REFERENCES api_accounts(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS api_items (
  id TEXT PRIMARY KEY,
  goods_id INTEGER NOT NULL UNIQUE,
  value_cents INTEGER NOT NULL,
  deleted INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY(goods_id) REFERENCES goods(id)
);
)SQL";
  return Execute(kSchemaSql, error_out);
}

sqlite3* Database::Handle() const {
  return db_;
}

int64_t Database::LastInsertRowId() const {
  return db_ != nullptr ? sqlite3_last_insert_rowid(db_) : 0;
}

int Database::Changes() const {
  return db_ != nullptr ? sqlite3_changes(db_) : 0;
}

bool Database::BeginTransaction(std::string* error_out) {
  return Execute("BEGIN IMMEDIATE TRANSACTION;", error_out);
}

bool Database::CommitTransaction(std::string* error_out) {
  return Execute("COMMIT;", error_out);
}

void Database::RollbackTransaction() {
  std::string ignored;
  Execute("ROLLBACK;", &ignored);
}

ScopedTransaction::ScopedTransaction(Database* db)
    : db_(db), active_(false) {}

ScopedTransaction::~ScopedTransaction() {
  if (active_ && db_ != nullptr) {
    db_->RollbackTransaction();
  }
}

bool ScopedTransaction::Begin(std::string* error_out) {
  if (db_ == nullptr) {
    return false;
  }
  if (db_->BeginTransaction(error_out)) {
    active_ = true;
    return true;
  }
  return false;
}

bool ScopedTransaction::Commit(std::string* error_out) {
  if (!active_ || db_ == nullptr) {
    return false;
  }
  const bool ok = db_->CommitTransaction(error_out);
  if (ok) {
    active_ = false;
  }
  return ok;
}

Statement::Statement(sqlite3* db, const std::string& sql)
    : db_(db), stmt_(nullptr) {
  if (db_ != nullptr) {
    sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr);
  }
}

Statement::~Statement() {
  if (stmt_ != nullptr) {
    sqlite3_finalize(stmt_);
  }
}

bool Statement::Valid() const {
  return stmt_ != nullptr;
}

std::string Statement::LastError() const {
  return db_ != nullptr ? sqlite3_errmsg(db_) : "数据库未打开";
}

void Statement::BindInt(int index, int value) {
  sqlite3_bind_int(stmt_, index, value);
}

void Statement::BindInt64(int index, int64_t value) {
  sqlite3_bind_int64(stmt_, index, value);
}

void Statement::BindDouble(int index, double value) {
  sqlite3_bind_double(stmt_, index, value);
}

void Statement::BindText(int index, const std::string& value) {
  sqlite3_bind_text(stmt_, index, value.c_str(), -1, SQLITE_TRANSIENT);
}

void Statement::BindNull(int index) {
  sqlite3_bind_null(stmt_, index);
}

int Statement::Step() {
  return sqlite3_step(stmt_);
}

int Statement::ColumnInt(int col) const {
  return sqlite3_column_int(stmt_, col);
}

int64_t Statement::ColumnInt64(int col) const {
  return sqlite3_column_int64(stmt_, col);
}

double Statement::ColumnDouble(int col) const {
  return sqlite3_column_double(stmt_, col);
}

std::string Statement::ColumnText(int col) const {
  const unsigned char* txt = sqlite3_column_text(stmt_, col);
  return txt != nullptr ? reinterpret_cast<const char*>(txt) : "";
}

bool Statement::ColumnIsNull(int col) const {
  return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
}

}  // namespace secondhand
