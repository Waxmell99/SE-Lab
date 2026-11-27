// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_SERVICE_CATEGORY_SERVICE_H_
#define SECONDHAND_SERVICE_CATEGORY_SERVICE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "secondhand/domain/entities.h"
#include "secondhand/repository/repositories.h"
#include "secondhand/service/auth_service.h"
#include "secondhand/service/platform_service.h"

namespace secondhand {

// Module 3: Two-level Category Management (REQ-018).
class CategoryService {
 public:
  CategoryService(CategoryRepository* category_repo,
                  PermissionService* permission_service,
                  LogService* log_service);

  ServiceResult<Category> CreateCategory(const User& actor,
                                         const std::string& name,
                                         int64_t parent_id);

  ServiceResult<void> UpdateCategory(const User& actor,
                                     int64_t category_id,
                                     const std::string& name,
                                     bool enabled);

  // REQ-018: Refuses deletion when category still has goods or child categories.
  ServiceResult<void> DeleteCategory(const User& actor, int64_t category_id);

  std::vector<Category> ListAll() const;
  std::vector<Category> ListEnabledLeafCategories() const;
  ServiceResult<Category> ValidateBindableLeafCategory(int64_t category_id) const;

 private:
  CategoryRepository* category_repo_;
  PermissionService* permission_service_;
  LogService* log_service_;
};

}  // namespace secondhand

#endif  // SECONDHAND_SERVICE_CATEGORY_SERVICE_H_
