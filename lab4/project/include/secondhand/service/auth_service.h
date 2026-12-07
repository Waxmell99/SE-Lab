// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_AUTH_SERVICE_H_
#define SECONDHAND_SERVICE_AUTH_SERVICE_H_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/domain/entities.h"
#include "secondhand/repository/repositories.h"
#include "secondhand/service/platform_service.h"

namespace secondhand {

// Module 1a: Permission & Ownership Guard (REQ-001, REQ-006).
class PermissionService {
 public:
  PermissionService(LogService* log_service, NotificationService* notification_service);

  ServiceResult<void> RequireAdmin(const User& actor,
                                   const std::string& action,
                                   const std::string& target_type,
                                   int64_t target_id,
                                   const std::string& source_ip = "127.0.0.1") const;

  ServiceResult<void> RequireOwnership(const User& actor,
                                       int64_t owner_id,
                                       const std::string& action,
                                       const std::string& target_type,
                                       int64_t target_id,
                                       const std::string& deny_message,
                                       const std::string& source_ip = "127.0.0.1") const;

 private:
  LogService* log_service_;
  NotificationService* notification_service_;
};

// Module 1b: Authentication & Mock SMS Password Reset (REQ-001~004, REQ-025).
class AuthService {
 public:
  AuthService(UserRepository* user_repo, LogService* log_service, Clock* clock);

  // REQ-002: Register using phone, nickname, password (role defaults to BUYER).
  ServiceResult<User> Register(const std::string& phone,
                               const std::string& nickname,
                               const std::string& password,
                               const std::string& source_ip = "127.0.0.1");

  // REQ-003: Login with phone + password; 5 consecutive failures lock for 10 minutes.
  ServiceResult<User> Login(const std::string& phone,
                            const std::string& password,
                            const std::string& source_ip = "127.0.0.1");

  // REQ-004: Step 1 & 2 of forgot-password flow via mock SMS gateway.
  ServiceResult<std::string> RequestPasswordResetCode(const std::string& phone);

  // REQ-004: Step 3 of forgot-password flow.
  ServiceResult<void> ResetPassword(const std::string& phone,
                                    const std::string& code,
                                    const std::string& new_password,
                                    const std::string& source_ip = "127.0.0.1");

 private:
  struct SmsCodeEntry {
    std::string code;
    int64_t expire_at = 0;
  };

  UserRepository* user_repo_;
  LogService* log_service_;
  Clock* clock_;
  std::map<std::string, SmsCodeEntry> reset_codes_;
};

// Module 1c: User Profile & Soft Deregistration (REQ-001, REQ-021).
class UserService {
 public:
  UserService(Database* db,
              UserRepository* user_repo,
              GoodsRepository* goods_repo,
              LogService* log_service);

  std::optional<User> FindById(int64_t user_id) const;
  std::vector<User> ListAllUsers() const;

  // REQ-021: Soft deregister user, mask phone, take down published goods, preserve history.
  ServiceResult<void> Deregister(const User& actor,
                                 const std::string& source_ip = "127.0.0.1");

 private:
  Database* db_;
  UserRepository* user_repo_;
  GoodsRepository* goods_repo_;
  LogService* log_service_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_AUTH_SERVICE_H_
