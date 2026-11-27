// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_DOMAIN_ENUMS_H_
#define SECONDHAND_DOMAIN_ENUMS_H_

#include <string>

namespace secondhand {

// Maps directly to UML class diagram enum UserRole (REQ-001).
// Note: Seller is not an independent account role; it is derived via User::IsSeller().
enum class UserRole {
  kGuest = 0,
  kBuyer = 1,
  kAdmin = 2,
};

// Maps directly to UML class diagram enum AccountStatus (REQ-005, REQ-021).
enum class AccountStatus {
  kActive = 0,
  kBanned = 1,
  kDeregistered = 2,
};

// Maps directly to UML class diagram enum GoodsStatus (REQ-007, REQ-008).
enum class GoodsStatus {
  kDraft = 0,
  kPendingReview = 1,
  kPublished = 2,
  kReserved = 3,
  kCompleted = 4,
  kTakenDown = 5,
  kViolation = 6,
};

// Events accepted by GoodsStateMachine (UML state diagram).
enum class GoodsEvent {
  kSubmitReview = 0,
  kApprove = 1,
  kReject = 2,
  kReserve = 3,
  kReleaseReservation = 4,
  kComplete = 5,
  kTakeDown = 6,
  kBanAutoTakeDown = 7,
  kMarkViolation = 8,
  kAppealRestore = 9,
  kAdminRevokeRestore = 10,
};

// Maps directly to UML class diagram enum ReservationStatus (REQ-009~012, REQ-019).
enum class ReservationStatus {
  kWaitSeller = 0,
  kWaitBuyer = 1,
  kCompleted = 2,
  kCancelled = 3,
  kRejected = 4,
  kTerminatedViolation = 5,
  kAutoCancelled = 6,
};

// Maps directly to UML class diagram enum ReportStatus (REQ-022).
enum class ReportStatus {
  kPending = 0,
  kClosed = 1,
  kWarned = 2,
  kViolated = 3,
};

// Maps directly to UML class diagram enum PenaltyType (REQ-005).
enum class PenaltyType {
  kWarning = 0,
  kBan = 1,
};

std::string ToDbString(UserRole role);
std::string ToDisplayString(UserRole role);
UserRole ParseUserRole(const std::string& text);

std::string ToDbString(AccountStatus status);
std::string ToDisplayString(AccountStatus status);
AccountStatus ParseAccountStatus(const std::string& text);

std::string ToDbString(GoodsStatus status);
std::string ToDisplayString(GoodsStatus status);
GoodsStatus ParseGoodsStatus(const std::string& text);

std::string ToDbString(ReservationStatus status);
std::string ToDisplayString(ReservationStatus status);
ReservationStatus ParseReservationStatus(const std::string& text);

std::string ToDbString(ReportStatus status);
std::string ToDisplayString(ReportStatus status);
ReportStatus ParseReportStatus(const std::string& text);

std::string ToDbString(PenaltyType type);
std::string ToDisplayString(PenaltyType type);
PenaltyType ParsePenaltyType(const std::string& text);

}  // namespace secondhand

#endif  // SECONDHAND_DOMAIN_ENUMS_H_
