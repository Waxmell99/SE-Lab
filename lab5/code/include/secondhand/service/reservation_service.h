// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_RESERVATION_SERVICE_H_
#define SECONDHAND_SERVICE_RESERVATION_SERVICE_H_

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

// Module 5: Reservation & Transaction Service (REQ-009~016, REQ-019, REQ-020).
// Implements the concurrency, idempotency, stale-page version check, and atomic transaction
// sequence specified in UML sequence diagram.
class ReservationService {
 public:
  ReservationService(Database* db,
                     GoodsRepository* goods_repo,
                     ReservationRepository* reservation_repo,
                     UserRepository* user_repo,
                     PermissionService* permission_service,
                     LogService* log_service,
                     NotificationService* notification_service,
                     Clock* clock);

  // REQ-009, REQ-013, REQ-014, REQ-015, REQ-019, REQ-020
  ServiceResult<Reservation> Reserve(const User& buyer,
                                     int64_t goods_id,
                                     const std::string& request_id,
                                     int page_version,
                                     const std::string& buyer_message,
                                     const std::string& source_ip = "127.0.0.1");

  // REQ-010: Buyer may cancel anytime before seller marks delivered.
  ServiceResult<Reservation> CancelByBuyer(const User& buyer,
                                           int64_t reservation_id,
                                           const std::string& source_ip = "127.0.0.1");

  // REQ-009, REQ-010: Seller rejects reservation (mandatory reason); goods return to PUBLISHED.
  ServiceResult<Reservation> RejectBySeller(const User& seller,
                                            int64_t reservation_id,
                                            const std::string& reason,
                                            const std::string& source_ip = "127.0.0.1");

  // REQ-009, REQ-012: Seller confirms meeting and marks goods delivered -> WAIT_BUYER.
  ServiceResult<Reservation> ConfirmDeliveredBySeller(const User& seller,
                                                      int64_t reservation_id,
                                                      const std::string& meeting_time,
                                                      const std::string& meeting_place,
                                                      const std::string& source_ip = "127.0.0.1");

  // REQ-012: Buyer confirms receipt -> COMPLETED, freezes deal_price & completed_at.
  ServiceResult<Reservation> ConfirmReceiptByBuyer(const User& buyer,
                                                   int64_t reservation_id,
                                                   const std::string& source_ip = "127.0.0.1");

  // REQ-005: Admin force-cancels an active reservation in dispute/abuse cases.
  ServiceResult<Reservation> ForceCancelByAdmin(const User& admin,
                                                int64_t reservation_id,
                                                const std::string& reason,
                                                const std::string& source_ip = "127.0.0.1");

  // REQ-011 & REQ-012 timeout compensation routines invoked by SchedulerService (idempotent).
  int Send48hReminders();
  int AutoCancelExpiredWaitSeller();
  int AutoCompleteExpiredWaitBuyer();

  // Helper: whether viewer is allowed to see counterparty phone number (REQ-001, REQ-009).
  bool CanViewSellerPhone(const User* viewer, int64_t goods_id) const;

  // Formats seller contact summary card according to viewer permission.
  std::string FormatSellerContactCard(const User* viewer, int64_t goods_id) const;

  std::optional<Reservation> FindById(int64_t reservation_id) const;
  std::optional<Reservation> FindActiveByGoods(int64_t goods_id) const;
  std::vector<Reservation> ListByBuyer(int64_t buyer_id) const;
  std::vector<Reservation> ListBySeller(int64_t seller_id) const;

 private:
  Database* db_;
  GoodsRepository* goods_repo_;
  ReservationRepository* reservation_repo_;
  UserRepository* user_repo_;
  PermissionService* permission_service_;
  LogService* log_service_;
  NotificationService* notification_service_;
  Clock* clock_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_RESERVATION_SERVICE_H_
