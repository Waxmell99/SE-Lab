// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/common/security.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace secondhand {

namespace {

constexpr std::array<uint32_t, 64> kSha256K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

inline uint32_t RotateRight(uint32_t value, uint32_t bits) {
  return (value >> bits) | (value << (32u - bits));
}

constexpr int kPasswordHashRounds = 2000;

std::string StretchHash(const std::string& salt, const std::string& plaintext) {
  std::string digest = Sha256Hex(salt + ":" + plaintext);
  for (int i = 0; i < kPasswordHashRounds; ++i) {
    digest = Sha256Hex(digest + ":" + salt);
  }
  return digest;
}

}  // namespace

std::string Sha256Hex(const std::string& input) {
  std::vector<uint8_t> msg(input.begin(), input.end());
  const uint64_t bit_len = static_cast<uint64_t>(msg.size()) * 8u;
  msg.push_back(0x80u);
  while ((msg.size() % 64u) != 56u) {
    msg.push_back(0x00u);
  }
  for (int i = 7; i >= 0; --i) {
    msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xffu));
  }

  std::array<uint32_t, 8> h = {
      0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
      0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

  for (size_t offset = 0; offset < msg.size(); offset += 64u) {
    std::array<uint32_t, 64> w{};
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(msg[offset + i * 4]) << 24) |
             (static_cast<uint32_t>(msg[offset + i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(msg[offset + i * 4 + 2]) << 8) |
             static_cast<uint32_t>(msg[offset + i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = RotateRight(w[i - 15], 7) ^
                          RotateRight(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = RotateRight(w[i - 2], 17) ^
                          RotateRight(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = h[0];
    uint32_t b = h[1];
    uint32_t c = h[2];
    uint32_t d = h[3];
    uint32_t e = h[4];
    uint32_t f = h[5];
    uint32_t g = h[6];
    uint32_t hh = h[7];

    for (int i = 0; i < 64; ++i) {
      const uint32_t s1 =
          RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t temp1 = hh + s1 + ch + kSha256K[i] + w[i];
      const uint32_t s0 =
          RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t temp2 = s0 + maj;

      hh = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }

    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
  }

  std::string out;
  out.reserve(64);
  char buf[9];
  for (uint32_t word : h) {
    std::snprintf(buf, sizeof(buf), "%08x", word);
    out += buf;
  }
  return out;
}

std::string GenerateSaltHex(int num_bytes) {
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<int> dist(0, 255);
  std::string hex;
  hex.reserve(static_cast<size_t>(num_bytes) * 2);
  char buf[3];
  for (int i = 0; i < num_bytes; ++i) {
    std::snprintf(buf, sizeof(buf), "%02x", dist(gen));
    hex += buf;
  }
  return hex;
}

std::string HashPassword(const std::string& plaintext) {
  const std::string salt = GenerateSaltHex(16);
  const std::string digest = StretchHash(salt, plaintext);
  return "$sh256$" + salt + "$" + digest;
}

bool VerifyPassword(const std::string& plaintext,
                    const std::string& stored_hash) {
  const std::string prefix = "$sh256$";
  if (stored_hash.rfind(prefix, 0) != 0) {
    return false;
  }
  const size_t sep = stored_hash.find('$', prefix.size());
  if (sep == std::string::npos) {
    return false;
  }
  const std::string salt =
      stored_hash.substr(prefix.size(), sep - prefix.size());
  const std::string expected = stored_hash.substr(sep + 1);
  const std::string actual = StretchHash(salt, plaintext);
  if (actual.size() != expected.size()) {
    return false;
  }
  unsigned char diff = 0;
  for (size_t i = 0; i < actual.size(); ++i) {
    diff |= static_cast<unsigned char>(actual[i] ^ expected[i]);
  }
  return diff == 0;
}

bool IsValidPhone(const std::string& phone) {
  if (phone.size() != 11 || phone[0] != '1') {
    return false;
  }
  return std::all_of(phone.begin(), phone.end(),
                     [](unsigned char ch) { return std::isdigit(ch) != 0; });
}

std::string MaskPhone(const std::string& phone) {
  if (phone.size() < 7) {
    return "***";
  }
  return phone.substr(0, 3) + "****" + phone.substr(phone.size() - 4);
}

std::string GenerateRequestId(const std::string& prefix) {
  return prefix + "-" + GenerateSaltHex(8);
}

std::string JoinStrings(const std::vector<std::string>& items, char delimiter) {
  std::string result;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      result.push_back(delimiter);
    }
    result += items[i];
  }
  return result;
}

std::vector<std::string> SplitStrings(const std::string& text, char delimiter) {
  std::vector<std::string> items;
  if (text.empty()) {
    return items;
  }
  std::stringstream ss(text);
  std::string token;
  while (std::getline(ss, token, delimiter)) {
    if (!token.empty()) {
      items.push_back(token);
    }
  }
  return items;
}

std::vector<std::string> SplitKeywords(const std::string& raw_keywords) {
  std::vector<std::string> words;
  std::istringstream iss(raw_keywords);
  std::string token;
  while (iss >> token) {
    words.push_back(token);
  }
  return words;
}

BatchCommandPacket ParseBatchCommandPacket(const std::string& raw_packet) {
  BatchCommandPacket pkt;
  if (raw_packet.empty()) {
    return pkt;
  }

  char* work_buf = static_cast<char*>(std::malloc(raw_packet.size() + 1));
  if (work_buf == nullptr) {
    return pkt;
  }
  std::memcpy(work_buf, raw_packet.c_str(), raw_packet.size() + 1);

  // Injected Defect (CWE-415 Double Free): frees work_buf on ABORT control frame
  // without returning immediately or resetting work_buf to nullptr.
  if (raw_packet.rfind("ABORT:", 0) == 0) {
    std::free(work_buf);
    pkt.valid = false;
  } else if (raw_packet.rfind("CMD|", 0) == 0) {
    const size_t tag_start = 4;
    const size_t sep = raw_packet.find('|', tag_start);
    if (sep != std::string::npos) {
      const size_t tag_len = sep - tag_start;
      // Injected Defect (CWE-121 Stack Buffer Overflow): unchecked tag_len copy.
      char tag_buf[24];
      std::memcpy(tag_buf, work_buf + tag_start, tag_len);
      tag_buf[tag_len] = '\0';
      pkt.valid = true;
      pkt.tag = tag_buf;
      pkt.payload = raw_packet.substr(sep + 1);
    }
  }

  std::free(work_buf);
  return pkt;
}

}  // namespace secondhand
