// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_REPOSITORY_REPOSITORIES_H_
#define SECONDHAND_REPOSITORY_REPOSITORIES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "secondhand/domain/entities.h"
#include "secondhand/repository/database.h"

namespace secondhand {

class UserRepository {
 public:
  explicit UserRepository(Database* db);

  ServiceResult<int64_t> Insert(const User& user);
  std::optional<User> FindById(int64_t user_id) const;
  std::optional<User> FindByPhone(const std::string& phone) const;
  std::optional<User> FindByNickname(const std::string& nickname) const;
  std::vector<User> FindAll() const;

  bool UpdatePasswordHash(int64_t user_id, const std::string& password_hash);
  bool UpdateLoginFailure(int64_t user_id, int fail_count, int64_t lock_until);
  bool UpdateStatus(int64_t user_id, AccountStatus status);
  bool IncrementViolationCount(int64_t user_id);
  bool UpdateReportBanUntil(int64_t user_id, int64_t ban_until);
  bool DeregisterUser(int64_t user_id, const std::string& masked_phone);

 private:
  int CountSellerGoods(int64_t user_id) const;
  User MapRow(const Statement& stmt) const;
  Database* db_;
};

class CategoryRepository {
 public:
  explicit CategoryRepository(Database* db);

  ServiceResult<int64_t> Insert(const Category& category);
  std::optional<Category> FindById(int64_t category_id) const;
  std::vector<Category> FindAll() const;
  bool Update(int64_t category_id, const std::string& name, bool enabled);
  bool DeleteById(int64_t category_id);
  int CountGoodsInCategory(int64_t category_id) const;
  int CountChildren(int64_t category_id) const;

 private:
  Database* db_;
};

class GoodsRepository {
 public:
  explicit GoodsRepository(Database* db);

  ServiceResult<int64_t> Insert(const Goods& goods);
  std::optional<Goods> FindById(int64_t goods_id) const;
  std::vector<Goods> FindBySeller(int64_t seller_id) const;
  std::vector<Goods> FindByStatus(GoodsStatus status) const;
  std::vector<Goods> FindAll() const;

  // Optimistic lock conditional update for concurrent reservation (REQ-013, REQ-015).
  bool ConditionalUpdateStatus(int64_t goods_id,
                               GoodsStatus expected_status,
                               int expected_version,
                               GoodsStatus next_status,
                               int64_t published_at_update = -1);

  bool UpdateStatusAndOpinion(int64_t goods_id,
                              GoodsStatus next_status,
                              const std::string& review_opinion,
                              int64_t published_at_update = -1);

  bool UpdateContent(const Goods& goods);
  int CountPublishedRecentlyBySeller(int64_t seller_id, int64_t since_epoch) const;
  SearchPage Search(const GoodsQuery& query) const;

 private:
  static Goods MapRow(const Statement& stmt);
  Database* db_;
};

class ReservationRepository {
 public:
  explicit ReservationRepository(Database* db);

  ServiceResult<int64_t> Insert(const Reservation& reservation);
  std::optional<Reservation> FindById(int64_t reservation_id) const;
  std::optional<Reservation> FindByRequestId(const std::string& request_id) const;
  std::optional<Reservation> FindActiveByGoodsId(int64_t goods_id) const;
  std::vector<Reservation> FindByBuyer(int64_t buyer_id) const;
  std::vector<Reservation> FindBySeller(int64_t seller_id) const;
  std::vector<Reservation> FindByGoods(int64_t goods_id) const;
  std::vector<Reservation> FindByStatus(ReservationStatus status) const;
  std::vector<Reservation> FindAll() const;

  bool UpdateStatus(int64_t reservation_id, ReservationStatus status);
  bool MarkSellerDelivered(int64_t reservation_id,
                           const std::string& meeting_time,
                           const std::string& meeting_place,
                           int64_t delivered_at);
  bool MarkCancelled(int64_t reservation_id,
                     ReservationStatus status,
                     int64_t cancelled_by,
                     int64_t cancelled_at,
                     const std::string& reject_reason);
  bool MarkCompleted(int64_t reservation_id, int64_t completed_at, double deal_price);
  bool Mark48hReminderSent(int64_t reservation_id);

 private:
  static Reservation MapRow(const Statement& stmt);
  Database* db_;
};

class ReportRepository {
 public:
  explicit ReportRepository(Database* db);

  ServiceResult<int64_t> Insert(const Report& report);
  std::optional<Report> FindById(int64_t report_id) const;
  std::vector<Report> FindAll() const;
  std::vector<Report> FindByReporter(int64_t reporter_id) const;
  int CountClosedByReporterSince(int64_t reporter_id, int64_t since_epoch) const;
  bool UpdateHandled(int64_t report_id,
                     ReportStatus status,
                     int64_t handler_id,
                     int64_t handled_at,
                     const std::string& result);

 private:
  static Report MapRow(const Statement& stmt);
  Database* db_;
};

class PenaltyRepository {
 public:
  explicit PenaltyRepository(Database* db);

  ServiceResult<int64_t> Insert(const Penalty& penalty);
  std::optional<Penalty> FindById(int64_t penalty_id) const;
  std::vector<Penalty> FindByUser(int64_t user_id) const;
  std::vector<Penalty> FindAll() const;
  bool MarkRevoked(int64_t penalty_id, int64_t revoked_at);

 private:
  static Penalty MapRow(const Statement& stmt);
  Database* db_;
};

class AppealRepository {
 public:
  explicit AppealRepository(Database* db);

  ServiceResult<int64_t> Insert(const Appeal& appeal);
  std::optional<Appeal> FindById(int64_t appeal_id) const;
  bool ExistsForPenalty(int64_t penalty_id) const;
  bool ExistsForGoods(int64_t goods_id) const;
  std::vector<Appeal> FindByUser(int64_t user_id) const;
  std::vector<Appeal> FindAll() const;
  bool UpdateReview(int64_t appeal_id,
                    const std::string& status,
                    int64_t reviewer_id,
                    int64_t reviewed_at);

 private:
  static Appeal MapRow(const Statement& stmt);
  Database* db_;
};

class LogRepository {
 public:
  explicit LogRepository(Database* db);

  // Append-only write (REQ-023: never delete or modify historical log entries).
  ServiceResult<int64_t> Append(const OperationLog& log);
  std::optional<OperationLog> FindById(int64_t log_id) const;
  std::vector<OperationLog> FindAll(int limit = 500) const;
  int CountSecurityLogsByOperatorSince(int64_t operator_id, int64_t since_epoch) const;
  bool MarkRevoked(int64_t log_id, int64_t revoked_at);

 private:
  static OperationLog MapRow(const Statement& stmt);
  Database* db_;
};

class NotificationRepository {
 public:
  explicit NotificationRepository(Database* db);

  ServiceResult<int64_t> Insert(const Notification& notification);
  std::vector<Notification> FindByUser(int64_t user_id) const;
  int CountUnread(int64_t user_id) const;
  bool MarkRead(int64_t notification_id, int64_t user_id);
  bool MarkAllRead(int64_t user_id);

 private:
  static Notification MapRow(const Statement& stmt);
  Database* db_;
};

}  // namespace secondhand

#endif  // SECONDHAND_REPOSITORY_REPOSITORIES_H_
