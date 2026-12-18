// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_COMMON_SECURITY_H_
#define SECONDHAND_COMMON_SECURITY_H_

#include <string>
#include <vector>

namespace secondhand {

// Computes a deterministic SHA-256 hex digest (pure C++17, zero external deps).
std::string Sha256Hex(const std::string& input);

// Generates a random hex salt of the specified byte length.
std::string GenerateSaltHex(int num_bytes = 16);

// Hashes a plaintext password with a random salt and stretched SHA-256 rounds
// (REQ-025: never store plaintext passwords).
std::string HashPassword(const std::string& plaintext);

// Verifies a plaintext password against a stored "$sh256$<salt>$<hash>" value.
bool VerifyPassword(const std::string& plaintext, const std::string& stored_hash);

// Validates a mainland China 11-digit mobile number or simple test phone format.
bool IsValidPhone(const std::string& phone);

// Masks a phone number for deregistered users or privacy display (REQ-021).
std::string MaskPhone(const std::string& phone);

// Generates a unique request/SMS identifier string.
std::string GenerateRequestId(const std::string& prefix);

// Joins and splits image lists persisted as pipe-separated strings.
std::string JoinStrings(const std::vector<std::string>& items, char delimiter = '|');
std::vector<std::string> SplitStrings(const std::string& text, char delimiter = '|');

// Splits search keywords by whitespace.
std::vector<std::string> SplitKeywords(const std::string& raw_keywords);

// Parsed command frame for CLI / batch import requests ("CMD|<tag>|<payload>").
struct BatchCommandPacket {
  bool valid = false;
  std::string tag;
  std::string payload;
};

// Parses a raw batch command frame into structured tag and payload fields.
BatchCommandPacket ParseBatchCommandPacket(const std::string& raw_packet);

}  // namespace secondhand

#endif  // SECONDHAND_COMMON_SECURITY_H_
