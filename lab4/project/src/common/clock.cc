// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/common/clock.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <string>

namespace secondhand {

int64_t SystemClock::NowEpochSeconds() const {
  const auto now = std::chrono::system_clock::now();
  return std::chrono::duration_cast<std::chrono::seconds>(
             now.time_since_epoch())
      .count();
}

FakeClock::FakeClock(int64_t initial_epoch) : current_epoch_(initial_epoch) {}

int64_t FakeClock::NowEpochSeconds() const {
  return current_epoch_;
}

void FakeClock::AdvanceSeconds(int64_t delta_seconds) {
  current_epoch_ += delta_seconds;
}

void FakeClock::SetEpochSeconds(int64_t epoch_seconds) {
  current_epoch_ = epoch_seconds;
}

std::string FormatTimestamp(int64_t epoch_seconds) {
  if (epoch_seconds <= 0) {
    return "-";
  }
  const std::time_t raw_time = static_cast<std::time_t>(epoch_seconds);
  std::tm local_tm{};
#if defined(_WIN32)
  if (localtime_s(&local_tm, &raw_time) != 0) {
    return "-";
  }
#else
  if (localtime_r(&raw_time, &local_tm) == nullptr) {
    return "-";
  }
#endif
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d",
                local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday,
                local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
  return std::string(buffer);
}

}  // namespace secondhand
