// Copyright 2026 SE-Lab Second-Hand Trading System
// Lab 4 Section 2.2.3: AFL++ Fuzzing Harness for secondhand_core.
// Usage: ./secondhand_fuzz [input_file]   (reads stdin if input_file omitted)

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "secondhand/common/clock.h"
#include "secondhand/common/security.h"
#include "secondhand/domain/enums.h"
#include "secondhand/domain/goods_state_machine.h"
#include "secondhand/service/app_context.h"

namespace {

std::string ReadInputBytes(int argc, char** argv) {
  if (argc >= 2) {
    std::ifstream ifs(argv[1], std::ios::binary);
    if (!ifs.is_open()) {
      return "";
    }
    return std::string((std::istreambuf_iterator<char>(ifs)),
                       std::istreambuf_iterator<char>());
  }
  return std::string((std::istreambuf_iterator<char>(std::cin)),
                     std::istreambuf_iterator<char>());
}

}  // namespace

int main(int argc, char** argv) {
  const std::string data = ReadInputBytes(argc, argv);
  if (data.empty()) {
    return 0;
  }

  // 1. Exercise batch command packet parser & security validators
  const auto pkt = secondhand::ParseBatchCommandPacket(data);
  (void)secondhand::IsValidPhone(pkt.payload);
  (void)secondhand::MaskPhone(pkt.tag);
  (void)secondhand::SplitKeywords(data);

  // 2. Exercise state machine transitions driven by byte values
  if (data.size() >= 2) {
    const auto st = static_cast<secondhand::GoodsStatus>(
        static_cast<uint8_t>(data[0]) % 7);
    const auto ev = static_cast<secondhand::GoodsEvent>(
        static_cast<uint8_t>(data[1]) % 11);
    (void)secondhand::GoodsStateMachine::Transition(st, ev);
  }

  // 3. Exercise contact card formatting & search query execution on lightweight DB
  if (pkt.valid && pkt.tag == "GUEST_CARD") {
    auto clock = std::make_unique<secondhand::FakeClock>(1765000000);
    secondhand::AppContext ctx(":memory:", "fuzz_backups", std::move(clock));
    if (ctx.Initialize()) {
      const secondhand::User* guest_viewer = nullptr;
      (void)ctx.reservation_service()->FormatSellerContactCard(guest_viewer, 1);
    }
  } else if (pkt.valid && pkt.tag == "SEARCH") {
    auto clock = std::make_unique<secondhand::FakeClock>(1765000000);
    secondhand::AppContext ctx(":memory:", "fuzz_backups", std::move(clock));
    if (ctx.Initialize()) {
      secondhand::GoodsQuery q;
      q.keywords = pkt.payload;
      q.page = static_cast<int>(data.size()) * 10000000;
      q.page_size = 50;
      (void)ctx.search_service()->Search(q);
    }
  }

  return 0;
}
