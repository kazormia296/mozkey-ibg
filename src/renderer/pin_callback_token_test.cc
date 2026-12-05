// Copyright 2026 Mozkey contributors.
#include "renderer/pin_callback_token.h"

#include <cstdint>

#include "testing/gunit.h"

namespace mozc::renderer {
namespace {

constexpr uint32_t kPin = 32;
constexpr uint32_t kUnpin = 33;
constexpr uint64_t kRendererCallbackToken = 0x0123456789ABCDEFULL;

TEST(PinCallbackTokenTest, RoundTripAndTypeAndStaleCandidateRejection) {
  const PinCallbackMessage packed =
      PackPinCallback(kRendererCallbackToken, kPin, 7, "こうしょう", "考証");
  EXPECT_EQ(packed.wparam & 0xFFU, kPin);
  EXPECT_TRUE(MatchesPinCallback(packed, kRendererCallbackToken, kPin, 7,
                                 "こうしょう", "考証"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken + 1, kPin, 7,
                                  "こうしょう", "考証"));
  EXPECT_FALSE(
      MatchesPinCallback(packed, 0, kPin, 7, "こうしょう", "考証"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken, kPin, 8,
                                  "こうしょう", "考証"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken, kPin, 7,
                                  "こうしょう", "交渉"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken, kPin, 7,
                                  "こうじょう", "考証"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken, kUnpin, 7,
                                  "こうしょう", "考証"));
}

TEST(PinCallbackTokenTest, UnpinAndPortableThirtyTwoBitWireFields) {
  const PinCallbackMessage packed =
      PackPinCallback(kRendererCallbackToken, kUnpin, -3, "きょう", "今日");
  EXPECT_EQ(packed.wparam & 0xFFU, kUnpin);
  EXPECT_TRUE(MatchesPinCallback(
      {static_cast<uint32_t>(packed.wparam),
       static_cast<uint32_t>(packed.lparam)},
      kRendererCallbackToken, kUnpin, -3, "きょう", "今日"));
  EXPECT_FALSE(MatchesPinCallback(packed, kRendererCallbackToken, kPin, -3,
                                  "きょう", "今日"));
}

TEST(PinCallbackTokenTest, FindsOnlyOneCandidateInTheCurrentSnapshot) {
  commands::CandidateWindow window;
  window.set_category(commands::CONVERSION);
  window.set_pin_reading("こうしょう");
  auto* candidate = window.add_candidate();
  candidate->set_id(7);
  candidate->set_value("考証");
  candidate->set_pin_eligible(true);

  const PinCallbackMessage packed =
      PackPinCallback(kRendererCallbackToken, kPin, 7, "こうしょう",
                      "考証");
  EXPECT_EQ(FindUniquePinCallbackCandidate(window, packed,
                                           kRendererCallbackToken),
            candidate);
  EXPECT_EQ(FindUniquePinCallbackCandidate(
                window,
                PackPinCallback(kRendererCallbackToken, kPin, 7, "こうしょう",
                                "交渉"),
                kRendererCallbackToken),
            nullptr);
  EXPECT_EQ(FindUniquePinCallbackCandidate(window, packed, 0), nullptr);

  auto* duplicate = window.add_candidate();
  duplicate->set_id(7);
  duplicate->set_value("考証");
  duplicate->set_pin_eligible(true);
  EXPECT_EQ(FindUniquePinCallbackCandidate(window, packed,
                                           kRendererCallbackToken),
            nullptr);
}

}  // namespace
}  // namespace mozc::renderer
