// Copyright 2026 SE-Lab Second-Hand Trading System
// Lab 4 Section 2.2.2: Bottom-Up Integration Test Suite (GoogleTest).
// Integrates Database -> Repositories -> Core Domain Services -> Governance/Backup/Stats.

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>

#include "secondhand/common/clock.h"
#include "secondhand/common/security.h"
#include "secondhand/service/app_context.h"

namespace secondhand {
namespace {

class BottomUpIntegrationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto clock = std::make_unique<FakeClock>(1765000000);
    clock_ = clock.get();
    ctx_ = std::make_unique<AppContext>(":memory:", "itest_backups",
                                        std::move(clock));
    std::string err;
    ASSERT_TRUE(ctx_->Initialize(&err)) << err;

    User a;
    a.phone = "13800000000";
    a.nickname = "SysAdmin";
    a.password_hash = HashPassword("admin123");
    a.role = UserRole::kAdmin;
    a.status = AccountStatus::kActive;
    a.registered_at = clock_->NowEpochSeconds();
    admin_ = a;
    auto admin_ins = ctx_->user_repo()->Insert(a);
    ASSERT_TRUE(admin_ins.ok);
    admin_.id = *admin_ins.data;

    seller_ =
        *ctx_->auth_service()->Register("13811112222", "SellerLin", "pass123").data;
    buyer1_ =
        *ctx_->auth_service()->Register("13833334444", "BuyerChen", "pass123").data;
    buyer2_ =
        *ctx_->auth_service()->Register("13855556666", "BuyerWang", "pass123").data;

    auto root_cat = ctx_->category_service()->CreateCategory(admin_, "图书教材", 0);
    ASSERT_TRUE(root_cat.ok);
    auto leaf_cat = ctx_->category_service()->CreateCategory(
        admin_, "计算机专业课", root_cat.data->id);
    ASSERT_TRUE(leaf_cat.ok);
    leaf_cat_id_ = leaf_cat.data->id;
  }

  FakeClock* clock_ = nullptr;
  std::unique_ptr<AppContext> ctx_;
  User admin_;
  User seller_;
  User buyer1_;
  User buyer2_;
  int64_t leaf_cat_id_ = 0;
};

// Stage 1 + 2 + 3 + 4 Bottom-Up Full-Chain Integration Verification
TEST_F(BottomUpIntegrationTest, EndToEndTradingConcurrencyAndGovernancePipeline) {
  // Stage 1: Goods publish -> review reject -> modify -> re-submit -> approve -> search
  auto draft = ctx_->goods_service()->CreateGoods(
      seller_, leaf_cat_id_, "软件工程导论", "含完整课堂笔记", 45.0, "九成新",
      "仙林校区", {"book1.jpg"}, true);
  ASSERT_TRUE(draft.ok);
  EXPECT_EQ(draft.data->status, GoodsStatus::kPendingReview);

  auto rejected = ctx_->audit_service()->ReviewGoods(
      admin_, draft.data->id, false, "请补充教材版次信息");
  ASSERT_TRUE(rejected.ok);
  EXPECT_EQ(rejected.data->status, GoodsStatus::kDraft);

  auto edited = ctx_->goods_service()->ModifyGoods(
      seller_, draft.data->id, leaf_cat_id_, "软件工程导论（第3版）",
      "第3版正版教材，含笔记", 40.0, "九成新", "仙林校区", {"book1.jpg"});
  ASSERT_TRUE(edited.ok);

  ASSERT_TRUE(ctx_->goods_service()->SubmitForReview(seller_, draft.data->id).ok);
  auto published = ctx_->audit_service()->ReviewGoods(
      admin_, draft.data->id, true, "信息完整，准予上架");
  ASSERT_TRUE(published.ok);
  EXPECT_EQ(published.data->status, GoodsStatus::kPublished);

  GoodsQuery query;
  query.keywords = "软件工程";
  query.status = GoodsStatus::kPublished;
  const auto search_page = ctx_->search_service()->Search(query);
  ASSERT_EQ(search_page.total_count, 1);
  EXPECT_EQ(search_page.items[0].id, published.data->id);

  // Stage 2: Optimistic-lock reservation, request_id idempotency & competing buyer block
  auto res1 = ctx_->reservation_service()->Reserve(
      buyer1_, published.data->id, "ITEST-REQ-01", published.data->version,
      "周三下午教学楼交接");
  ASSERT_TRUE(res1.ok);
  EXPECT_EQ(res1.data->status, ReservationStatus::kWaitSeller);

  auto idem = ctx_->reservation_service()->Reserve(
      buyer1_, published.data->id, "ITEST-REQ-01", published.data->version,
      "周三下午教学楼交接");
  ASSERT_TRUE(idem.ok);
  EXPECT_EQ(idem.data->id, res1.data->id);

  auto competing = ctx_->reservation_service()->Reserve(
      buyer2_, published.data->id, "ITEST-REQ-02", published.data->version,
      "我想买");
  EXPECT_FALSE(competing.ok);

  // Stage 3: Timeout 48h reminder via SchedulerService -> Delivery -> Receipt -> GMV Stats
  clock_->AdvanceSeconds(49 * 3600);
  auto sweep = ctx_->scheduler_service()->RunSweep(ctx_->reservation_service());
  ASSERT_TRUE(sweep.ok);
  EXPECT_GT(ctx_->notification_service()->CountUnread(seller_.id), 0);

  auto delivered = ctx_->reservation_service()->ConfirmDeliveredBySeller(
      seller_, res1.data->id, "周三16:00", "仙II教学楼大厅");
  ASSERT_TRUE(delivered.ok);
  EXPECT_EQ(delivered.data->status, ReservationStatus::kWaitBuyer);

  auto completed =
      ctx_->reservation_service()->ConfirmReceiptByBuyer(buyer1_, res1.data->id);
  ASSERT_TRUE(completed.ok);
  EXPECT_NEAR(completed.data->deal_price, 40.0, 1e-6);

  const auto summary = ctx_->statistics_service()->ComputeSummary();
  EXPECT_EQ(summary.completed_order_count, 1);
  EXPECT_NEAR(summary.total_gmv, 40.0, 1e-6);
  EXPECT_EQ(summary.goods_count_by_status.at(GoodsStatus::kCompleted), 1);

  // Stage 4: Governance report -> violation cascade on second item -> log privacy filter
  auto g2 = ctx_->goods_service()->CreateGoods(
      seller_, leaf_cat_id_, "实验器材代售", "测试违规联动", 120.0, "全新",
      "鼓楼校区", {}, true);
  auto p2 = ctx_->audit_service()->ReviewGoods(admin_, g2.data->id, true, "OK");
  auto r2 = ctx_->reservation_service()->Reserve(
      buyer2_, p2.data->id, "ITEST-VIO-01", p2.data->version, "");
  ASSERT_TRUE(r2.ok);

  auto rep = ctx_->audit_service()->SubmitReport(
      buyer1_, "GOODS", p2.data->id, 0, "疑似违禁器材", "请管理员核查");
  ASSERT_TRUE(rep.ok);
  auto handled = ctx_->audit_service()->HandleReport(
      admin_, rep.data->id, ReportStatus::kViolated, "确属禁售范围",
      "内部风控编号#901");
  ASSERT_TRUE(handled.ok);

  EXPECT_EQ(ctx_->goods_service()->FindById(p2.data->id)->status,
            GoodsStatus::kViolation);
  EXPECT_EQ(ctx_->reservation_service()->FindById(r2.data->id)->status,
            ReservationStatus::kTerminatedViolation);

  for (const auto& log : ctx_->log_service()->QueryVisibleLogs(buyer2_, 50)) {
    EXPECT_TRUE(log.internal_note.empty());
  }
}

}  // namespace
}  // namespace secondhand
