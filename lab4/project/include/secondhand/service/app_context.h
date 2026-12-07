// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_APP_CONTEXT_H_
#define SECONDHAND_SERVICE_APP_CONTEXT_H_

#include <memory>
#include <string>

#include "secondhand/common/clock.h"
#include "secondhand/repository/database.h"
#include "secondhand/repository/repositories.h"
#include "secondhand/service/auth_service.h"
#include "secondhand/service/category_service.h"
#include "secondhand/service/goods_service.h"
#include "secondhand/service/governance_service.h"
#include "secondhand/service/platform_service.h"
#include "secondhand/service/reservation_service.h"

namespace secondhand {

// Application dependency container assembling all 9 repositories and 10 services.
class AppContext {
 public:
  AppContext(const std::string& db_path,
             const std::string& backup_dir,
             std::unique_ptr<Clock> clock = nullptr);

  bool Initialize(std::string* error_out = nullptr);
  void SeedDemoDataIfEmpty();

  Clock* clock() { return clock_.get(); }
  Database* db() { return &db_; }

  UserRepository* user_repo() { return user_repo_.get(); }
  CategoryRepository* category_repo() { return category_repo_.get(); }
  GoodsRepository* goods_repo() { return goods_repo_.get(); }
  ReservationRepository* reservation_repo() { return reservation_repo_.get(); }
  ReportRepository* report_repo() { return report_repo_.get(); }
  PenaltyRepository* penalty_repo() { return penalty_repo_.get(); }
  AppealRepository* appeal_repo() { return appeal_repo_.get(); }
  LogRepository* log_repo() { return log_repo_.get(); }
  NotificationRepository* notification_repo() { return notification_repo_.get(); }

  LogService* log_service() { return log_service_.get(); }
  NotificationService* notification_service() { return notification_service_.get(); }
  StatisticsService* statistics_service() { return statistics_service_.get(); }
  SchedulerService* scheduler_service() { return scheduler_service_.get(); }
  BackupService* backup_service() { return backup_service_.get(); }
  PermissionService* permission_service() { return permission_service_.get(); }
  AuthService* auth_service() { return auth_service_.get(); }
  UserService* user_service() { return user_service_.get(); }
  CategoryService* category_service() { return category_service_.get(); }
  GoodsService* goods_service() { return goods_service_.get(); }
  SearchService* search_service() { return search_service_.get(); }
  ReservationService* reservation_service() { return reservation_service_.get(); }
  AuditService* audit_service() { return audit_service_.get(); }
  PenaltyService* penalty_service() { return penalty_service_.get(); }

 private:
  std::string db_path_;
  std::string backup_dir_;
  std::unique_ptr<Clock> clock_;
  Database db_;

  std::unique_ptr<UserRepository> user_repo_;
  std::unique_ptr<CategoryRepository> category_repo_;
  std::unique_ptr<GoodsRepository> goods_repo_;
  std::unique_ptr<ReservationRepository> reservation_repo_;
  std::unique_ptr<ReportRepository> report_repo_;
  std::unique_ptr<PenaltyRepository> penalty_repo_;
  std::unique_ptr<AppealRepository> appeal_repo_;
  std::unique_ptr<LogRepository> log_repo_;
  std::unique_ptr<NotificationRepository> notification_repo_;

  std::unique_ptr<LogService> log_service_;
  std::unique_ptr<NotificationService> notification_service_;
  std::unique_ptr<StatisticsService> statistics_service_;
  std::unique_ptr<SchedulerService> scheduler_service_;
  std::unique_ptr<BackupService> backup_service_;
  std::unique_ptr<PermissionService> permission_service_;
  std::unique_ptr<AuthService> auth_service_;
  std::unique_ptr<UserService> user_service_;
  std::unique_ptr<CategoryService> category_service_;
  std::unique_ptr<GoodsService> goods_service_;
  std::unique_ptr<SearchService> search_service_;
  std::unique_ptr<ReservationService> reservation_service_;
  std::unique_ptr<AuditService> audit_service_;
  std::unique_ptr<PenaltyService> penalty_service_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_APP_CONTEXT_H_
