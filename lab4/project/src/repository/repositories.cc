// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/repository/repositories.h"

#include <sstream>
#include <string>
#include <vector>

#include "secondhand/common/security.h"

namespace secondhand {

// ==================== UserRepository ====================

UserRepository::UserRepository(Database* db) : db_(db) {}

ServiceResult<int64_t> UserRepository::Insert(const User& user) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO users(phone, nickname, password_hash, role, status, "
                 "login_fail_count, lock_until, violation_count, report_ban_until, "
                 "registered_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindText(1, user.phone);
  stmt.BindText(2, user.nickname);
  stmt.BindText(3, user.password_hash);
  stmt.BindText(4, ToDbString(user.role));
  stmt.BindText(5, ToDbString(user.status));
  stmt.BindInt(6, user.login_fail_count);
  stmt.BindInt64(7, user.lock_until);
  stmt.BindInt(8, user.violation_count);
  stmt.BindInt64(9, user.report_ban_until);
  stmt.BindInt64(10, user.registered_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

int UserRepository::CountSellerGoods(int64_t user_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM goods WHERE seller_id = ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, user_id);
  if (stmt.Step() == SQLITE_ROW) {
    return stmt.ColumnInt(0);
  }
  return 0;
}

User UserRepository::MapRow(const Statement& stmt) const {
  User u;
  u.id = stmt.ColumnInt64(0);
  u.phone = stmt.ColumnText(1);
  u.nickname = stmt.ColumnText(2);
  u.password_hash = stmt.ColumnText(3);
  u.role = ParseUserRole(stmt.ColumnText(4));
  u.status = ParseAccountStatus(stmt.ColumnText(5));
  u.login_fail_count = stmt.ColumnInt(6);
  u.lock_until = stmt.ColumnInt64(7);
  u.violation_count = stmt.ColumnInt(8);
  u.report_ban_until = stmt.ColumnInt64(9);
  u.registered_at = stmt.ColumnInt64(10);
  u.published_goods_count = CountSellerGoods(u.id);
  return u;
}

std::optional<User> UserRepository::FindById(int64_t user_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, phone, nickname, password_hash, role, status, "
                 "login_fail_count, lock_until, violation_count, report_ban_until, "
                 "registered_at FROM users WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, user_id);
  if (stmt.Step() == SQLITE_ROW) {
    return MapRow(stmt);
  }
  return std::nullopt;
}

std::optional<User> UserRepository::FindByPhone(const std::string& phone) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, phone, nickname, password_hash, role, status, "
                 "login_fail_count, lock_until, violation_count, report_ban_until, "
                 "registered_at FROM users WHERE phone = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindText(1, phone);
  if (stmt.Step() == SQLITE_ROW) {
    return MapRow(stmt);
  }
  return std::nullopt;
}

std::optional<User> UserRepository::FindByNickname(
    const std::string& nickname) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, phone, nickname, password_hash, role, status, "
                 "login_fail_count, lock_until, violation_count, report_ban_until, "
                 "registered_at FROM users WHERE nickname = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindText(1, nickname);
  if (stmt.Step() == SQLITE_ROW) {
    return MapRow(stmt);
  }
  return std::nullopt;
}

std::vector<User> UserRepository::FindAll() const {
  std::vector<User> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, phone, nickname, password_hash, role, status, "
                 "login_fail_count, lock_until, violation_count, report_ban_until, "
                 "registered_at FROM users ORDER BY id ASC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) {
    out.push_back(MapRow(stmt));
  }
  return out;
}

bool UserRepository::UpdatePasswordHash(int64_t user_id,
                                        const std::string& password_hash) {
  Statement stmt(db_->Handle(),
                 "UPDATE users SET password_hash = ?, login_fail_count = 0, "
                 "lock_until = 0 WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, password_hash);
  stmt.BindInt64(2, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool UserRepository::UpdateLoginFailure(int64_t user_id,
                                        int fail_count,
                                        int64_t lock_until) {
  Statement stmt(db_->Handle(),
                 "UPDATE users SET login_fail_count = ?, lock_until = ? "
                 "WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt(1, fail_count);
  stmt.BindInt64(2, lock_until);
  stmt.BindInt64(3, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool UserRepository::UpdateStatus(int64_t user_id, AccountStatus status) {
  Statement stmt(db_->Handle(), "UPDATE users SET status = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, ToDbString(status));
  stmt.BindInt64(2, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool UserRepository::IncrementViolationCount(int64_t user_id) {
  Statement stmt(db_->Handle(),
                 "UPDATE users SET violation_count = violation_count + 1 "
                 "WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool UserRepository::UpdateReportBanUntil(int64_t user_id, int64_t ban_until) {
  Statement stmt(db_->Handle(),
                 "UPDATE users SET report_ban_until = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, ban_until);
  stmt.BindInt64(2, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool UserRepository::DeregisterUser(int64_t user_id,
                                    const std::string& masked_phone) {
  Statement stmt(db_->Handle(),
                 "UPDATE users SET status = 'DEREGISTERED', phone = ? "
                 "WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, masked_phone);
  stmt.BindInt64(2, user_id);
  return stmt.Step() == SQLITE_DONE;
}

// ==================== CategoryRepository ====================

CategoryRepository::CategoryRepository(Database* db) : db_(db) {}

ServiceResult<int64_t> CategoryRepository::Insert(const Category& category) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO categories(name, parent_id, level, enabled) "
                 "VALUES(?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindText(1, category.name);
  stmt.BindInt64(2, category.parent_id);
  stmt.BindInt(3, category.level);
  stmt.BindInt(4, category.enabled ? 1 : 0);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<Category> CategoryRepository::FindById(int64_t category_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, name, parent_id, level, enabled "
                 "FROM categories WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, category_id);
  if (stmt.Step() == SQLITE_ROW) {
    Category c;
    c.id = stmt.ColumnInt64(0);
    c.name = stmt.ColumnText(1);
    c.parent_id = stmt.ColumnInt64(2);
    c.level = stmt.ColumnInt(3);
    c.enabled = stmt.ColumnInt(4) != 0;
    c.goods_count = CountGoodsInCategory(c.id);
    return c;
  }
  return std::nullopt;
}

std::vector<Category> CategoryRepository::FindAll() const {
  std::vector<Category> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, name, parent_id, level, enabled "
                 "FROM categories ORDER BY level ASC, parent_id ASC, id ASC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) {
    Category c;
    c.id = stmt.ColumnInt64(0);
    c.name = stmt.ColumnText(1);
    c.parent_id = stmt.ColumnInt64(2);
    c.level = stmt.ColumnInt(3);
    c.enabled = stmt.ColumnInt(4) != 0;
    c.goods_count = CountGoodsInCategory(c.id);
    out.push_back(c);
  }
  return out;
}

bool CategoryRepository::Update(int64_t category_id,
                                const std::string& name,
                                bool enabled) {
  Statement stmt(db_->Handle(),
                 "UPDATE categories SET name = ?, enabled = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, name);
  stmt.BindInt(2, enabled ? 1 : 0);
  stmt.BindInt64(3, category_id);
  return stmt.Step() == SQLITE_DONE;
}

bool CategoryRepository::DeleteById(int64_t category_id) {
  Statement stmt(db_->Handle(), "DELETE FROM categories WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, category_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() > 0;
}

int CategoryRepository::CountGoodsInCategory(int64_t category_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM goods WHERE category_id = ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, category_id);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

int CategoryRepository::CountChildren(int64_t category_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM categories WHERE parent_id = ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, category_id);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

// ==================== GoodsRepository ====================

GoodsRepository::GoodsRepository(Database* db) : db_(db) {}

Goods GoodsRepository::MapRow(const Statement& stmt) {
  Goods g;
  g.id = stmt.ColumnInt64(0);
  g.seller_id = stmt.ColumnInt64(1);
  g.category_id = stmt.ColumnInt64(2);
  g.title = stmt.ColumnText(3);
  g.description = stmt.ColumnText(4);
  g.price = stmt.ColumnDouble(5);
  g.condition = stmt.ColumnText(6);
  g.location = stmt.ColumnText(7);
  g.images = SplitStrings(stmt.ColumnText(8), '|');
  g.status = ParseGoodsStatus(stmt.ColumnText(9));
  g.review_opinion = stmt.ColumnText(10);
  g.version = stmt.ColumnInt(11);
  g.created_at = stmt.ColumnInt64(12);
  g.published_at = stmt.ColumnInt64(13);
  return g;
}

ServiceResult<int64_t> GoodsRepository::Insert(const Goods& goods) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO goods(seller_id, category_id, title, description, price, "
                 "condition_desc, location, images, status, review_opinion, version, "
                 "created_at, published_at) "
                 "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, goods.seller_id);
  stmt.BindInt64(2, goods.category_id);
  stmt.BindText(3, goods.title);
  stmt.BindText(4, goods.description);
  stmt.BindDouble(5, goods.price);
  stmt.BindText(6, goods.condition);
  stmt.BindText(7, goods.location);
  stmt.BindText(8, JoinStrings(goods.images, '|'));
  stmt.BindText(9, ToDbString(goods.status));
  stmt.BindText(10, goods.review_opinion);
  stmt.BindInt(11, goods.version);
  stmt.BindInt64(12, goods.created_at);
  stmt.BindInt64(13, goods.published_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<Goods> GoodsRepository::FindById(int64_t goods_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, seller_id, category_id, title, description, price, "
                 "condition_desc, location, images, status, review_opinion, version, "
                 "created_at, published_at FROM goods WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, goods_id);
  if (stmt.Step() == SQLITE_ROW) {
    return MapRow(stmt);
  }
  return std::nullopt;
}

std::vector<Goods> GoodsRepository::FindBySeller(int64_t seller_id) const {
  std::vector<Goods> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, seller_id, category_id, title, description, price, "
                 "condition_desc, location, images, status, review_opinion, version, "
                 "created_at, published_at FROM goods WHERE seller_id = ? "
                 "ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, seller_id);
  while (stmt.Step() == SQLITE_ROW) {
    out.push_back(MapRow(stmt));
  }
  return out;
}

std::vector<Goods> GoodsRepository::FindByStatus(GoodsStatus status) const {
  std::vector<Goods> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, seller_id, category_id, title, description, price, "
                 "condition_desc, location, images, status, review_opinion, version, "
                 "created_at, published_at FROM goods WHERE status = ? "
                 "ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindText(1, ToDbString(status));
  while (stmt.Step() == SQLITE_ROW) {
    out.push_back(MapRow(stmt));
  }
  return out;
}

std::vector<Goods> GoodsRepository::FindAll() const {
  std::vector<Goods> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, seller_id, category_id, title, description, price, "
                 "condition_desc, location, images, status, review_opinion, version, "
                 "created_at, published_at FROM goods ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) {
    out.push_back(MapRow(stmt));
  }
  return out;
}

bool GoodsRepository::ConditionalUpdateStatus(int64_t goods_id,
                                              GoodsStatus expected_status,
                                              int expected_version,
                                              GoodsStatus next_status,
                                              int64_t published_at_update) {
  std::string sql =
      "UPDATE goods SET status = ?, version = version + 1";
  if (published_at_update >= 0) {
    sql += ", published_at = ?";
  }
  sql += " WHERE id = ? AND status = ? AND version = ?;";

  Statement stmt(db_->Handle(), sql);
  if (!stmt.Valid()) return false;
  int idx = 1;
  stmt.BindText(idx++, ToDbString(next_status));
  if (published_at_update >= 0) {
    stmt.BindInt64(idx++, published_at_update);
  }
  stmt.BindInt64(idx++, goods_id);
  stmt.BindText(idx++, ToDbString(expected_status));
  stmt.BindInt(idx++, expected_version);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool GoodsRepository::UpdateStatusAndOpinion(int64_t goods_id,
                                             GoodsStatus next_status,
                                             const std::string& review_opinion,
                                             int64_t published_at_update) {
  std::string sql =
      "UPDATE goods SET status = ?, review_opinion = ?, version = version + 1";
  if (published_at_update >= 0) {
    sql += ", published_at = ?";
  }
  sql += " WHERE id = ?;";

  Statement stmt(db_->Handle(), sql);
  if (!stmt.Valid()) return false;
  int idx = 1;
  stmt.BindText(idx++, ToDbString(next_status));
  stmt.BindText(idx++, review_opinion);
  if (published_at_update >= 0) {
    stmt.BindInt64(idx++, published_at_update);
  }
  stmt.BindInt64(idx++, goods_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool GoodsRepository::UpdateContent(const Goods& goods) {
  Statement stmt(db_->Handle(),
                 "UPDATE goods SET category_id = ?, title = ?, description = ?, "
                 "price = ?, condition_desc = ?, location = ?, images = ?, "
                 "version = version + 1 WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, goods.category_id);
  stmt.BindText(2, goods.title);
  stmt.BindText(3, goods.description);
  stmt.BindDouble(4, goods.price);
  stmt.BindText(5, goods.condition);
  stmt.BindText(6, goods.location);
  stmt.BindText(7, JoinStrings(goods.images, '|'));
  stmt.BindInt64(8, goods.id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

int GoodsRepository::CountPublishedRecentlyBySeller(int64_t seller_id,
                                                    int64_t since_epoch) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM goods WHERE seller_id = ? AND created_at >= ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, seller_id);
  stmt.BindInt64(2, since_epoch);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

SearchPage GoodsRepository::Search(const GoodsQuery& query) const {
  SearchPage page;
  page.page = query.page < 1 ? 1 : query.page;
  page.page_size = query.page_size < 1 ? 20 : (query.page_size > 200 ? 200 : query.page_size);

  std::ostringstream where;
  where << " WHERE 1=1";
  std::vector<std::string> text_binds;
  std::vector<double> double_binds;
  std::vector<int64_t> int64_binds;
  enum class BindKind { kText, kDouble, kInt64 };
  std::vector<BindKind> bind_order;

  if (query.status.has_value()) {
    where << " AND g.status = ?";
    bind_order.push_back(BindKind::kText);
    text_binds.push_back(ToDbString(*query.status));
  }
  if (query.category_id > 0) {
    where << " AND (g.category_id = ? OR g.category_id IN "
             "(SELECT id FROM categories WHERE parent_id = ?))";
    bind_order.push_back(BindKind::kInt64);
    int64_binds.push_back(query.category_id);
    bind_order.push_back(BindKind::kInt64);
    int64_binds.push_back(query.category_id);
  }
  if (query.min_price >= 0.0) {
    where << " AND g.price >= ?";
    bind_order.push_back(BindKind::kDouble);
    double_binds.push_back(query.min_price);
  }
  if (query.max_price > 0.0) {
    where << " AND g.price <= ?";
    bind_order.push_back(BindKind::kDouble);
    double_binds.push_back(query.max_price);
  }
  if (!query.condition.empty()) {
    where << " AND g.condition_desc = ?";
    bind_order.push_back(BindKind::kText);
    text_binds.push_back(query.condition);
  }
  if (!query.location.empty()) {
    where << " AND g.location LIKE ?";
    bind_order.push_back(BindKind::kText);
    text_binds.push_back("%" + query.location + "%");
  }

  // REQ-017: Multiple keywords separated by whitespace are combined with OR.
  const std::vector<std::string> words = SplitKeywords(query.keywords);
  if (!words.empty()) {
    where << " AND (";
    for (size_t i = 0; i < words.size(); ++i) {
      if (i > 0) where << " OR ";
      where << "(g.title LIKE ? OR g.description LIKE ?)";
      const std::string pattern = "%" + words[i] + "%";
      bind_order.push_back(BindKind::kText);
      text_binds.push_back(pattern);
      bind_order.push_back(BindKind::kText);
      text_binds.push_back(pattern);
    }
    where << ")";
  }

  auto bind_all = [&](Statement* stmt) {
    size_t ti = 0;
    size_t di = 0;
    size_t ii = 0;
    int col = 1;
    for (BindKind kind : bind_order) {
      if (kind == BindKind::kText) {
        stmt->BindText(col++, text_binds[ti++]);
      } else if (kind == BindKind::kDouble) {
        stmt->BindDouble(col++, double_binds[di++]);
      } else {
        stmt->BindInt64(col++, int64_binds[ii++]);
      }
    }
    return col;
  };

  {
    Statement count_stmt(db_->Handle(),
                         "SELECT COUNT(*) FROM goods g" + where.str() + ";");
    if (count_stmt.Valid()) {
      bind_all(&count_stmt);
      if (count_stmt.Step() == SQLITE_ROW) {
        page.total_count = count_stmt.ColumnInt(0);
      }
    }
  }

  std::string order_by = " ORDER BY g.published_at DESC, g.id DESC";
  if (query.sort_by == "price_asc") {
    order_by = " ORDER BY g.price ASC, g.id DESC";
  } else if (query.sort_by == "price_desc") {
    order_by = " ORDER BY g.price DESC, g.id DESC";
  } else if (query.sort_by == "condition") {
    order_by = " ORDER BY g.condition_desc ASC, g.published_at DESC";
  }

  const std::string select_sql =
      "SELECT g.id, g.seller_id, g.category_id, g.title, g.description, g.price, "
      "g.condition_desc, g.location, g.images, g.status, g.review_opinion, g.version, "
      "g.created_at, g.published_at FROM goods g" +
      where.str() + order_by + " LIMIT ? OFFSET ?;";

  Statement stmt(db_->Handle(), select_sql);
  if (stmt.Valid()) {
    int col = bind_all(&stmt);
    // Fixed CWE-190 (Signed Integer Overflow): compute SQLite OFFSET in 64-bit int64_t.
    const int64_t offset =
        static_cast<int64_t>(page.page - 1) * static_cast<int64_t>(page.page_size);
    stmt.BindInt(col++, page.page_size);
    stmt.BindInt64(col++, offset);
    while (stmt.Step() == SQLITE_ROW) {
      page.items.push_back(MapRow(stmt));
    }
  }
  return page;
}

// ==================== ReservationRepository ====================

ReservationRepository::ReservationRepository(Database* db) : db_(db) {}

Reservation ReservationRepository::MapRow(const Statement& stmt) {
  Reservation r;
  r.id = stmt.ColumnInt64(0);
  r.goods_id = stmt.ColumnInt64(1);
  r.buyer_id = stmt.ColumnInt64(2);
  r.seller_id = stmt.ColumnInt64(3);
  r.status = ParseReservationStatus(stmt.ColumnText(4));
  r.created_at = stmt.ColumnInt64(5);
  r.seller_delivered_at = stmt.ColumnInt64(6);
  r.meeting_time = stmt.ColumnText(7);
  r.meeting_place = stmt.ColumnText(8);
  r.buyer_message = stmt.ColumnText(9);
  r.reject_reason = stmt.ColumnText(10);
  r.cancelled_by = stmt.ColumnInt64(11);
  r.cancelled_at = stmt.ColumnInt64(12);
  r.completed_at = stmt.ColumnInt64(13);
  r.deal_price = stmt.ColumnDouble(14);
  r.request_id = stmt.ColumnText(15);
  r.version = stmt.ColumnInt(16);
  r.reminder_48h_sent = stmt.ColumnInt(17) != 0;
  return r;
}

ServiceResult<int64_t> ReservationRepository::Insert(
    const Reservation& reservation) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO reservations(goods_id, buyer_id, seller_id, status, "
                 "created_at, seller_delivered_at, meeting_time, meeting_place, "
                 "buyer_message, reject_reason, cancelled_by, cancelled_at, "
                 "completed_at, deal_price, request_id, version, reminder_48h_sent) "
                 "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, reservation.goods_id);
  stmt.BindInt64(2, reservation.buyer_id);
  stmt.BindInt64(3, reservation.seller_id);
  stmt.BindText(4, ToDbString(reservation.status));
  stmt.BindInt64(5, reservation.created_at);
  stmt.BindInt64(6, reservation.seller_delivered_at);
  stmt.BindText(7, reservation.meeting_time);
  stmt.BindText(8, reservation.meeting_place);
  stmt.BindText(9, reservation.buyer_message);
  stmt.BindText(10, reservation.reject_reason);
  stmt.BindInt64(11, reservation.cancelled_by);
  stmt.BindInt64(12, reservation.cancelled_at);
  stmt.BindInt64(13, reservation.completed_at);
  stmt.BindDouble(14, reservation.deal_price);
  stmt.BindText(15, reservation.request_id);
  stmt.BindInt(16, reservation.version);
  stmt.BindInt(17, reservation.reminder_48h_sent ? 1 : 0);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

namespace {
const char* kSelectReservationCols =
    "SELECT id, goods_id, buyer_id, seller_id, status, created_at, "
    "seller_delivered_at, meeting_time, meeting_place, buyer_message, "
    "reject_reason, cancelled_by, cancelled_at, completed_at, deal_price, "
    "request_id, version, reminder_48h_sent FROM reservations ";
}  // namespace

std::optional<Reservation> ReservationRepository::FindById(
    int64_t reservation_id) const {
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) + "WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, reservation_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::optional<Reservation> ReservationRepository::FindByRequestId(
    const std::string& request_id) const {
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) + "WHERE request_id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindText(1, request_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::optional<Reservation> ReservationRepository::FindActiveByGoodsId(
    int64_t goods_id) const {
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) +
                     "WHERE goods_id = ? AND status IN ('WAIT_SELLER', 'WAIT_BUYER');");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, goods_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::vector<Reservation> ReservationRepository::FindByBuyer(
    int64_t buyer_id) const {
  std::vector<Reservation> out;
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) +
                     "WHERE buyer_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, buyer_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Reservation> ReservationRepository::FindBySeller(
    int64_t seller_id) const {
  std::vector<Reservation> out;
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) +
                     "WHERE seller_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, seller_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Reservation> ReservationRepository::FindByGoods(
    int64_t goods_id) const {
  std::vector<Reservation> out;
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) +
                     "WHERE goods_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, goods_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Reservation> ReservationRepository::FindByStatus(
    ReservationStatus status) const {
  std::vector<Reservation> out;
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) +
                     "WHERE status = ? ORDER BY id ASC;");
  if (!stmt.Valid()) return out;
  stmt.BindText(1, ToDbString(status));
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Reservation> ReservationRepository::FindAll() const {
  std::vector<Reservation> out;
  Statement stmt(db_->Handle(),
                 std::string(kSelectReservationCols) + "ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

bool ReservationRepository::UpdateStatus(int64_t reservation_id,
                                         ReservationStatus status) {
  Statement stmt(db_->Handle(),
                 "UPDATE reservations SET status = ?, version = version + 1 "
                 "WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, ToDbString(status));
  stmt.BindInt64(2, reservation_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool ReservationRepository::MarkSellerDelivered(
    int64_t reservation_id,
    const std::string& meeting_time,
    const std::string& meeting_place,
    int64_t delivered_at) {
  Statement stmt(db_->Handle(),
                 "UPDATE reservations SET status = 'WAIT_BUYER', meeting_time = ?, "
                 "meeting_place = ?, seller_delivered_at = ?, version = version + 1 "
                 "WHERE id = ? AND status = 'WAIT_SELLER';");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, meeting_time);
  stmt.BindText(2, meeting_place);
  stmt.BindInt64(3, delivered_at);
  stmt.BindInt64(4, reservation_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool ReservationRepository::MarkCancelled(int64_t reservation_id,
                                          ReservationStatus status,
                                          int64_t cancelled_by,
                                          int64_t cancelled_at,
                                          const std::string& reject_reason) {
  Statement stmt(db_->Handle(),
                 "UPDATE reservations SET status = ?, cancelled_by = ?, "
                 "cancelled_at = ?, reject_reason = ?, version = version + 1 "
                 "WHERE id = ? AND status IN ('WAIT_SELLER', 'WAIT_BUYER');");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, ToDbString(status));
  stmt.BindInt64(2, cancelled_by);
  stmt.BindInt64(3, cancelled_at);
  stmt.BindText(4, reject_reason);
  stmt.BindInt64(5, reservation_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool ReservationRepository::MarkCompleted(int64_t reservation_id,
                                          int64_t completed_at,
                                          double deal_price) {
  Statement stmt(db_->Handle(),
                 "UPDATE reservations SET status = 'COMPLETED', completed_at = ?, "
                 "deal_price = ?, version = version + 1 "
                 "WHERE id = ? AND status = 'WAIT_BUYER';");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, completed_at);
  stmt.BindDouble(2, deal_price);
  stmt.BindInt64(3, reservation_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

bool ReservationRepository::Mark48hReminderSent(int64_t reservation_id) {
  Statement stmt(db_->Handle(),
                 "UPDATE reservations SET reminder_48h_sent = 1 WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, reservation_id);
  return stmt.Step() == SQLITE_DONE;
}

// ==================== ReportRepository ====================

ReportRepository::ReportRepository(Database* db) : db_(db) {}

Report ReportRepository::MapRow(const Statement& stmt) {
  Report r;
  r.id = stmt.ColumnInt64(0);
  r.reporter_id = stmt.ColumnInt64(1);
  r.target_type = stmt.ColumnText(2);
  r.target_id = stmt.ColumnInt64(3);
  r.reservation_id = stmt.ColumnInt64(4);
  r.reason = stmt.ColumnText(5);
  r.description = stmt.ColumnText(6);
  r.status = ParseReportStatus(stmt.ColumnText(7));
  r.created_at = stmt.ColumnInt64(8);
  r.responded_at = stmt.ColumnInt64(9);
  r.handled_at = stmt.ColumnInt64(10);
  r.handler_id = stmt.ColumnInt64(11);
  r.result = stmt.ColumnText(12);
  return r;
}

ServiceResult<int64_t> ReportRepository::Insert(const Report& report) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO reports(reporter_id, target_type, target_id, "
                 "reservation_id, reason, description, status, created_at) "
                 "VALUES(?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, report.reporter_id);
  stmt.BindText(2, report.target_type);
  stmt.BindInt64(3, report.target_id);
  stmt.BindInt64(4, report.reservation_id);
  stmt.BindText(5, report.reason);
  stmt.BindText(6, report.description);
  stmt.BindText(7, ToDbString(report.status));
  stmt.BindInt64(8, report.created_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<Report> ReportRepository::FindById(int64_t report_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, reporter_id, target_type, target_id, reservation_id, "
                 "reason, description, status, created_at, responded_at, handled_at, "
                 "handler_id, result FROM reports WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, report_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::vector<Report> ReportRepository::FindAll() const {
  std::vector<Report> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, reporter_id, target_type, target_id, reservation_id, "
                 "reason, description, status, created_at, responded_at, handled_at, "
                 "handler_id, result FROM reports ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Report> ReportRepository::FindByReporter(int64_t reporter_id) const {
  std::vector<Report> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, reporter_id, target_type, target_id, reservation_id, "
                 "reason, description, status, created_at, responded_at, handled_at, "
                 "handler_id, result FROM reports WHERE reporter_id = ? "
                 "ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, reporter_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

int ReportRepository::CountClosedByReporterSince(int64_t reporter_id,
                                                 int64_t since_epoch) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM reports WHERE reporter_id = ? "
                 "AND status = 'CLOSED' AND handled_at >= ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, reporter_id);
  stmt.BindInt64(2, since_epoch);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

bool ReportRepository::UpdateHandled(int64_t report_id,
                                     ReportStatus status,
                                     int64_t handler_id,
                                     int64_t handled_at,
                                     const std::string& result) {
  Statement stmt(db_->Handle(),
                 "UPDATE reports SET status = ?, handler_id = ?, responded_at = ?, "
                 "handled_at = ?, result = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, ToDbString(status));
  stmt.BindInt64(2, handler_id);
  stmt.BindInt64(3, handled_at);
  stmt.BindInt64(4, handled_at);
  stmt.BindText(5, result);
  stmt.BindInt64(6, report_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

// ==================== PenaltyRepository ====================

PenaltyRepository::PenaltyRepository(Database* db) : db_(db) {}

Penalty PenaltyRepository::MapRow(const Statement& stmt) {
  Penalty p;
  p.id = stmt.ColumnInt64(0);
  p.user_id = stmt.ColumnInt64(1);
  p.type = ParsePenaltyType(stmt.ColumnText(2));
  p.reason = stmt.ColumnText(3);
  p.operator_id = stmt.ColumnInt64(4);
  p.created_at = stmt.ColumnInt64(5);
  p.revoked_at = stmt.ColumnInt64(6);
  return p;
}

ServiceResult<int64_t> PenaltyRepository::Insert(const Penalty& penalty) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO penalties(user_id, type, reason, operator_id, "
                 "created_at, revoked_at) VALUES(?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, penalty.user_id);
  stmt.BindText(2, ToDbString(penalty.type));
  stmt.BindText(3, penalty.reason);
  stmt.BindInt64(4, penalty.operator_id);
  stmt.BindInt64(5, penalty.created_at);
  stmt.BindInt64(6, penalty.revoked_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<Penalty> PenaltyRepository::FindById(int64_t penalty_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, type, reason, operator_id, created_at, "
                 "revoked_at FROM penalties WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, penalty_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::vector<Penalty> PenaltyRepository::FindByUser(int64_t user_id) const {
  std::vector<Penalty> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, type, reason, operator_id, created_at, "
                 "revoked_at FROM penalties WHERE user_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, user_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Penalty> PenaltyRepository::FindAll() const {
  std::vector<Penalty> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, type, reason, operator_id, created_at, "
                 "revoked_at FROM penalties ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

bool PenaltyRepository::MarkRevoked(int64_t penalty_id, int64_t revoked_at) {
  Statement stmt(db_->Handle(),
                 "UPDATE penalties SET revoked_at = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, revoked_at);
  stmt.BindInt64(2, penalty_id);
  return stmt.Step() == SQLITE_DONE;
}

// ==================== AppealRepository ====================

AppealRepository::AppealRepository(Database* db) : db_(db) {}

Appeal AppealRepository::MapRow(const Statement& stmt) {
  Appeal a;
  a.id = stmt.ColumnInt64(0);
  a.user_id = stmt.ColumnInt64(1);
  a.penalty_id = stmt.ColumnInt64(2);
  a.goods_id = stmt.ColumnInt64(3);
  a.reason = stmt.ColumnText(4);
  a.status = stmt.ColumnText(5);
  a.reviewer_id = stmt.ColumnInt64(6);
  a.created_at = stmt.ColumnInt64(7);
  a.reviewed_at = stmt.ColumnInt64(8);
  return a;
}

ServiceResult<int64_t> AppealRepository::Insert(const Appeal& appeal) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO appeals(user_id, penalty_id, goods_id, reason, "
                 "status, reviewer_id, created_at, reviewed_at) "
                 "VALUES(?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, appeal.user_id);
  stmt.BindInt64(2, appeal.penalty_id);
  stmt.BindInt64(3, appeal.goods_id);
  stmt.BindText(4, appeal.reason);
  stmt.BindText(5, appeal.status);
  stmt.BindInt64(6, appeal.reviewer_id);
  stmt.BindInt64(7, appeal.created_at);
  stmt.BindInt64(8, appeal.reviewed_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<Appeal> AppealRepository::FindById(int64_t appeal_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, penalty_id, goods_id, reason, status, "
                 "reviewer_id, created_at, reviewed_at FROM appeals WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, appeal_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

bool AppealRepository::ExistsForPenalty(int64_t penalty_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM appeals WHERE penalty_id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, penalty_id);
  return stmt.Step() == SQLITE_ROW && stmt.ColumnInt(0) > 0;
}

bool AppealRepository::ExistsForGoods(int64_t goods_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM appeals WHERE goods_id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, goods_id);
  return stmt.Step() == SQLITE_ROW && stmt.ColumnInt(0) > 0;
}

std::vector<Appeal> AppealRepository::FindByUser(int64_t user_id) const {
  std::vector<Appeal> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, penalty_id, goods_id, reason, status, "
                 "reviewer_id, created_at, reviewed_at FROM appeals "
                 "WHERE user_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, user_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

std::vector<Appeal> AppealRepository::FindAll() const {
  std::vector<Appeal> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, penalty_id, goods_id, reason, status, "
                 "reviewer_id, created_at, reviewed_at FROM appeals ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

bool AppealRepository::UpdateReview(int64_t appeal_id,
                                    const std::string& status,
                                    int64_t reviewer_id,
                                    int64_t reviewed_at) {
  Statement stmt(db_->Handle(),
                 "UPDATE appeals SET status = ?, reviewer_id = ?, reviewed_at = ? "
                 "WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindText(1, status);
  stmt.BindInt64(2, reviewer_id);
  stmt.BindInt64(3, reviewed_at);
  stmt.BindInt64(4, appeal_id);
  return stmt.Step() == SQLITE_DONE && db_->Changes() == 1;
}

// ==================== LogRepository ====================

LogRepository::LogRepository(Database* db) : db_(db) {}

OperationLog LogRepository::MapRow(const Statement& stmt) {
  OperationLog l;
  l.id = stmt.ColumnInt64(0);
  l.log_type = stmt.ColumnText(1);
  l.operator_id = stmt.ColumnInt64(2);
  l.operator_role = stmt.ColumnText(3);
  l.target_type = stmt.ColumnText(4);
  l.target_id = stmt.ColumnInt64(5);
  l.action = stmt.ColumnText(6);
  l.before_state = stmt.ColumnText(7);
  l.after_state = stmt.ColumnText(8);
  l.reason = stmt.ColumnText(9);
  l.internal_note = stmt.ColumnText(10);
  l.source_ip = stmt.ColumnText(11);
  l.created_at = stmt.ColumnInt64(12);
  l.revoke_deadline = stmt.ColumnInt64(13);
  l.revoked_at = stmt.ColumnInt64(14);
  return l;
}

ServiceResult<int64_t> LogRepository::Append(const OperationLog& log) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO operation_logs(log_type, operator_id, operator_role, "
                 "target_type, target_id, action, before_state, after_state, reason, "
                 "internal_note, source_ip, created_at, revoke_deadline, revoked_at) "
                 "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindText(1, log.log_type);
  stmt.BindInt64(2, log.operator_id);
  stmt.BindText(3, log.operator_role);
  stmt.BindText(4, log.target_type);
  stmt.BindInt64(5, log.target_id);
  stmt.BindText(6, log.action);
  stmt.BindText(7, log.before_state);
  stmt.BindText(8, log.after_state);
  stmt.BindText(9, log.reason);
  stmt.BindText(10, log.internal_note);
  stmt.BindText(11, log.source_ip);
  stmt.BindInt64(12, log.created_at);
  stmt.BindInt64(13, log.revoke_deadline);
  stmt.BindInt64(14, log.revoked_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::optional<OperationLog> LogRepository::FindById(int64_t log_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT id, log_type, operator_id, operator_role, target_type, "
                 "target_id, action, before_state, after_state, reason, internal_note, "
                 "source_ip, created_at, revoke_deadline, revoked_at "
                 "FROM operation_logs WHERE id = ?;");
  if (!stmt.Valid()) return std::nullopt;
  stmt.BindInt64(1, log_id);
  if (stmt.Step() == SQLITE_ROW) return MapRow(stmt);
  return std::nullopt;
}

std::vector<OperationLog> LogRepository::FindAll(int limit) const {
  std::vector<OperationLog> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, log_type, operator_id, operator_role, target_type, "
                 "target_id, action, before_state, after_state, reason, internal_note, "
                 "source_ip, created_at, revoke_deadline, revoked_at "
                 "FROM operation_logs ORDER BY id DESC LIMIT ?;");
  if (!stmt.Valid()) return out;
  stmt.BindInt(1, limit);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

int LogRepository::CountSecurityLogsByOperatorSince(int64_t operator_id,
                                                    int64_t since_epoch) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM operation_logs WHERE log_type = 'SECURITY' "
                 "AND operator_id = ? AND created_at >= ?;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, operator_id);
  stmt.BindInt64(2, since_epoch);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

bool LogRepository::MarkRevoked(int64_t log_id, int64_t revoked_at) {
  Statement stmt(db_->Handle(),
                 "UPDATE operation_logs SET revoked_at = ? WHERE id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, revoked_at);
  stmt.BindInt64(2, log_id);
  return stmt.Step() == SQLITE_DONE;
}

// ==================== NotificationRepository ====================

NotificationRepository::NotificationRepository(Database* db) : db_(db) {}

Notification NotificationRepository::MapRow(const Statement& stmt) {
  Notification n;
  n.id = stmt.ColumnInt64(0);
  n.user_id = stmt.ColumnInt64(1);
  n.type = stmt.ColumnText(2);
  n.content = stmt.ColumnText(3);
  n.is_read = stmt.ColumnInt(4) != 0;
  n.created_at = stmt.ColumnInt64(5);
  n.expire_at = stmt.ColumnInt64(6);
  return n;
}

ServiceResult<int64_t> NotificationRepository::Insert(
    const Notification& notification) {
  Statement stmt(db_->Handle(),
                 "INSERT INTO notifications(user_id, type, content, is_read, "
                 "created_at, expire_at) VALUES(?, ?, ?, ?, ?, ?);");
  if (!stmt.Valid()) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  stmt.BindInt64(1, notification.user_id);
  stmt.BindText(2, notification.type);
  stmt.BindText(3, notification.content);
  stmt.BindInt(4, notification.is_read ? 1 : 0);
  stmt.BindInt64(5, notification.created_at);
  stmt.BindInt64(6, notification.expire_at);
  if (stmt.Step() != SQLITE_DONE) {
    return ServiceResult<int64_t>::Failure(stmt.LastError());
  }
  return ServiceResult<int64_t>::Success(db_->LastInsertRowId());
}

std::vector<Notification> NotificationRepository::FindByUser(
    int64_t user_id) const {
  std::vector<Notification> out;
  Statement stmt(db_->Handle(),
                 "SELECT id, user_id, type, content, is_read, created_at, expire_at "
                 "FROM notifications WHERE user_id = ? ORDER BY id DESC;");
  if (!stmt.Valid()) return out;
  stmt.BindInt64(1, user_id);
  while (stmt.Step() == SQLITE_ROW) out.push_back(MapRow(stmt));
  return out;
}

int NotificationRepository::CountUnread(int64_t user_id) const {
  Statement stmt(db_->Handle(),
                 "SELECT COUNT(*) FROM notifications "
                 "WHERE user_id = ? AND is_read = 0;");
  if (!stmt.Valid()) return 0;
  stmt.BindInt64(1, user_id);
  return stmt.Step() == SQLITE_ROW ? stmt.ColumnInt(0) : 0;
}

bool NotificationRepository::MarkRead(int64_t notification_id, int64_t user_id) {
  Statement stmt(db_->Handle(),
                 "UPDATE notifications SET is_read = 1 "
                 "WHERE id = ? AND user_id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, notification_id);
  stmt.BindInt64(2, user_id);
  return stmt.Step() == SQLITE_DONE;
}

bool NotificationRepository::MarkAllRead(int64_t user_id) {
  Statement stmt(db_->Handle(),
                 "UPDATE notifications SET is_read = 1 WHERE user_id = ?;");
  if (!stmt.Valid()) return false;
  stmt.BindInt64(1, user_id);
  return stmt.Step() == SQLITE_DONE;
}

}  // namespace secondhand
