// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/auth_service.h"

#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "secondhand/common/security.h"
#include "secondhand/domain/goods_state_machine.h"

namespace secondhand {

namespace {

constexpr int kMaxLoginFailures = 5;
constexpr int64_t kLoginLockSeconds = 600;       // 10 minutes (REQ-003)
constexpr int64_t kSmsCodeValidSeconds = 300;    // 5 minutes

}  // namespace

// ==================== PermissionService ====================

PermissionService::PermissionService(LogService* log_service,
                                     NotificationService* notification_service)
    : log_service_(log_service), notification_service_(notification_service) {}

ServiceResult<void> PermissionService::RequireAdmin(
    const User& actor,
    const std::string& action,
    const std::string& target_type,
    int64_t target_id,
    const std::string& source_ip) const {
  if (actor.role == UserRole::kAdmin && actor.status == AccountStatus::kActive) {
    return ServiceResult<void>::Success();
  }
  const bool alarm = log_service_->RecordSecurityViolation(
      actor.id, ToDisplayString(actor.role), target_type, target_id, action,
      "非管理员尝试执行管理操作", source_ip);
  if (alarm) {
    notification_service_->NotifyAllAdmins(
        "安全报警",
        "用户 ID=" + std::to_string(actor.id) +
            " 短时间内频繁触发越权操作（来源 IP: " + source_ip + "）");
  }
  return ServiceResult<void>::Failure("越权拦截：该操作仅允许管理员执行");
}

ServiceResult<void> PermissionService::RequireOwnership(
    const User& actor,
    int64_t owner_id,
    const std::string& action,
    const std::string& target_type,
    int64_t target_id,
    const std::string& deny_message,
    const std::string& source_ip) const {
  if (actor.id == owner_id && actor.status == AccountStatus::kActive) {
    return ServiceResult<void>::Success();
  }
  const bool alarm = log_service_->RecordSecurityViolation(
      actor.id, ToDisplayString(actor.role), target_type, target_id, action,
      deny_message, source_ip);
  if (alarm) {
    notification_service_->NotifyAllAdmins(
        "安全报警",
        "用户 ID=" + std::to_string(actor.id) +
            " 短时间内频繁越权访问他人资源（来源 IP: " + source_ip + "）");
  }
  return ServiceResult<void>::Failure(deny_message);
}

// ==================== AuthService ====================

AuthService::AuthService(UserRepository* user_repo,
                         LogService* log_service,
                         Clock* clock)
    : user_repo_(user_repo), log_service_(log_service), clock_(clock) {}

ServiceResult<User> AuthService::Register(const std::string& phone,
                                          const std::string& nickname,
                                          const std::string& password,
                                          const std::string& source_ip) {
  if (!IsValidPhone(phone)) {
    return ServiceResult<User>::Failure("手机号格式不正确（需 11 位数字）");
  }
  if (nickname.empty() || nickname.size() > 32) {
    return ServiceResult<User>::Failure("昵称不能为空且不超过 32 字节");
  }
  if (password.size() < 6) {
    return ServiceResult<User>::Failure("密码长度不能少于 6 位");
  }
  if (user_repo_->FindByPhone(phone).has_value()) {
    return ServiceResult<User>::Failure("该手机号已注册，请直接登录");
  }
  if (user_repo_->FindByNickname(nickname).has_value()) {
    return ServiceResult<User>::Failure("该昵称已被占用，请更换昵称");
  }

  User user;
  user.phone = phone;
  user.nickname = nickname;
  user.password_hash = HashPassword(password);
  user.role = UserRole::kBuyer;  // REQ-001 & REQ-002: default buyer
  user.status = AccountStatus::kActive;
  user.registered_at = clock_->NowEpochSeconds();

  auto inserted = user_repo_->Insert(user);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<User>::Failure("注册失败：" + inserted.message);
  }
  user.id = *inserted.data;

  // REQ-025: Never record plaintext password in logs.
  log_service_->RecordOperation(user.id, ToDisplayString(user.role), "USER",
                                user.id, "用户注册", "", "ACTIVE",
                                "手机号注册成功", "", source_ip);
  return ServiceResult<User>::Success(user, "注册成功，默认身份为买家");
}

ServiceResult<User> AuthService::Login(const std::string& phone,
                                       const std::string& password,
                                       const std::string& source_ip) {
  const int64_t now = clock_->NowEpochSeconds();
  auto user_opt = user_repo_->FindByPhone(phone);
  if (!user_opt.has_value()) {
    log_service_->RecordOperation(0, "游客", "USER", 0, "登录失败", "", "",
                                  "手机号未注册：" + MaskPhone(phone), "",
                                  source_ip);
    return ServiceResult<User>::Failure("手机号未注册或密码错误");
  }

  User user = *user_opt;
  if (user.status == AccountStatus::kBanned) {
    log_service_->RecordOperation(user.id, ToDisplayString(user.role), "USER",
                                  user.id, "登录失败", "BANNED", "BANNED",
                                  "账号已封禁", "", source_ip);
    return ServiceResult<User>::Failure("该账号已被封禁，7天内可联系管理员申诉");
  }
  if (user.status == AccountStatus::kDeregistered) {
    return ServiceResult<User>::Failure("该账号已注销");
  }

  // REQ-003: Reject login during 10-minute lock even if password is correct.
  if (user.IsLocked(now)) {
    const int64_t remaining = user.lock_until - now;
    log_service_->RecordOperation(user.id, ToDisplayString(user.role), "USER",
                                  user.id, "登录被锁定拒绝", "", "",
                                  "账号处于10分钟锁定期", "", source_ip);
    return ServiceResult<User>::Failure(
        "连续输错密码次数过多，账号已锁定，请 " +
        std::to_string((remaining + 59) / 60) + " 分钟后再试");
  }

  if (!VerifyPassword(password, user.password_hash)) {
    const int next_fails = user.login_fail_count + 1;
    int64_t lock_until = 0;
    std::string msg;
    if (next_fails >= kMaxLoginFailures) {
      lock_until = now + kLoginLockSeconds;
      msg = "密码错误已达 5 次，账号锁定 10 分钟";
    } else {
      msg = "密码错误（还可尝试 " +
            std::to_string(kMaxLoginFailures - next_fails) + " 次）";
    }
    user_repo_->UpdateLoginFailure(user.id, next_fails, lock_until);
    log_service_->RecordOperation(user.id, ToDisplayString(user.role), "USER",
                                  user.id, "登录失败", "", "", msg, "",
                                  source_ip);
    return ServiceResult<User>::Failure(msg);
  }

  // Reset failure counters on successful login.
  user_repo_->UpdateLoginFailure(user.id, 0, 0);
  user.login_fail_count = 0;
  user.lock_until = 0;
  log_service_->RecordOperation(user.id, ToDisplayString(user.role), "USER",
                                user.id, "登录成功", "", "ONLINE", "校验通过",
                                "", source_ip);
  return ServiceResult<User>::Success(user, "登录成功");
}

ServiceResult<std::string> AuthService::RequestPasswordResetCode(
    const std::string& phone) {
  auto user_opt = user_repo_->FindByPhone(phone);
  if (!user_opt.has_value() ||
      user_opt->status == AccountStatus::kDeregistered) {
    return ServiceResult<std::string>::Failure("该手机号未注册");
  }

  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_int_distribution<int> dist(100000, 999999);
  char code_buf[16];
  std::snprintf(code_buf, sizeof(code_buf), "%06d", dist(gen));

  SmsCodeEntry entry;
  entry.code = code_buf;
  entry.expire_at = clock_->NowEpochSeconds() + kSmsCodeValidSeconds;
  reset_codes_[phone] = entry;

  return ServiceResult<std::string>::Success(
      entry.code,
      "模拟短信网关已发送验证码：" + entry.code + "（5分钟内有效）");
}

ServiceResult<void> AuthService::ResetPassword(const std::string& phone,
                                               const std::string& code,
                                               const std::string& new_password,
                                               const std::string& source_ip) {
  if (new_password.size() < 6) {
    return ServiceResult<void>::Failure("新密码长度不能少于 6 位");
  }
  auto it = reset_codes_.find(phone);
  if (it == reset_codes_.end() ||
      it->second.expire_at < clock_->NowEpochSeconds() ||
      it->second.code != code) {
    return ServiceResult<void>::Failure("验证码错误或已过期");
  }
  auto user_opt = user_repo_->FindByPhone(phone);
  if (!user_opt.has_value()) {
    return ServiceResult<void>::Failure("用户不存在");
  }

  if (!user_repo_->UpdatePasswordHash(user_opt->id, HashPassword(new_password))) {
    return ServiceResult<void>::Failure("更新密码失败");
  }
  reset_codes_.erase(it);
  log_service_->RecordOperation(user_opt->id, ToDisplayString(user_opt->role),
                                "USER", user_opt->id, "找回密码重置", "", "",
                                "短信验证码校验通过并重置密码", "", source_ip);
  return ServiceResult<void>::Success("密码重置成功，请使用新密码登录");
}

// ==================== UserService ====================

UserService::UserService(Database* db,
                         UserRepository* user_repo,
                         GoodsRepository* goods_repo,
                         LogService* log_service)
    : db_(db),
      user_repo_(user_repo),
      goods_repo_(goods_repo),
      log_service_(log_service) {}

std::optional<User> UserService::FindById(int64_t user_id) const {
  return user_repo_->FindById(user_id);
}

std::vector<User> UserService::ListAllUsers() const {
  return user_repo_->FindAll();
}

ServiceResult<void> UserService::Deregister(const User& actor,
                                            const std::string& source_ip) {
  if (actor.role == UserRole::kAdmin) {
    return ServiceResult<void>::Failure("管理员账号不可自行注销");
  }
  auto fresh = user_repo_->FindById(actor.id);
  if (!fresh.has_value() || fresh->status == AccountStatus::kDeregistered) {
    return ServiceResult<void>::Failure("账号不存在或已注销");
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<void>::Failure("事务开启失败：" + err);
  }

  // Mask phone with unique suffix so unique constraint stays satisfied (REQ-021).
  const std::string masked =
      MaskPhone(fresh->phone) + "#D" + std::to_string(fresh->id);
  if (!user_repo_->DeregisterUser(fresh->id, masked)) {
    return ServiceResult<void>::Failure("注销用户失败");
  }

  // Take down published goods; preserve historical goods/reservations/logs.
  for (const auto& g : goods_repo_->FindBySeller(fresh->id)) {
    if (g.status == GoodsStatus::kPublished) {
      auto next = GoodsStateMachine::Transition(g.status, GoodsEvent::kTakeDown);
      if (next.ok && next.data.has_value()) {
        goods_repo_->UpdateStatusAndOpinion(g.id, *next.data, "用户注销自动下架");
      }
    }
  }

  log_service_->RecordOperation(fresh->id, ToDisplayString(fresh->role), "USER",
                                fresh->id, "账号注销", "ACTIVE", "DEREGISTERED",
                                "用户主动注销，手机号已脱敏，历史数据保留", "",
                                source_ip);
  if (!tx.Commit(&err)) {
    return ServiceResult<void>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<void>::Success("账号已注销，历史交易与日志已保留");
}

}  // namespace secondhand
