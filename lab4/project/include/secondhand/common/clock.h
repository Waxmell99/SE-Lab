// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_COMMON_CLOCK_H_
#define SECONDHAND_COMMON_CLOCK_H_

#include <cstdint>
#include <string>

namespace secondhand {

// Clock abstraction so timeout, lock, appeal, and revoke windows can be tested
// deterministically without wall-clock sleeps.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual int64_t NowEpochSeconds() const = 0;
};

class SystemClock final : public Clock {
 public:
  int64_t NowEpochSeconds() const override;
};

class FakeClock final : public Clock {
 public:
  explicit FakeClock(int64_t initial_epoch);
  int64_t NowEpochSeconds() const override;
  void AdvanceSeconds(int64_t delta_seconds);
  void SetEpochSeconds(int64_t epoch_seconds);

 private:
  int64_t current_epoch_;
};

std::string FormatTimestamp(int64_t epoch_seconds);

}  // namespace secondhand

#endif  // SECONDHAND_COMMON_CLOCK_H_
