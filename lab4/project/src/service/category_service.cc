// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/category_service.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace secondhand {

CategoryService::CategoryService(CategoryRepository* category_repo,
                                 PermissionService* permission_service,
                                 LogService* log_service)
    : category_repo_(category_repo),
      permission_service_(permission_service),
      log_service_(log_service) {}

ServiceResult<Category> CategoryService::CreateCategory(
    const User& actor,
    const std::string& name,
    int64_t parent_id) {
  auto perm = permission_service_->RequireAdmin(actor, "创建分类", "CATEGORY", 0);
  if (!perm.ok) {
    return ServiceResult<Category>::Failure(perm.message);
  }
  if (name.empty()) {
    return ServiceResult<Category>::Failure("分类名称不能为空");
  }

  Category cat;
  cat.name = name;
  cat.parent_id = parent_id;
  cat.enabled = true;

  if (parent_id == 0) {
    cat.level = 1;
  } else {
    auto parent = category_repo_->FindById(parent_id);
    if (!parent.has_value()) {
      return ServiceResult<Category>::Failure("父级分类不存在");
    }
    if (parent->level != 1) {
      return ServiceResult<Category>::Failure("仅支持两级分类，不能在二级分类下继续新建");
    }
    cat.level = 2;
  }

  auto inserted = category_repo_->Insert(cat);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Category>::Failure("新建分类失败（可能存在重名）：" +
                                            inserted.message);
  }
  cat.id = *inserted.data;
  log_service_->RecordOperation(actor.id, ToDisplayString(actor.role),
                                "CATEGORY", cat.id, "新增分类", "", cat.name,
                                "级别=" + std::to_string(cat.level));
  return ServiceResult<Category>::Success(cat, "分类创建成功");
}

ServiceResult<void> CategoryService::UpdateCategory(const User& actor,
                                                    int64_t category_id,
                                                    const std::string& name,
                                                    bool enabled) {
  auto perm =
      permission_service_->RequireAdmin(actor, "修改分类", "CATEGORY", category_id);
  if (!perm.ok) return perm;

  auto existing = category_repo_->FindById(category_id);
  if (!existing.has_value()) {
    return ServiceResult<void>::Failure("分类不存在");
  }
  if (name.empty()) {
    return ServiceResult<void>::Failure("分类名称不能为空");
  }
  if (!category_repo_->Update(category_id, name, enabled)) {
    return ServiceResult<void>::Failure("更新分类失败");
  }
  log_service_->RecordOperation(
      actor.id, ToDisplayString(actor.role), "CATEGORY", category_id,
      enabled ? "更新/启用分类" : "停用分类",
      existing->name + (existing->enabled ? "(启用)" : "(停用)"),
      name + (enabled ? "(启用)" : "(停用)"), "管理员维护分类");
  return ServiceResult<void>::Success(enabled ? "分类已更新" : "分类已停用");
}

ServiceResult<void> CategoryService::DeleteCategory(const User& actor,
                                                    int64_t category_id) {
  auto perm =
      permission_service_->RequireAdmin(actor, "删除分类", "CATEGORY", category_id);
  if (!perm.ok) return perm;

  auto existing = category_repo_->FindById(category_id);
  if (!existing.has_value()) {
    return ServiceResult<void>::Failure("分类不存在");
  }
  if (category_repo_->CountChildren(category_id) > 0) {
    return ServiceResult<void>::Failure("该一级分类下仍有二级分类，不能删除，请先停用或清理");
  }
  if (!existing->CanDelete()) {
    return ServiceResult<void>::Failure(
        "该分类下仍有 " + std::to_string(existing->goods_count) +
        " 件商品，不能删除，只能停用（REQ-018）");
  }
  if (!category_repo_->DeleteById(category_id)) {
    return ServiceResult<void>::Failure("删除分类失败");
  }
  log_service_->RecordOperation(actor.id, ToDisplayString(actor.role),
                                "CATEGORY", category_id, "删除空分类",
                                existing->name, "DELETED", "空分类删除");
  return ServiceResult<void>::Success("空分类已删除");
}

std::vector<Category> CategoryService::ListAll() const {
  return category_repo_->FindAll();
}

std::vector<Category> CategoryService::ListEnabledLeafCategories() const {
  const auto all = category_repo_->FindAll();
  std::vector<Category> leaves;
  std::copy_if(all.begin(), all.end(), std::back_inserter(leaves),
               [](const Category& c) { return c.level == 2 && c.enabled; });
  return leaves;
}

ServiceResult<Category> CategoryService::ValidateBindableLeafCategory(
    int64_t category_id) const {
  auto cat = category_repo_->FindById(category_id);
  if (!cat.has_value()) {
    return ServiceResult<Category>::Failure("所选分类不存在");
  }
  if (cat->level != 2) {
    return ServiceResult<Category>::Failure("商品必须且只能绑定一个二级分类（REQ-018）");
  }
  if (!cat->enabled) {
    return ServiceResult<Category>::Failure("该分类已停用，不可用于新商品");
  }
  return ServiceResult<Category>::Success(*cat);
}

}  // namespace secondhand
