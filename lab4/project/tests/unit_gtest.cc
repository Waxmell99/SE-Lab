// Copyright 2026 SE-Lab Second-Hand Trading System
// Lab 4 Section 2.2.1: GoogleTest Unit Test Suite & Boundary Coverage Analysis.
// Target subsystem: GoodsStateMachine (7-state, 11-event core state machine)
// and Security/Validation pure utility functions.

#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/common/security.h"
#include "secondhand/domain/enums.h"
#include "secondhand/domain/goods_state_machine.h"
#include "secondhand/service/app_context.h"

namespace secondhand {
namespace {

// Case 1: Terminal state COMPLETED must reject every outgoing transition event (REQ-007).
TEST(GoodsStateMachineUnitTest, TerminalCompletedRejectsAllEvents) {
  const std::vector<GoodsEvent> all_events = {
      GoodsEvent::kSubmitReview,       GoodsEvent::kApprove,
      GoodsEvent::kReject,             GoodsEvent::kReserve,
      GoodsEvent::kReleaseReservation, GoodsEvent::kComplete,
      GoodsEvent::kTakeDown,           GoodsEvent::kBanAutoTakeDown,
      GoodsEvent::kMarkViolation,      GoodsEvent::kAppealRestore,
      GoodsEvent::kAdminRevokeRestore};
  for (GoodsEvent ev : all_events) {
    auto res = GoodsStateMachine::Transition(GoodsStatus::kCompleted, ev,
                                             GoodsStatus::kPublished);
    EXPECT_FALSE(res.ok);
    EXPECT_FALSE(GoodsStateMachine::CanTransition(GoodsStatus::kCompleted, ev));
  }
}

// Case 2: kSubmitReview valid from DRAFT and TAKEN_DOWN, rejected from others.
TEST(GoodsStateMachineUnitTest, SubmitReviewValidAndInvalidBoundaries) {
  auto from_draft = GoodsStateMachine::Transition(GoodsStatus::kDraft,
                                                  GoodsEvent::kSubmitReview);
  ASSERT_TRUE(from_draft.ok);
  EXPECT_EQ(*from_draft.data, GoodsStatus::kPendingReview);

  auto from_takedown = GoodsStateMachine::Transition(GoodsStatus::kTakenDown,
                                                     GoodsEvent::kSubmitReview);
  ASSERT_TRUE(from_takedown.ok);
  EXPECT_EQ(*from_takedown.data, GoodsStatus::kPendingReview);

  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPendingReview,
                                             GoodsEvent::kSubmitReview)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kSubmitReview)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kReserved,
                                             GoodsEvent::kSubmitReview)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kViolation,
                                             GoodsEvent::kSubmitReview)
                   .ok);
}

// Case 3: kApprove & kReject boundaries on PENDING_REVIEW vs TAKEN_DOWN/DRAFT.
TEST(GoodsStateMachineUnitTest, ReviewApproveAndRejectBoundaries) {
  auto approve_ok = GoodsStateMachine::Transition(GoodsStatus::kPendingReview,
                                                  GoodsEvent::kApprove);
  ASSERT_TRUE(approve_ok.ok);
  EXPECT_EQ(*approve_ok.data, GoodsStatus::kPublished);

  // REQ-008: TAKEN_DOWN cannot directly approve without re-submitting review.
  auto approve_takedown = GoodsStateMachine::Transition(GoodsStatus::kTakenDown,
                                                        GoodsEvent::kApprove);
  EXPECT_FALSE(approve_takedown.ok);

  auto reject_ok = GoodsStateMachine::Transition(GoodsStatus::kPendingReview,
                                                 GoodsEvent::kReject);
  ASSERT_TRUE(reject_ok.ok);
  EXPECT_EQ(*reject_ok.data, GoodsStatus::kDraft);

  EXPECT_FALSE(
      GoodsStateMachine::Transition(GoodsStatus::kDraft, GoodsEvent::kReject)
          .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kReject)
                   .ok);
}

// Case 4: Reservation lifecycle transitions (kReserve, kReleaseReservation, kComplete).
TEST(GoodsStateMachineUnitTest, ReservationLifecycleTransitions) {
  auto res_ok = GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                              GoodsEvent::kReserve);
  ASSERT_TRUE(res_ok.ok);
  EXPECT_EQ(*res_ok.data, GoodsStatus::kReserved);

  // Already RESERVED or DRAFT cannot be reserved.
  EXPECT_FALSE(
      GoodsStateMachine::Transition(GoodsStatus::kReserved, GoodsEvent::kReserve)
          .ok);
  EXPECT_FALSE(
      GoodsStateMachine::Transition(GoodsStatus::kDraft, GoodsEvent::kReserve)
          .ok);

  auto rel_ok = GoodsStateMachine::Transition(GoodsStatus::kReserved,
                                              GoodsEvent::kReleaseReservation);
  ASSERT_TRUE(rel_ok.ok);
  EXPECT_EQ(*rel_ok.data, GoodsStatus::kPublished);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kReleaseReservation)
                   .ok);

  auto comp_ok = GoodsStateMachine::Transition(GoodsStatus::kReserved,
                                               GoodsEvent::kComplete);
  ASSERT_TRUE(comp_ok.ok);
  EXPECT_EQ(*comp_ok.data, GoodsStatus::kCompleted);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kComplete)
                   .ok);
}

// Case 5: kTakeDown distinguishes RESERVED (specific warning) vs PUBLISHED vs others.
TEST(GoodsStateMachineUnitTest, TakeDownBranchesAndReservedProtection) {
  auto pub_td = GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                              GoodsEvent::kTakeDown);
  ASSERT_TRUE(pub_td.ok);
  EXPECT_EQ(*pub_td.data, GoodsStatus::kTakenDown);

  auto res_td = GoodsStateMachine::Transition(GoodsStatus::kReserved,
                                              GoodsEvent::kTakeDown);
  EXPECT_FALSE(res_td.ok);
  EXPECT_NE(res_td.message.find("已预约"), std::string::npos);

  auto draft_td =
      GoodsStateMachine::Transition(GoodsStatus::kDraft, GoodsEvent::kTakeDown);
  EXPECT_FALSE(draft_td.ok);
}

// Case 6: kBanAutoTakeDown takes down PUBLISHED/PENDING_REVIEW, protects RESERVED (REQ-005).
TEST(GoodsStateMachineUnitTest, BanAutoTakeDownProtectsReservedGoods) {
  EXPECT_EQ(*GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                           GoodsEvent::kBanAutoTakeDown)
                 .data,
            GoodsStatus::kTakenDown);
  EXPECT_EQ(*GoodsStateMachine::Transition(GoodsStatus::kPendingReview,
                                           GoodsEvent::kBanAutoTakeDown)
                 .data,
            GoodsStatus::kTakenDown);

  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kReserved,
                                             GoodsEvent::kBanAutoTakeDown)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kDraft,
                                             GoodsEvent::kBanAutoTakeDown)
                   .ok);
}

// Case 7: kMarkViolation allowed on active/review/takedown states, blocked on DRAFT/VIOLATION.
TEST(GoodsStateMachineUnitTest, MarkViolationDecisionBranches) {
  for (GoodsStatus s :
       {GoodsStatus::kPublished, GoodsStatus::kReserved,
        GoodsStatus::kPendingReview, GoodsStatus::kTakenDown}) {
    auto r = GoodsStateMachine::Transition(s, GoodsEvent::kMarkViolation);
    ASSERT_TRUE(r.ok);
    EXPECT_EQ(*r.data, GoodsStatus::kViolation);
  }
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kDraft,
                                             GoodsEvent::kMarkViolation)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kViolation,
                                             GoodsEvent::kMarkViolation)
                   .ok);
}

// Case 8: kAppealRestore restores VIOLATION to TAKEN_DOWN (never directly PUBLISHED, REQ-016).
TEST(GoodsStateMachineUnitTest, AppealRestoreTransitionsToTakenDownOnly) {
  auto ok = GoodsStateMachine::Transition(GoodsStatus::kViolation,
                                          GoodsEvent::kAppealRestore);
  ASSERT_TRUE(ok.ok);
  EXPECT_EQ(*ok.data, GoodsStatus::kTakenDown);

  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kTakenDown,
                                             GoodsEvent::kAppealRestore)
                   .ok);
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kAppealRestore)
                   .ok);
}

// Case 9: kAdminRevokeRestore checks restore_target presence and valid current states (REQ-031).
TEST(GoodsStateMachineUnitTest, AdminRevokeRestoreWithAndWithoutTarget) {
  // Missing restore_target -> must fail even from VIOLATION.
  auto missing_target = GoodsStateMachine::Transition(
      GoodsStatus::kViolation, GoodsEvent::kAdminRevokeRestore, std::nullopt);
  EXPECT_FALSE(missing_target.ok);

  // Valid restore_target from VIOLATION and TAKEN_DOWN.
  auto from_vio = GoodsStateMachine::Transition(GoodsStatus::kViolation,
                                                GoodsEvent::kAdminRevokeRestore,
                                                GoodsStatus::kPublished);
  ASSERT_TRUE(from_vio.ok);
  EXPECT_EQ(*from_vio.data, GoodsStatus::kPublished);

  auto from_td = GoodsStateMachine::Transition(GoodsStatus::kTakenDown,
                                               GoodsEvent::kAdminRevokeRestore,
                                               GoodsStatus::kPublished);
  ASSERT_TRUE(from_td.ok);
  EXPECT_EQ(*from_td.data, GoodsStatus::kPublished);

  // Invalid current state (e.g. DRAFT or PUBLISHED).
  EXPECT_FALSE(GoodsStateMachine::Transition(GoodsStatus::kPublished,
                                             GoodsEvent::kAdminRevokeRestore,
                                             GoodsStatus::kDraft)
                   .ok);
}

// Case 10: Unknown cast enum event hits fallback safety branch.
TEST(GoodsStateMachineUnitTest, InvalidOutOfRangeEventRejectedSafely) {
  const auto invalid_ev = static_cast<GoodsEvent>(999);
  auto res = GoodsStateMachine::Transition(GoodsStatus::kDraft, invalid_ev);
  EXPECT_FALSE(res.ok);
}

// Case 11: SHA-256 NIST standard vectors & padding block boundaries (0, 55, 56, 64 bytes).
TEST(SecurityModuleUnitTest, Sha256PaddingBoundariesAndVectors) {
  // Empty string NIST vector
  EXPECT_EQ(Sha256Hex(""),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  // "abc" NIST vector
  EXPECT_EQ(Sha256Hex("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  // 55 bytes (fits in 1 block with 0x80 + 8-byte length) vs 56 bytes (spills to 2 blocks)
  EXPECT_EQ(Sha256Hex(std::string(55, 'a')).size(), 64u);
  EXPECT_EQ(Sha256Hex(std::string(56, 'a')).size(), 64u);
  EXPECT_EQ(Sha256Hex(std::string(64, 'a')).size(), 64u);
  EXPECT_NE(Sha256Hex(std::string(55, 'a')), Sha256Hex(std::string(56, 'a')));
}

// Case 12: Salted password hash & malformed stored hash rejection boundaries.
TEST(SecurityModuleUnitTest, PasswordHashingAndVerificationBoundaries) {
  const std::string hash = HashPassword("Campus#2026");
  EXPECT_TRUE(VerifyPassword("Campus#2026", hash));
  EXPECT_FALSE(VerifyPassword("Wrong#2026", hash));

  // Malformed stored hashes: bad prefix, missing second '$', truncated digest
  EXPECT_FALSE(VerifyPassword("Campus#2026", "plain_text_hash"));
  EXPECT_FALSE(VerifyPassword("Campus#2026", "$sh256$nosaltseparator"));
  EXPECT_FALSE(VerifyPassword("Campus#2026", "$sh256$abcd$short"));
}

// Case 13: Mainland mobile phone validation & privacy masking boundaries.
TEST(SecurityModuleUnitTest, PhoneValidationAndMaskingBoundaries) {
  EXPECT_TRUE(IsValidPhone("13800138000"));
  EXPECT_FALSE(IsValidPhone(""));              // empty
  EXPECT_FALSE(IsValidPhone("1380013800"));    // 10 digits
  EXPECT_FALSE(IsValidPhone("138001380001"));  // 12 digits
  EXPECT_FALSE(IsValidPhone("23800138000"));   // does not start with '1'
  EXPECT_FALSE(IsValidPhone("1380013800a"));   // non-digit character

  EXPECT_EQ(MaskPhone("13800138000"), "138****8000");
  EXPECT_EQ(MaskPhone("12345"), "***");
}

// Case 14: String join/split & whitespace keyword tokenization boundaries.
TEST(SecurityModuleUnitTest, StringJoinSplitAndKeywordTokenization) {
  EXPECT_EQ(JoinStrings({}, '|'), "");
  EXPECT_EQ(JoinStrings({"a.png", "b.png"}, '|'), "a.png|b.png");
  EXPECT_TRUE(SplitStrings("", '|').empty());
  const auto parts = SplitStrings("a.png||b.png", '|');
  ASSERT_EQ(parts.size(), 2u);
  EXPECT_EQ(parts[0], "a.png");
  EXPECT_EQ(parts[1], "b.png");

  const auto kw = SplitKeywords("  键盘   显示器\t耳机 ");
  ASSERT_EQ(kw.size(), 3u);
  EXPECT_EQ(kw[1], "显示器");
}

// Case 15 (Regression for CWE-415 Double Free): ABORT control packet must not double-free.
TEST(DefectRepairRegressionTest, BatchPacketAbortFrameNoDoubleFree) {
  const auto pkt = ParseBatchCommandPacket("ABORT:SESSION_TIMEOUT");
  EXPECT_FALSE(pkt.valid);
  EXPECT_TRUE(pkt.tag.empty());
}

// Case 16 (Regression for CWE-121 Stack Buffer Overflow): Oversized tag >= 24 bytes rejected.
TEST(DefectRepairRegressionTest, BatchPacketOversizedTagRejectedSafely) {
  const auto valid_pkt = ParseBatchCommandPacket("CMD|SEARCH|laptop");
  ASSERT_TRUE(valid_pkt.valid);
  EXPECT_EQ(valid_pkt.tag, "SEARCH");
  EXPECT_EQ(valid_pkt.payload, "laptop");

  const std::string long_tag(35, 'A');
  const auto overflow_pkt = ParseBatchCommandPacket("CMD|" + long_tag + "|101");
  EXPECT_FALSE(overflow_pkt.valid);
}

// Case 17 (Regression for CWE-476 NULL Pointer Dereference): Guest nullptr viewer returns safely.
TEST(DefectRepairRegressionTest, FormatSellerContactCardHandlesNullViewer) {
  auto clock = std::make_unique<FakeClock>(1765000000);
  AppContext ctx(":memory:", "reg_backups", std::move(clock));
  ASSERT_TRUE(ctx.Initialize());
  EXPECT_EQ(ctx.reservation_service()->FormatSellerContactCard(nullptr, 1),
            "游客隐藏卖家电话");
}

// Case 18 (Regression for CWE-401 Memory Leak): ExportLogsCsv invalid path returns clean failure.
TEST(DefectRepairRegressionTest, ExportLogsCsvInvalidPathNoLeak) {
  auto clock = std::make_unique<FakeClock>(1765000000);
  AppContext ctx(":memory:", "reg_backups", std::move(clock));
  ASSERT_TRUE(ctx.Initialize());
  User admin;
  admin.id = 1;
  admin.role = UserRole::kAdmin;
  admin.status = AccountStatus::kActive;
  auto res = ctx.log_service()->ExportLogsCsv(
      admin, "/nonexistent_dir_lab4/impossible/report.csv");
  EXPECT_FALSE(res.ok);
}

// Case 19 (Regression for CWE-20 Floating-Point NaN/Inf Bypass): NaN & Inf prices rejected.
TEST(DefectRepairRegressionTest, CreateGoodsRejectsNaNAndInfinitePrices) {
  auto clock = std::make_unique<FakeClock>(1765000000);
  AppContext ctx(":memory:", "reg_backups", std::move(clock));
  ASSERT_TRUE(ctx.Initialize());

  User admin;
  admin.phone = "13800000000";
  admin.nickname = "Admin";
  admin.password_hash = HashPassword("admin123");
  admin.role = UserRole::kAdmin;
  admin.status = AccountStatus::kActive;
  admin.id = *ctx.user_repo()->Insert(admin).data;

  const User seller =
      *ctx.auth_service()->Register("13812345678", "SellerA", "pass123").data;
  const auto root = ctx.category_service()->CreateCategory(admin, "电子", 0);
  const auto leaf =
      ctx.category_service()->CreateCategory(admin, "手机", root.data->id);

  const double nan_val = std::numeric_limits<double>::quiet_NaN();
  const double inf_val = std::numeric_limits<double>::infinity();
  EXPECT_FALSE(ctx.goods_service()
                   ->CreateGoods(seller, leaf.data->id, "测试手机", "描述",
                                 nan_val, "九成新", "仙林", {}, false)
                   .ok);
  EXPECT_FALSE(ctx.goods_service()
                   ->CreateGoods(seller, leaf.data->id, "测试手机", "描述",
                                 inf_val, "九成新", "仙林", {}, false)
                   .ok);
}

// Case 20 (Regression for CWE-190 Pagination Offset Overflow): Huge page index executes safely.
TEST(DefectRepairRegressionTest, SearchPaginationLargePageNoSignedOverflow) {
  auto clock = std::make_unique<FakeClock>(1765000000);
  AppContext ctx(":memory:", "reg_backups", std::move(clock));
  ASSERT_TRUE(ctx.Initialize());

  GoodsQuery q;
  q.page = 1073741825;  // Bitwuzla counterexample from ESBMC CWE-190 verification
  q.page_size = 65;
  const auto res = ctx.search_service()->Search(q);
  EXPECT_TRUE(res.items.empty());
}

}  // namespace
}  // namespace secondhand
