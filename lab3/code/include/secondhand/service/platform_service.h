// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_PLATFORM_SERVICE_H_
#define SECONDHAND_SERVICE_PLATFORM_SERVICE_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/domain/entities.h"
#include "secondhand/repository/database.h"
#include "secondhand/repository/repositories.h"

namespace secondhand {

class ReservationService;

// Module 8a: Operation & Security Logging (REQ-006, REQ-023, REQ-031).
class LogService {
 public:
  LogService(LogRepository* log_repo,
             UserRepository* user_repo,
             GoodsRepository* goods_repo,
             ReservationRepository* reservation_repo,
             Clock* clock);

  int64_t RecordOperation(int64_t operator_id,
                          const std::string& operator_role,
                          const std::string& target_type,
                          int64_t target_id,
                          const std::string& action,
                          const std::string& before_state,
                          const std::string& after_state,
                          const std::string& reason,
                          const std::string& internal_note = "",
                          const std::string& source_ip = "127.0.0.1",
                          bool revocable_within_7d = false);

  // Records unauthorized attempt and returns true if frequent-attempt alarm triggers.
  bool RecordSecurityViolation(int64_t operator_id,
                               const std::string& operator_role,
                               const std::string& target_type,
                               int64_t target_id,
                               const std::string& action,
                               const std::string& reason,
                               const std::string& source_ip = "127.0.0.1");

  // Filters visible logs according to role (REQ-023: buyers cannot see internal_note).
  std::vector<OperationLog> QueryVisibleLogs(const User& viewer, int limit = 300) const;

  // Admin-only CSV report export (REQ-023).
  ServiceResult<std::string> ExportLogsCsv(const User& actor,
                                           const std::string& output_path) const;

 private:
  LogRepository* log_repo_;
  UserRepository* user_repo_;
  GoodsRepository* goods_repo_;
  ReservationRepository* reservation_repo_;
  Clock* clock_;
};

// Module 9a: In-app Notification Service (REQ-011, REQ-021, REQ-027).
class NotificationService {
 public:
  NotificationService(NotificationRepository* notif_repo,
                      UserRepository* user_repo,
                      Clock* clock);

  void Send(int64_t user_id, const std::string& type, const std::string& content);
  void NotifyAllAdmins(const std::string& type, const std::string& content);
  std::vector<Notification> ListForUser(int64_t user_id) const;
  int CountUnread(int64_t user_id) const;
  bool MarkRead(int64_t notification_id, int64_t user_id);
  bool MarkAllRead(int64_t user_id);

 private:
  NotificationRepository* notif_repo_;
  UserRepository* user_repo_;
  Clock* clock_;
};

// Module 8b: Statistics Service (REQ-024, REQ-028).
class StatisticsService {
 public:
  StatisticsService(GoodsRepository* goods_repo,
                    ReservationRepository* reservation_repo,
                    ReportRepository* report_repo,
                    UserRepository* user_repo);

  // Computes current goods counts (excluding deregistered sellers' hidden records if
  // needed? Per REQ-024: current status counts excluding deleted) and completed GMV
  // within [start_epoch, end_epoch] using frozen Reservation::deal_price.
  StatisticsSummary ComputeSummary(int64_t start_epoch = 0, int64_t end_epoch = 0) const;

 private:
  GoodsRepository* goods_repo_;
  ReservationRepository* reservation_repo_;
  ReportRepository* report_repo_;
  UserRepository* user_repo_;
};

// Module 9b: Timeout Compensation & Fault-Tolerant Scheduler (REQ-011, REQ-012, REQ-027).
class SchedulerService {
 public:
  SchedulerService(NotificationService* notification_service,
                   LogService* log_service,
                   Clock* clock);

  // Executes one compensation sweep (48h reminder, 72h auto-cancel, 72h auto-complete).
  // Supports optional failure injection for REQ-027 retry & 3-consecutive-failure alarm tests.
  ServiceResult<std::string> RunSweep(ReservationService* reservation_service,
                                      bool simulate_failure = false);

  SchedulerStatus GetStatus() const;

 private:
  NotificationService* notification_service_;
  LogService* log_service_;
  Clock* clock_;
  SchedulerStatus status_;
};

// Module 10: Data Backup & Restore Service (REQ-026).
class BackupService {
 public:
  BackupService(Database* db,
                LogService* log_service,
                Clock* clock,
                const std::string& backup_dir);

  ServiceResult<BackupRecord> CreateBackup(const User& actor, const std::string& backup_type);
  ServiceResult<void> RestoreFromBackup(const User& actor, const std::string& backup_path);
  std::vector<BackupRecord> ListBackups() const;
  int PurgeExpiredBackups(int retention_days = 30);

 private:
  Database* db_;
  LogService* log_service_;
  Clock* clock_;
  std::string backup_dir_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_PLATFORM_SERVICE_H_
