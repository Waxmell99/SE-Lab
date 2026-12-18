// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_GOVERNANCE_SERVICE_H_
#define SECONDHAND_SERVICE_GOVERNANCE_SERVICE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/domain/entities.h"
#include "secondhand/repository/database.h"
#include "secondhand/repository/repositories.h"
#include "secondhand/service/auth_service.h"
#include "secondhand/service/platform_service.h"

namespace secondhand {

// Module 6: Goods Audit & Report Handling Service (REQ-012, REQ-016, REQ-020, REQ-022).
class AuditService {
 public:
  AuditService(Database* db,
               GoodsRepository* goods_repo,
               ReservationRepository* reservation_repo,
               ReportRepository* report_repo,
               PenaltyRepository* penalty_repo,
               UserRepository* user_repo,
               PermissionService* permission_service,
               LogService* log_service,
               NotificationService* notification_service,
               Clock* clock);

  // REQ-022: Admin approves or rejects PENDING_REVIEW goods (opinion required on reject).
  ServiceResult<Goods> ReviewGoods(const User& admin,
                                   int64_t goods_id,
                                   bool approve,
                                   const std::string& opinion,
                                   const std::string& source_ip = "127.0.0.1");

  // REQ-016: Admin directly marks a goods item as VIOLATION, atomically terminating
  // any active reservation, recording seller violation, notifying both parties.
  ServiceResult<Goods> MarkGoodsViolation(const User& admin,
                                          int64_t goods_id,
                                          const std::string& reason,
                                          const std::string& internal_note = "",
                                          const std::string& source_ip = "127.0.0.1");

  // REQ-022: Logged-in user submits a report (blocked if reporter is under 7-day report ban).
  ServiceResult<Report> SubmitReport(const User& reporter,
                                     const std::string& target_type,
                                     int64_t target_id,
                                     int64_t reservation_id,
                                     const std::string& reason,
                                     const std::string& description);

  // REQ-012: Buyer raises dispute on an auto-completed reservation within 7 days.
  ServiceResult<Report> DisputeAutoCompletedReservation(const User& buyer,
                                                        int64_t reservation_id,
                                                        const std::string& description);

  // REQ-022: Admin handles report with one of {CLOSED, WARNED, VIOLATED}.
  ServiceResult<Report> HandleReport(const User& admin,
                                     int64_t report_id,
                                     ReportStatus decision,
                                     const std::string& result_reason,
                                     const std::string& internal_note = "",
                                     const std::string& source_ip = "127.0.0.1");

  std::vector<Report> ListAllReports() const;
  std::vector<Report> ListReportsByReporter(int64_t reporter_id) const;

 private:
  Database* db_;
  GoodsRepository* goods_repo_;
  ReservationRepository* reservation_repo_;
  ReportRepository* report_repo_;
  PenaltyRepository* penalty_repo_;
  UserRepository* user_repo_;
  PermissionService* permission_service_;
  LogService* log_service_;
  NotificationService* notification_service_;
  Clock* clock_;
};

// Module 7: Penalty, Appeal & Admin Operation Revocation Service (REQ-005, REQ-016, REQ-031).
class PenaltyService {
 public:
  PenaltyService(Database* db,
                 UserRepository* user_repo,
                 GoodsRepository* goods_repo,
                 PenaltyRepository* penalty_repo,
                 AppealRepository* appeal_repo,
                 LogRepository* log_repo,
                 PermissionService* permission_service,
                 LogService* log_service,
                 NotificationService* notification_service,
                 Clock* clock);

  // REQ-005: Warning (record violation, goods untouched) or Ban (block login, take down
  // PUBLISHED goods while keeping RESERVED goods intact until active deal finishes).
  ServiceResult<Penalty> IssuePenalty(const User& admin,
                                      int64_t target_user_id,
                                      PenaltyType type,
                                      const std::string& reason,
                                      const std::string& source_ip = "127.0.0.1");

  // REQ-005 / REQ-016: User appeals a ban penalty or violation goods once within 7 days.
  ServiceResult<Appeal> SubmitAppeal(const User& appellant,
                                     int64_t penalty_id,
                                     int64_t goods_id,
                                     const std::string& reason);

  // REQ-005 / REQ-016: Admin reviews appeal. Approved ban -> ACTIVE (goods stay TAKEN_DOWN);
  // approved goods violation -> TAKEN_DOWN (must re-submit review).
  ServiceResult<Appeal> ReviewAppeal(const User& admin,
                                     int64_t appeal_id,
                                     bool approve,
                                     const std::string& review_note,
                                     const std::string& source_ip = "127.0.0.1");

  // REQ-031: Admin revokes a take-down or violation operation within 7 days via log rollback.
  ServiceResult<void> RevokeAdminOperation(const User& admin,
                                           int64_t log_id,
                                           const std::string& reason,
                                           const std::string& source_ip = "127.0.0.1");

  std::vector<Penalty> ListAllPenalties() const;
  std::vector<Penalty> ListPenaltiesByUser(int64_t user_id) const;
  std::vector<Appeal> ListAllAppeals() const;
  std::vector<Appeal> ListAppealsByUser(int64_t user_id) const;

 private:
  Database* db_;
  UserRepository* user_repo_;
  GoodsRepository* goods_repo_;
  PenaltyRepository* penalty_repo_;
  AppealRepository* appeal_repo_;
  LogRepository* log_repo_;
  PermissionService* permission_service_;
  LogService* log_service_;
  NotificationService* notification_service_;
  Clock* clock_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_GOVERNANCE_SERVICE_H_
