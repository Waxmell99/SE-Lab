// Copyright 2026 SE-Lab Second-Hand Trading System
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/common/security.h"
#include "secondhand/domain/goods_state_machine.h"
#include "secondhand/service/app_context.h"

namespace {

int g_passed = 0;
int g_failed = 0;

#define CHECK_TRUE(cond, msg)                                           \
  do {                                                                   \
    if (cond) {                                                          \
      ++g_passed;                                                        \
    } else {                                                             \
      ++g_failed;                                                        \
      std::cerr << "[FAIL] " << __FUNCTION__ << ":" << __LINE__ << " "   \
                << (msg) << "\n";                                        \
    }                                                                    \
  } while (0)

struct TestFixture {
  secondhand::FakeClock* clock = nullptr;
  std::unique_ptr<secondhand::AppContext> ctx;
  secondhand::User admin;
  secondhand::User alice;
  secondhand::User bob;
  int64_t leaf_cat_id = 0;

  explicit TestFixture(const std::string& db_path = ":memory:") {
    auto fake = std::make_unique<secondhand::FakeClock>(1760000000);
    clock = fake.get();
    ctx = std::make_unique<secondhand::AppContext>(db_path, "test_backups",
                                                   std::move(fake));
    std::string err;
    const bool ok = ctx->Initialize(&err);
    CHECK_TRUE(ok, "AppContext Initialize failed: " + err);

    secondhand::User a;
    a.phone = "13800000000";
    a.nickname = "Admin";
    a.password_hash = secondhand::HashPassword("admin123");
    a.role = secondhand::UserRole::kAdmin;
    a.status = secondhand::AccountStatus::kActive;
    a.registered_at = clock->NowEpochSeconds();
    admin = a;
    admin.id = *ctx->user_repo()->Insert(a).data;

    alice = *ctx->auth_service()->Register("13800000001", "Alice", "pass123").data;
    bob = *ctx->auth_service()->Register("13800000002", "Bob", "pass123").data;

    auto p_cat = ctx->category_service()->CreateCategory(admin, "数码", 0);
    auto l_cat = ctx->category_service()->CreateCategory(admin, "外设", p_cat.data->id);
    leaf_cat_id = l_cat.data->id;
  }
};

void TestAuthLockoutAndPasswordSecurity() {
  TestFixture fx;
  // REQ-025: Salted hash never equals plaintext and never appears in logs
  CHECK_TRUE(fx.alice.password_hash != "pass123", "Password must be hashed");
  CHECK_TRUE(secondhand::VerifyPassword("pass123", fx.alice.password_hash),
              "VerifyPassword should succeed");

  // Duplicate phone / nickname rejected (REQ-002, REQ-019)
  auto dup_phone = fx.ctx->auth_service()->Register("13800000001", "NewName", "pass123");
  CHECK_TRUE(!dup_phone.ok, "Duplicate phone must be rejected");
  auto dup_nick = fx.ctx->auth_service()->Register("13800000009", "Alice", "pass123");
  CHECK_TRUE(!dup_nick.ok, "Duplicate nickname must be rejected");

  // REQ-003: 5 consecutive failed logins lock account for 10 minutes
  for (int i = 0; i < 5; ++i) {
    auto r = fx.ctx->auth_service()->Login("13800000001", "wrongpwd");
    CHECK_TRUE(!r.ok, "Wrong password should fail");
  }
  auto during_lock = fx.ctx->auth_service()->Login("13800000001", "pass123");
  CHECK_TRUE(!during_lock.ok, "Correct password must still be rejected during lock");

  fx.clock->AdvanceSeconds(601);
  auto after_lock = fx.ctx->auth_service()->Login("13800000001", "pass123");
  CHECK_TRUE(after_lock.ok, "Login should succeed after 10 minutes");

  // REQ-004: 3-step forgot password
  auto sms = fx.ctx->auth_service()->RequestPasswordResetCode("13800000001");
  CHECK_TRUE(sms.ok && sms.data.has_value(), "Mock SMS code should be generated");
  auto reset = fx.ctx->auth_service()->ResetPassword("13800000001", *sms.data, "newpass99");
  CHECK_TRUE(reset.ok, "ResetPassword should succeed");
  CHECK_TRUE(fx.ctx->auth_service()->Login("13800000001", "newpass99").ok,
              "Login with new password should succeed");

  // Verify no plaintext password in logs
  for (const auto& l : fx.ctx->log_repo()->FindAll(200)) {
    CHECK_TRUE(l.reason.find("newpass99") == std::string::npos &&
                    l.reason.find("wrongpwd") == std::string::npos,
                "Logs must never contain plaintext passwords");
  }
}

void TestStateMachineAndGoodsRules() {
  using secondhand::GoodsEvent;
  using secondhand::GoodsStateMachine;
  using secondhand::GoodsStatus;

  // REQ-007 & REQ-008 forbidden transitions
  CHECK_TRUE(!GoodsStateMachine::CanTransition(GoodsStatus::kCompleted,
                                                GoodsEvent::kTakeDown),
              "COMPLETED cannot revert");
  CHECK_TRUE(!GoodsStateMachine::CanTransition(GoodsStatus::kReserved,
                                                GoodsEvent::kTakeDown),
              "RESERVED cannot be taken down directly");
  CHECK_TRUE(!GoodsStateMachine::CanTransition(GoodsStatus::kTakenDown,
                                                GoodsEvent::kApprove),
              "TAKEN_DOWN must re-submit review before publishing");
  CHECK_TRUE(GoodsStateMachine::Transition(GoodsStatus::kViolation,
                                            GoodsEvent::kAppealRestore)
                  .data == GoodsStatus::kTakenDown,
              "Appeal restore must go to TAKEN_DOWN, not PUBLISHED");

  TestFixture fx;
  auto created = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "机械键盘", "青轴手感清脆", 200.0, "九成新",
      "仙林", {"kb.png"}, true);
  CHECK_TRUE(created.ok, "CreateGoods should succeed");
  auto approved = fx.ctx->audit_service()->ReviewGoods(
      fx.admin, created.data->id, true, "OK");
  CHECK_TRUE(approved.ok && approved.data->status == GoodsStatus::kPublished,
              "ReviewGoods approve should publish");

  // REQ-030: Modify price writes before/after price to OperationLog
  auto mod = fx.ctx->goods_service()->ModifyGoods(
      fx.alice, created.data->id, fx.leaf_cat_id, "机械键盘", "青轴降价出",
      180.0, "九成新", "仙林", {});
  CHECK_TRUE(mod.ok && std::fabs(mod.data->price - 180.0) < 0.01,
              "ModifyGoods should update price");

  bool found_price_log = false;
  for (const auto& l : fx.ctx->log_repo()->FindAll(50)) {
    if (l.action == "商品改价与编辑" &&
        l.before_state.find("200.00") != std::string::npos &&
        l.after_state.find("180.00") != std::string::npos) {
      found_price_log = true;
    }
  }
  CHECK_TRUE(found_price_log, "Price change before/after must be logged");

  // REQ-022: Rate limit >10 posts in 10 minutes
  for (int i = 0; i < 9; ++i) {
    auto r = fx.ctx->goods_service()->CreateGoods(
        fx.alice, fx.leaf_cat_id, "批量测试" + std::to_string(i), "desc", 10.0,
        "全新", "仙林", {}, false);
    CHECK_TRUE(r.ok, "Within 10 posts should succeed");
  }
  auto eleventh = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "第11条", "desc", 10.0, "全新", "仙林", {}, false);
  CHECK_TRUE(!eleventh.ok, "11th post within 10 minutes must be rate-limited");
}

void TestReservationConcurrencyIdempotencyAndStalePage() {
  TestFixture fx;
  auto charlie =
      *fx.ctx->auth_service()->Register("13800000003", "Charlie", "pass123").data;

  auto g = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "显示器", "27寸4K", 1200.0, "九五新", "鼓楼",
      {"mon.png"}, true);
  auto pub = fx.ctx->audit_service()->ReviewGoods(fx.admin, g.data->id, true, "OK");
  const int initial_ver = pub.data->version;

  // REQ-001: Cannot reserve own goods; guest cannot see phone
  CHECK_TRUE(!fx.ctx->reservation_service()
                   ->Reserve(fx.alice, pub.data->id, "SELF-1", initial_ver, "")
                   .ok,
              "Seller cannot reserve own goods");
  CHECK_TRUE(!fx.ctx->reservation_service()->CanViewSellerPhone(nullptr, pub.data->id),
              "Guest cannot view seller phone");

  // REQ-015: Stale page version rejected after price edit
  auto edited = fx.ctx->goods_service()->ModifyGoods(
      fx.alice, pub.data->id, fx.leaf_cat_id, "显示器", "27寸4K降价", 1100.0,
      "九五新", "鼓楼", {});
  auto stale = fx.ctx->reservation_service()->Reserve(
      fx.bob, pub.data->id, "STALE-1", initial_ver, "hi");
  CHECK_TRUE(!stale.ok && stale.message.find("1100.00") != std::string::npos,
              "Stale page must be rejected with current price");

  // REQ-013 & REQ-014: Fresh version succeeds; duplicate requestId returns same record;
  // second buyer is rejected cleanly.
  auto res1 = fx.ctx->reservation_service()->Reserve(
      fx.bob, pub.data->id, "IDEM-001", edited.data->version, "明天看货");
  CHECK_TRUE(res1.ok, "First reservation should succeed");
  CHECK_TRUE(fx.ctx->reservation_service()->CanViewSellerPhone(&fx.bob, pub.data->id),
              "Buyer can view seller phone after reservation");

  auto idem = fx.ctx->reservation_service()->Reserve(
      fx.bob, pub.data->id, "IDEM-001", edited.data->version, "明天看货");
  CHECK_TRUE(idem.ok && idem.data->id == res1.data->id,
              "Duplicate requestId must return original reservation");

  auto race = fx.ctx->reservation_service()->Reserve(
      charlie, pub.data->id, "RACE-002", edited.data->version, "我也要");
  CHECK_TRUE(!race.ok && race.message.find("约走") != std::string::npos,
              "Competing buyer must be rejected as already reserved");

  // REQ-030 & REQ-008: Cannot modify or take down while RESERVED
  CHECK_TRUE(!fx.ctx->goods_service()
                   ->ModifyGoods(fx.alice, pub.data->id, fx.leaf_cat_id, "显示器",
                                 "改描述", 999.0, "九五新", "鼓楼", {})
                   .ok,
              "Cannot modify goods while RESERVED");
  CHECK_TRUE(!fx.ctx->goods_service()->TakeDown(fx.alice, pub.data->id, "下架").ok,
              "Cannot take down goods while RESERVED");

  // Complete full transaction -> deal_price frozen at 1100.0 & GMV counted
  auto deliv = fx.ctx->reservation_service()->ConfirmDeliveredBySeller(
      fx.alice, res1.data->id, "今晚7点", "图书馆门口");
  CHECK_TRUE(deliv.ok && deliv.data->status == secondhand::ReservationStatus::kWaitBuyer,
              "Seller confirm delivered should move to WAIT_BUYER");

  // REQ-010: Buyer cannot cancel after seller delivered
  CHECK_TRUE(!fx.ctx->reservation_service()->CancelByBuyer(fx.bob, res1.data->id).ok,
              "Buyer cannot cancel after seller marked delivered");

  auto done = fx.ctx->reservation_service()->ConfirmReceiptByBuyer(fx.bob, res1.data->id);
  CHECK_TRUE(done.ok && std::fabs(done.data->deal_price - 1100.0) < 0.01,
              "Confirm receipt should freeze deal_price");

  const auto stats = fx.ctx->statistics_service()->ComputeSummary();
  CHECK_TRUE(stats.completed_order_count == 1 &&
                  std::fabs(stats.total_gmv - 1100.0) < 0.01,
              "GMV should reflect completed order");

  // REQ-007: Copy completed goods as new draft
  auto copied = fx.ctx->goods_service()->CopyAsNew(fx.alice, pub.data->id);
  CHECK_TRUE(copied.ok && copied.data->status == secondhand::GoodsStatus::kDraft &&
                  copied.data->id != pub.data->id,
              "CopyAsNew should create a new draft");
}

void TestTimeoutsSchedulerAndGovernance() {
  TestFixture fx;
  // 1. Timeout 48h reminder + 72h auto-cancel (REQ-011, REQ-027)
  auto g1 = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "自行车", "代步车", 300.0, "八成新", "仙林", {}, true);
  auto p1 = fx.ctx->audit_service()->ReviewGoods(fx.admin, g1.data->id, true, "OK");
  auto r1 = fx.ctx->reservation_service()->Reserve(
      fx.bob, p1.data->id, "TO-1", p1.data->version, "");
  CHECK_TRUE(r1.ok, "Reserve for timeout test");

  fx.clock->AdvanceSeconds(49 * 3600);
  auto sweep1 = fx.ctx->scheduler_service()->RunSweep(fx.ctx->reservation_service());
  CHECK_TRUE(sweep1.ok && sweep1.data->find("48h提醒 1") != std::string::npos,
              "Should send 48h reminder once");
  auto sweep1_again = fx.ctx->scheduler_service()->RunSweep(fx.ctx->reservation_service());
  CHECK_TRUE(sweep1_again.ok &&
                  sweep1_again.data->find("48h提醒 0") != std::string::npos,
              "48h reminder must be idempotent");

  fx.clock->AdvanceSeconds(24 * 3600);
  auto sweep2 = fx.ctx->scheduler_service()->RunSweep(fx.ctx->reservation_service());
  CHECK_TRUE(sweep2.ok && sweep2.data->find("72h自动取消 1") != std::string::npos,
              "Should auto-cancel at 72h");
  CHECK_TRUE(fx.ctx->goods_service()->FindById(p1.data->id)->status ==
                  secondhand::GoodsStatus::kPublished,
              "Goods should return to PUBLISHED after auto-cancel");

  // 2. 72h auto-complete + 7-day dispute window (REQ-012)
  auto p1_ref = fx.ctx->goods_service()->FindById(p1.data->id);
  auto r2 = fx.ctx->reservation_service()->Reserve(
      fx.bob, p1_ref->id, "TO-2", p1_ref->version, "");
  fx.ctx->reservation_service()->ConfirmDeliveredBySeller(
      fx.alice, r2.data->id, "今天", "宿舍楼下");
  fx.clock->AdvanceSeconds(73 * 3600);
  auto sweep3 = fx.ctx->scheduler_service()->RunSweep(fx.ctx->reservation_service());
  CHECK_TRUE(sweep3.ok && sweep3.data->find("72h自动完成 1") != std::string::npos,
              "Should auto-complete at 72h");
  auto dispute = fx.ctx->audit_service()->DisputeAutoCompletedReservation(
      fx.bob, r2.data->id, "实物与描述不符");
  CHECK_TRUE(dispute.ok, "Dispute within 7 days should succeed");

  // 3. Scheduler 3-consecutive-failure alarm (REQ-027)
  for (int i = 0; i < 3; ++i) {
    fx.ctx->scheduler_service()->RunSweep(fx.ctx->reservation_service(), true);
  }
  CHECK_TRUE(fx.ctx->scheduler_service()->GetStatus().alarm_triggered,
              "3 consecutive scheduler failures must trigger alarm");

  // 4. Violation cascades to active reservation + Admin 7-day revoke (REQ-016, REQ-031)
  auto g2 = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "疑似禁售品", "测试", 500.0, "全新", "仙林", {}, true);
  auto p2 = fx.ctx->audit_service()->ReviewGoods(fx.admin, g2.data->id, true, "OK");
  auto r3 = fx.ctx->reservation_service()->Reserve(
      fx.bob, p2.data->id, "VIO-1", p2.data->version, "");
  auto vio = fx.ctx->audit_service()->MarkGoodsViolation(
      fx.admin, p2.data->id, "禁售品", "内部审核备注:高风险");
  CHECK_TRUE(vio.ok && vio.data->status == secondhand::GoodsStatus::kViolation,
              "Goods should transition to VIOLATION");
  CHECK_TRUE(fx.ctx->reservation_service()->FindById(r3.data->id)->status ==
                  secondhand::ReservationStatus::kTerminatedViolation,
              "Active reservation must be terminated on violation");

  // REQ-023: Buyer visible logs must strip internal_note
  for (const auto& l : fx.ctx->log_service()->QueryVisibleLogs(fx.bob, 100)) {
    CHECK_TRUE(l.internal_note.empty(), "Buyer must never see internal_note");
  }

  // REQ-031: Find revocable violation log and revoke within 7 days
  int64_t revocable_log_id = 0;
  for (const auto& l : fx.ctx->log_repo()->FindAll(100)) {
    if (l.action == "管理员判违规" && l.target_id == p2.data->id) {
      revocable_log_id = l.id;
      break;
    }
  }
  CHECK_TRUE(revocable_log_id > 0, "Violation log should be revocable");
  auto rev = fx.ctx->penalty_service()->RevokeAdminOperation(
      fx.admin, revocable_log_id, "核实为误判");
  CHECK_TRUE(rev.ok, "Admin revoke within 7 days should succeed");

  // 5. Ban takes down PUBLISHED goods, keeps RESERVED goods intact (REQ-005)
  auto g_pub = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "在售耳机", "desc", 99.0, "九成新", "仙林", {}, true);
  fx.ctx->audit_service()->ReviewGoods(fx.admin, g_pub.data->id, true, "OK");

  auto g_res = fx.ctx->goods_service()->CreateGoods(
      fx.alice, fx.leaf_cat_id, "已约台灯", "desc", 45.0, "九成新", "仙林", {}, true);
  auto g_res_p = fx.ctx->audit_service()->ReviewGoods(fx.admin, g_res.data->id, true, "OK");
  fx.ctx->reservation_service()->Reserve(
      fx.bob, g_res_p.data->id, "BAN-RES-1", g_res_p.data->version, "");

  auto ban = fx.ctx->penalty_service()->IssuePenalty(
      fx.admin, fx.alice.id, secondhand::PenaltyType::kBan, "严重违规测试");
  CHECK_TRUE(ban.ok, "Ban penalty should succeed");
  CHECK_TRUE(fx.ctx->goods_service()->FindById(g_pub.data->id)->status ==
                  secondhand::GoodsStatus::kTakenDown,
              "PUBLISHED goods must be taken down on ban");
  CHECK_TRUE(fx.ctx->goods_service()->FindById(g_res.data->id)->status ==
                  secondhand::GoodsStatus::kReserved,
              "RESERVED goods must remain intact on ban");

  // Single appeal within 7 days unbans user without auto-publishing goods
  auto app = fx.ctx->penalty_service()->SubmitAppeal(
      fx.alice, ban.data->id, 0, "请求复核解封");
  CHECK_TRUE(app.ok, "First appeal should succeed");
  auto app2 = fx.ctx->penalty_service()->SubmitAppeal(
      fx.alice, ban.data->id, 0, "重复申诉");
  CHECK_TRUE(!app2.ok, "Second appeal for same penalty must fail");

  auto review_app = fx.ctx->penalty_service()->ReviewAppeal(
      fx.admin, app.data->id, true, "复核通过");
  CHECK_TRUE(review_app.ok, "ReviewAppeal approve should succeed");
  CHECK_TRUE(fx.ctx->user_service()->FindById(fx.alice.id)->status ==
                  secondhand::AccountStatus::kActive,
              "User should be ACTIVE after approved appeal");
  CHECK_TRUE(fx.ctx->goods_service()->FindById(g_pub.data->id)->status ==
                  secondhand::GoodsStatus::kTakenDown,
              "Goods must stay TAKEN_DOWN after unban");

  // 6. Unauthorized access triggers SECURITY log & frequent alarm (REQ-006)
  for (int i = 0; i < 3; ++i) {
    auto unauth = fx.ctx->goods_service()->TakeDown(fx.bob, g_pub.data->id, "越权下架");
    CHECK_TRUE(!unauth.ok, "Unauthorized takedown must be blocked");
  }
  CHECK_TRUE(fx.ctx->log_repo()->CountSecurityLogsByOperatorSince(
                  fx.bob.id, fx.clock->NowEpochSeconds() - 300) >= 3,
              "Security logs must be recorded");

  // 7. Non-empty category cannot be deleted (REQ-018)
  CHECK_TRUE(!fx.ctx->category_service()->DeleteCategory(fx.admin, fx.leaf_cat_id).ok,
              "Non-empty category must not be deleted");
}

void TestBackupAndRestore() {
  namespace fs = std::filesystem;
  const std::string db_file = "test_backup_roundtrip.db";
  fs::remove(db_file);
  fs::remove_all("test_backups");
  {
    TestFixture fx(db_file);
    auto bkp = fx.ctx->backup_service()->CreateBackup(fx.admin, "FULL");
    CHECK_TRUE(bkp.ok && bkp.data.has_value(), "Full backup should succeed");

    // Mutate after backup
    auto extra = fx.ctx->auth_service()->Register("13999999999", "AfterBackup", "123456");
    CHECK_TRUE(extra.ok, "Register after backup");

    // Restore from backup and verify state reverted
    auto restored =
        fx.ctx->backup_service()->RestoreFromBackup(fx.admin, bkp.data->full_path);
    CHECK_TRUE(restored.ok, "RestoreFromBackup should succeed");
    CHECK_TRUE(!fx.ctx->user_repo()->FindByPhone("13999999999").has_value(),
                "User created after backup should disappear after restore");
  }
  fs::remove(db_file);
  fs::remove_all("test_backups");
}

}  // namespace

int main() {
  TestAuthLockoutAndPasswordSecurity();
  TestStateMachineAndGoodsRules();
  TestReservationConcurrencyIdempotencyAndStalePage();
  TestTimeoutsSchedulerAndGovernance();
  TestBackupAndRestore();

  std::cout << "========================================\n";
  std::cout << "SecondHand Core Tests Summary: " << g_passed << " passed, "
            << g_failed << " failed.\n";
  std::cout << "========================================\n";
  return g_failed == 0 ? 0 : 1;
}
