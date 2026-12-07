// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_GOODS_SERVICE_H_
#define SECONDHAND_SERVICE_GOODS_SERVICE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "secondhand/common/clock.h"
#include "secondhand/domain/entities.h"
#include "secondhand/repository/database.h"
#include "secondhand/repository/repositories.h"
#include "secondhand/service/auth_service.h"
#include "secondhand/service/category_service.h"
#include "secondhand/service/platform_service.h"

namespace secondhand {

// Module 2: Goods Lifecycle, Modification & Copy-to-Resell (REQ-007, REQ-008, REQ-022, REQ-030).
class GoodsService {
 public:
  GoodsService(Database* db,
               GoodsRepository* goods_repo,
               CategoryService* category_service,
               PermissionService* permission_service,
               LogService* log_service,
               Clock* clock);

  // Creates a draft or directly submits for review (rate-limited: max 10 posts / 10 min).
  ServiceResult<Goods> CreateGoods(const User& seller,
                                   int64_t category_id,
                                   const std::string& title,
                                   const std::string& description,
                                   double price,
                                   const std::string& condition,
                                   const std::string& location,
                                   const std::vector<std::string>& images,
                                   bool submit_immediately,
                                   const std::string& source_ip = "127.0.0.1");

  ServiceResult<Goods> SubmitForReview(const User& seller,
                                       int64_t goods_id,
                                       const std::string& source_ip = "127.0.0.1");

  // REQ-030: Modifies goods content/price; records before/after price in OperationLog.
  // Blocked when status is RESERVED, COMPLETED, or VIOLATION.
  ServiceResult<Goods> ModifyGoods(const User& seller,
                                   int64_t goods_id,
                                   int64_t category_id,
                                   const std::string& title,
                                   const std::string& description,
                                   double new_price,
                                   const std::string& condition,
                                   const std::string& location,
                                   const std::vector<std::string>& images,
                                   const std::string& source_ip = "127.0.0.1");

  ServiceResult<Goods> TakeDown(const User& actor,
                                int64_t goods_id,
                                const std::string& reason,
                                const std::string& source_ip = "127.0.0.1");

  // REQ-007: Completed goods cannot revert; reselling copies into a new draft.
  ServiceResult<Goods> CopyAsNew(const User& seller,
                                 int64_t goods_id,
                                 const std::string& source_ip = "127.0.0.1");

  std::optional<Goods> FindById(int64_t goods_id) const;
  std::vector<Goods> ListBySeller(int64_t seller_id) const;
  std::vector<Goods> ListByStatus(GoodsStatus status) const;

 private:
  Database* db_;
  GoodsRepository* goods_repo_;
  CategoryService* category_service_;
  PermissionService* permission_service_;
  LogService* log_service_;
  Clock* clock_;
};

// Module 4: Read-only Multi-condition Search Service (REQ-017).
class SearchService {
 public:
  explicit SearchService(GoodsRepository* goods_repo);

  SearchPage Search(const GoodsQuery& query) const;

 private:
  GoodsRepository* goods_repo_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_GOODS_SERVICE_H_
