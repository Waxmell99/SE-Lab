// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_REPOSITORY_DATABASE_H_
#define SECONDHAND_REPOSITORY_DATABASE_H_

#include <sqlite3.h>

#include <cstdint>
#include <string>

namespace secondhand {

// Thin RAII wrapper over SQLite3 supporting ACID transactions and parameterized SQL.
class Database {
 public:
  Database();
  ~Database();

  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  bool Open(const std::string& path, std::string* error_out = nullptr);
  void Close();
  bool IsOpen() const;
  const std::string& Path() const;

  bool Execute(const std::string& sql, std::string* error_out = nullptr);
  bool InitializeSchema(std::string* error_out = nullptr);

  sqlite3* Handle() const;
  int64_t LastInsertRowId() const;
  int Changes() const;

  bool BeginTransaction(std::string* error_out = nullptr);
  bool CommitTransaction(std::string* error_out = nullptr);
  void RollbackTransaction();

 private:
  sqlite3* db_;
  std::string path_;
};

// Scoped transaction guard: automatically rolls back unless Commit() is called.
class ScopedTransaction {
 public:
  explicit ScopedTransaction(Database* db);
  ~ScopedTransaction();

  ScopedTransaction(const ScopedTransaction&) = delete;
  ScopedTransaction& operator=(const ScopedTransaction&) = delete;

  bool Begin(std::string* error_out = nullptr);
  bool Commit(std::string* error_out = nullptr);

 private:
  Database* db_;
  bool active_;
};

// RAII prepared statement helper.
class Statement {
 public:
  Statement(sqlite3* db, const std::string& sql);
  ~Statement();

  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  bool Valid() const;
  std::string LastError() const;

  void BindInt(int index, int value);
  void BindInt64(int index, int64_t value);
  void BindDouble(int index, double value);
  void BindText(int index, const std::string& value);
  void BindNull(int index);

  int Step();
  int ColumnInt(int col) const;
  int64_t ColumnInt64(int col) const;
  double ColumnDouble(int col) const;
  std::string ColumnText(int col) const;
  bool ColumnIsNull(int col) const;

 private:
  sqlite3* db_;
  sqlite3_stmt* stmt_;
};

}  // namespace secondhand

#endif  // SECONDHAND_REPOSITORY_DATABASE_H_
