// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_DOMAIN_ENTITIES_H_
#define SECONDHAND_DOMAIN_ENTITIES_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "secondhand/domain/enums.h"

namespace secondhand {

// Generic result wrapper used across all service APIs.
template <typename T>
struct ServiceResult {
  bool ok = false;
  std::string message;
  std::optional<T> data;

  static ServiceResult<T> Success(const T& value, const std::string& msg = "操作成功") {
    return ServiceResult<T>{true, msg, value};
  }

  static ServiceResult<T> Failure(const std::string& msg) {
    return ServiceResult<T>{false, msg, std::nullopt};
  }
};

template <>
struct ServiceResult<void> {
  bool ok = false;
  std::string message;

  static ServiceResult<void> Success(const std::string& msg = "操作成功") {
    return ServiceResult<void>{true, msg};
  }

  static ServiceResult<void> Failure(const std::string& msg) {
    return ServiceResult<void>{false, msg};
  }
};

// Entity 1: User (UML class diagram)
struct User {
  int64_t id = 0;
  std::string phone;
  std::string nickname;
  std::string password_hash;
  UserRole role = UserRole::kBuyer;
  AccountStatus status = AccountStatus::kActive;
  int login_fail_count = 0;
  int64_t lock_until = 0;
  int violation_count = 0;
  int64_t report_ban_until = 0;
  int64_t registered_at = 0;
  int published_goods_count = 0;

  bool IsSeller() const;
  bool IsLocked(int64_t now_epoch) const;
  bool IsReportBanned(int64_t now_epoch) const;
  std::string DisplayNickname() const;
};

// Entity 2: Category (UML class diagram, REQ-018)
struct Category {
  int64_t id = 0;
  std::string name;
  int64_t parent_id = 0;
  int level = 1;
  bool enabled = true;
  int goods_count = 0;

  bool CanDelete() const;
};

// Entity 3: Goods (UML class diagram, REQ-007, REQ-008, REQ-030)
struct Goods {
  int64_t id = 0;
  int64_t seller_id = 0;
  int64_t category_id = 0;
  std::string title;
  std::string description;
  double price = 0.0;
  std::string condition;
  std::string location;
  std::vector<std::string> images;
  GoodsStatus status = GoodsStatus::kDraft;
  std::string review_opinion;
  int version = 1;
  int64_t created_at = 0;
  int64_t published_at = 0;

  bool CanModify() const;
  Goods CopyAsNew(int64_t now_epoch) const;
};

// Entity 4: Reservation (UML class diagram, REQ-009~016, REQ-019)
struct Reservation {
  int64_t id = 0;
  int64_t goods_id = 0;
  int64_t buyer_id = 0;
  int64_t seller_id = 0;
  ReservationStatus status = ReservationStatus::kWaitSeller;
  int64_t created_at = 0;
  int64_t seller_delivered_at = 0;
  std::string meeting_time;
  std::string meeting_place;
  std::string buyer_message;
  std::string reject_reason;
  int64_t cancelled_by = 0;
  int64_t cancelled_at = 0;
  int64_t completed_at = 0;
  double deal_price = 0.0;
  std::string request_id;
  int version = 1;
  bool reminder_48h_sent = false;

  bool IsActive() const;
};

// Entity 5: Report (UML class diagram, REQ-022)
struct Report {
  int64_t id = 0;
  int64_t reporter_id = 0;
  std::string target_type;  // "GOODS" | "RESERVATION" | "USER"
  int64_t target_id = 0;
  int64_t reservation_id = 0;
  std::string reason;
  std::string description;
  ReportStatus status = ReportStatus::kPending;
  int64_t created_at = 0;
  int64_t responded_at = 0;
  int64_t handled_at = 0;
  int64_t handler_id = 0;
  std::string result;
};

// Entity 6: Penalty (UML class diagram, REQ-005)
struct Penalty {
  int64_t id = 0;
  int64_t user_id = 0;
  PenaltyType type = PenaltyType::kWarning;
  std::string reason;
  int64_t operator_id = 0;
  int64_t created_at = 0;
  int64_t revoked_at = 0;
};

// Entity 7: Appeal (UML class diagram, REQ-005, REQ-016)
struct Appeal {
  int64_t id = 0;
  int64_t user_id = 0;
  int64_t penalty_id = 0;
  int64_t goods_id = 0;
  std::string reason;
  std::string status = "PENDING";  // "PENDING" | "APPROVED" | "REJECTED"
  int64_t reviewer_id = 0;
  int64_t created_at = 0;
  int64_t reviewed_at = 0;
};

// Entity 8: OperationLog (UML class diagram, REQ-006, REQ-023, REQ-031)
struct OperationLog {
  int64_t id = 0;
  std::string log_type = "OPERATION";  // "OPERATION" | "SECURITY"
  int64_t operator_id = 0;
  std::string operator_role;
  std::string target_type;
  int64_t target_id = 0;
  std::string action;
  std::string before_state;
  std::string after_state;
  std::string reason;
  std::string internal_note;
  std::string source_ip = "127.0.0.1";
  int64_t created_at = 0;
  int64_t revoke_deadline = 0;
  int64_t revoked_at = 0;
};

// Entity 9: Notification (UML class diagram, REQ-011, REQ-021, REQ-027)
struct Notification {
  int64_t id = 0;
  int64_t user_id = 0;
  std::string type;
  std::string content;
  bool is_read = false;
  int64_t created_at = 0;
  int64_t expire_at = 0;
};

// Multi-condition search DTO (REQ-017)
struct GoodsQuery {
  std::string keywords;
  int64_t category_id = 0;
  double min_price = -1.0;
  double max_price = -1.0;
  std::string condition;
  std::string location;
  std::optional<GoodsStatus> status = GoodsStatus::kPublished;
  std::string sort_by = "published_desc";  // published_desc | price_asc | price_desc | condition
  int page = 1;
  int page_size = 20;
};

struct SearchPage {
  std::vector<Goods> items;
  int total_count = 0;
  int page = 1;
  int page_size = 20;
};

// Statistics summary DTO (REQ-024)
struct StatisticsSummary {
  std::map<GoodsStatus, int> goods_count_by_status;
  int completed_order_count = 0;
  double total_gmv = 0.0;
  int active_reservation_count = 0;
  int pending_report_count = 0;
};

// Scheduler execution status (REQ-027)
struct SchedulerStatus {
  int consecutive_failures = 0;
  bool alarm_triggered = false;
  int64_t last_run_at = 0;
  std::string last_summary;
};

// Backup metadata (REQ-026)
struct BackupRecord {
  std::string filename;
  std::string full_path;
  std::string backup_type;  // "FULL" | "INCREMENTAL"
  int64_t created_at = 0;
  int64_t size_bytes = 0;
};

}  // namespace secondhand

#endif  // SECONDHAND_DOMAIN_ENTITIES_H_
