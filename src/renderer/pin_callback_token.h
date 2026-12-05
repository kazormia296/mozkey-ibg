// Copyright 2026 Mozkey contributors.
#ifndef MOZC_RENDERER_PIN_CALLBACK_TOKEN_H_
#define MOZC_RENDERER_PIN_CALLBACK_TOKEN_H_

#include <cstdint>
#include <string_view>

#include "protocol/candidate_window.pb.h"
#include "protocol/commands.pb.h"

namespace mozc::renderer {

inline constexpr wchar_t kPinCallbackMessageName[] =
    L"mozkeyibg.renderer.pin.message";

// A snapshot identity for renderer -> TSF callbacks. Legacy callbacks only
// transport (command type, candidate ID) via WPARAM/LPARAM. Pin callbacks must
// also disambiguate the reading and candidate value without placing user text
// in the Windows message. Use the lower 56 bits of a deterministic FNV-1a
// fingerprint over the renderer callback token, type, ID, reading and value.
// This checks token possession and a match with the visible snapshot. It is
// not a cryptographic MAC and has the same token-possession strength as the
// other renderer callbacks.
//
// Layout, on both 32- and 64-bit Windows:
//   WPARAM low 8 bits: command type (32 or 33)
//   WPARAM bits 8..31: fingerprint low 24 bits
//   LPARAM low 32 bits: fingerprint bits 24..55
// All other renderer callbacks retain their pre-existing type/ID layout.
struct PinCallbackMessage {
  uint32_t wparam = 0;
  uint32_t lparam = 0;
};

inline uint64_t ComputePinCallbackFingerprint(
    uint64_t renderer_callback_token, uint32_t command_type,
    int32_t candidate_id, std::string_view reading,
    std::string_view value) {
  uint64_t hash = 14695981039346656037ULL;
  const auto append_byte = [&hash](uint8_t byte) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  };
  const auto append_u32 = [&append_byte](uint32_t v) {
    for (int shift = 0; shift < 32; shift += 8) {
      append_byte(static_cast<uint8_t>(v >> shift));
    }
  };
  const auto append_u64 = [&append_byte](uint64_t v) {
    for (int shift = 0; shift < 64; shift += 8) {
      append_byte(static_cast<uint8_t>(v >> shift));
    }
  };
  const auto append_text = [&append_byte, &append_u32](std::string_view text) {
    append_u32(static_cast<uint32_t>(text.size()));
    for (unsigned char byte : text) {
      append_byte(byte);
    }
  };
  append_u64(renderer_callback_token);
  append_u32(command_type);
  append_u32(static_cast<uint32_t>(candidate_id));
  append_text(reading);
  append_text(value);
  return hash & 0x00FFFFFFFFFFFFFFULL;
}

inline PinCallbackMessage PackPinCallback(
    uint64_t renderer_callback_token, uint32_t command_type,
    int32_t candidate_id, std::string_view reading,
    std::string_view value) {
  const uint64_t fingerprint = ComputePinCallbackFingerprint(
      renderer_callback_token, command_type, candidate_id, reading, value);
  return {
      static_cast<uint32_t>((fingerprint & 0xFFFFFFULL) << 8) |
          (command_type & 0xFFU),
      static_cast<uint32_t>(fingerprint >> 24),
  };
}

inline bool MatchesPinCallback(const PinCallbackMessage& encoded,
                               uint64_t renderer_callback_token,
                               uint32_t command_type, int32_t candidate_id,
                               std::string_view reading,
                               std::string_view value) {
  if (renderer_callback_token == 0 ||
      (encoded.wparam & 0xFFU) != command_type) {
    return false;
  }
  const uint64_t transported_fingerprint =
      (static_cast<uint64_t>(encoded.lparam) << 24) |
      (static_cast<uint64_t>(encoded.wparam) >> 8);
  return transported_fingerprint == ComputePinCallbackFingerprint(
      renderer_callback_token, command_type, candidate_id, reading, value);
}

inline const commands::CandidateWindow::Candidate*
FindUniquePinCallbackCandidate(const commands::CandidateWindow& window,
                               const PinCallbackMessage& encoded,
                               uint64_t renderer_callback_token) {
  if (renderer_callback_token == 0) {
    return nullptr;
  }
  const auto type = static_cast<commands::SessionCommand::CommandType>(
      encoded.wparam & 0xFFU);
  const bool unpin =
      type == commands::SessionCommand::UNPIN_CANDIDATE;
  if ((!unpin && type != commands::SessionCommand::PIN_CANDIDATE) ||
      window.category() != commands::CONVERSION ||
      !window.has_pin_reading() || window.pin_reading().empty()) {
    return nullptr;
  }

  const commands::CandidateWindow::Candidate* matched = nullptr;
  for (const auto& candidate : window.candidate()) {
    if (!candidate.has_id() || candidate.value().empty() ||
        candidate.pinned() != unpin ||
        !MatchesPinCallback(encoded, renderer_callback_token,
                            static_cast<uint32_t>(type),
                            candidate.id(),
                            window.pin_reading(), candidate.value())) {
      continue;
    }
    if (matched != nullptr) {
      return nullptr;
    }
    matched = &candidate;
  }
  return matched;
}

}  // namespace mozc::renderer
#endif  // MOZC_RENDERER_PIN_CALLBACK_TOKEN_H_
