// Copyright 2026 The Mozkey Authors
// Licensed under the Apache License, Version 2.0.

#include "unix/fcitx5/display_status.h"

#include <string>
#include <vector>

#include "protocol/candidate_window.pb.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "testing/gunit.h"

namespace fcitx {
namespace {

using mozc::commands::CandidateWindow;
using mozc::commands::Output;
using mozc::commands::SessionCommand;
using mozc::config::Config;

void AddSegment(const std::string& value, const std::string& key,
                Output* output) {
  auto* segment = output->mutable_preedit()->add_segment();
  segment->set_annotation(mozc::commands::Preedit::Segment::UNDERLINE);
  segment->set_value(value);
  segment->set_value_length(1);
  if (!key.empty()) {
    segment->set_key(key);
  }
  output->mutable_preedit()->set_cursor(1);
}

Output ComposingOutput() {
  Output output;
  output.set_consumed(true);
  AddSegment("かんじ", "", &output);
  return output;
}

Output LiveConversionOutput() {
  Output output;
  output.set_consumed(true);
  output.set_live_conversion(true);
  AddSegment("漢字", "かんじ", &output);
  return output;
}

void AddCandidate(const std::string& value, CandidateWindow* window) {
  auto* candidate = window->add_candidate();
  candidate->set_index(window->candidate_size() - 1);
  candidate->set_value(value);
  candidate->set_id(window->candidate_size() - 1);
  window->set_size(window->candidate_size());
  window->set_position(0);
}

CandidateWindow PassiveSuggestion() {
  CandidateWindow window;
  window.set_category(mozc::commands::SUGGESTION);
  AddCandidate("漢字", &window);
  AddCandidate("感じ", &window);
  return window;
}

// ---------------------------------------------------------------------------
// Conversion status

TEST(DisplayStatusTest, StatusResolution) {
  EXPECT_EQ(ResolveConversionDisplayStatus(Output()),
            ConversionDisplayStatus::kHidden);
  EXPECT_EQ(ResolveConversionDisplayStatus(ComposingOutput()),
            ConversionDisplayStatus::kReading);
  EXPECT_EQ(ResolveConversionDisplayStatus(LiveConversionOutput()),
            ConversionDisplayStatus::kMozc);

  // Flags without a preedit attribute nothing.
  Output flags_only;
  flags_only.set_live_conversion(true);
  flags_only.set_zenz_live_correction_applied(true);
  EXPECT_EQ(ResolveConversionDisplayStatus(flags_only),
            ConversionDisplayStatus::kHidden);
}

TEST(DisplayStatusTest, MozcLabel) {
  EXPECT_EQ(ConversionStatusLabel(LiveConversionOutput(),
                                  Config::CONVERSION_STATUS_FULL_LABEL),
            "Mozc");
  EXPECT_EQ(ConversionStatusLabel(LiveConversionOutput(),
                                  Config::CONVERSION_STATUS_SYMBOL),
            "M");
}

TEST(DisplayStatusTest, ZenzPendingWinsOverLiveConversion) {
  Output output = LiveConversionOutput();
  output.set_zenz_live_correction_pending(true);
  EXPECT_EQ(ResolveConversionDisplayStatus(output),
            ConversionDisplayStatus::kZenzPending);
  EXPECT_EQ(
      ConversionStatusLabel(output, Config::CONVERSION_STATUS_FULL_LABEL),
      "Zenz\xE2\x80\xA6");
  EXPECT_EQ(ConversionStatusLabel(output, Config::CONVERSION_STATUS_SYMBOL),
            "\xE2\x80\xA6");

  // A new correction running on top of an applied one is still "pending".
  output.set_zenz_live_correction_applied(true);
  EXPECT_EQ(ResolveConversionDisplayStatus(output),
            ConversionDisplayStatus::kZenzPending);
}

TEST(DisplayStatusTest, ZenzAppliedLabel) {
  Output output = LiveConversionOutput();
  output.set_zenz_live_correction_applied(true);
  EXPECT_EQ(ResolveConversionDisplayStatus(output),
            ConversionDisplayStatus::kZenz);
  EXPECT_EQ(
      ConversionStatusLabel(output, Config::CONVERSION_STATUS_FULL_LABEL),
      "Zenz");
  EXPECT_EQ(ConversionStatusLabel(output, Config::CONVERSION_STATUS_SYMBOL),
            "Z");
}

TEST(DisplayStatusTest, ReadingPhaseLabel) {
  // Plain composition, and the phase before live conversion starts: the same
  // "入力中" / "あ" as the Windows badge.
  EXPECT_EQ(ConversionStatusLabel(ComposingOutput(),
                                  Config::CONVERSION_STATUS_FULL_LABEL),
            "入力中");
  EXPECT_EQ(ConversionStatusLabel(ComposingOutput(),
                                  Config::CONVERSION_STATUS_SYMBOL),
            "あ");

  Output pre_live = ComposingOutput();
  pre_live.set_pre_live_conversion_reading(true);
  EXPECT_EQ(
      ConversionStatusLabel(pre_live, Config::CONVERSION_STATUS_FULL_LABEL),
      "入力中");

  // Nothing composed at all.
  EXPECT_EQ(ConversionStatusLabel(Output(),
                                  Config::CONVERSION_STATUS_FULL_LABEL),
            "");
  EXPECT_EQ(ConversionStatusLabel(Output(), Config::CONVERSION_STATUS_SYMBOL),
            "");
}

TEST(DisplayStatusTest, ColorOnlyStyleUsesTheSymbol) {
  // Text cannot be coloured, so the colour-only style is not left blank.
  Output output = LiveConversionOutput();
  EXPECT_EQ(ConversionStatusLabel(output, Config::CONVERSION_STATUS_COLOR_ONLY),
            "M");
  output.set_zenz_live_correction_applied(true);
  EXPECT_EQ(ConversionStatusLabel(output, Config::CONVERSION_STATUS_COLOR_ONLY),
            "Z");
  EXPECT_EQ(ConversionStatusLabel(ComposingOutput(),
                                  Config::CONVERSION_STATUS_COLOR_ONLY),
            "あ");
  EXPECT_EQ(
      ConversionStatusLabel(Output(), Config::CONVERSION_STATUS_COLOR_ONLY),
      "");
}

TEST(DisplayStatusTest,
     FocusedCandidateListHidesLabelButPassiveSuggestionKeepsIt) {
  Output passive = LiveConversionOutput();
  *passive.mutable_candidate_window() = PassiveSuggestion();
  EXPECT_EQ(
      ConversionStatusLabel(passive, Config::CONVERSION_STATUS_FULL_LABEL),
      "Mozc");

  Output focused_suggestion = passive;
  focused_suggestion.mutable_candidate_window()->set_focused_index(0);
  EXPECT_EQ(ConversionStatusLabel(focused_suggestion,
                                  Config::CONVERSION_STATUS_FULL_LABEL),
            "");

  Output conversion = passive;
  conversion.mutable_candidate_window()->set_category(
      mozc::commands::CONVERSION);
  EXPECT_EQ(
      ConversionStatusLabel(conversion, Config::CONVERSION_STATUS_FULL_LABEL),
      "");

  Output prediction = passive;
  prediction.mutable_candidate_window()->set_category(
      mozc::commands::PREDICTION);
  prediction.mutable_candidate_window()->set_focused_index(1);
  EXPECT_EQ(
      ConversionStatusLabel(prediction, Config::CONVERSION_STATUS_FULL_LABEL),
      "");
}

// ---------------------------------------------------------------------------
// Passive suggestion

TEST(DisplayStatusTest, PassiveSuggestionWindow) {
  EXPECT_TRUE(IsPassiveSuggestionWindow(PassiveSuggestion()));

  // Being navigated.
  CandidateWindow focused = PassiveSuggestion();
  focused.set_focused_index(0);
  EXPECT_FALSE(IsPassiveSuggestionWindow(focused));

  // Not a suggestion.  The category defaults to CONVERSION.
  CandidateWindow conversion = PassiveSuggestion();
  conversion.set_category(mozc::commands::CONVERSION);
  EXPECT_FALSE(IsPassiveSuggestionWindow(conversion));
  CandidateWindow no_category = PassiveSuggestion();
  no_category.clear_category();
  EXPECT_FALSE(IsPassiveSuggestionWindow(no_category));
  CandidateWindow prediction = PassiveSuggestion();
  prediction.set_category(mozc::commands::PREDICTION);
  EXPECT_FALSE(IsPassiveSuggestionWindow(prediction));

  // Nothing to click.
  CandidateWindow empty;
  empty.set_category(mozc::commands::SUGGESTION);
  EXPECT_FALSE(IsPassiveSuggestionWindow(empty));
}

// ---------------------------------------------------------------------------
// Reading

TEST(DisplayStatusTest, LiveConversionReadingUsesSegmentKeys) {
  EXPECT_EQ(BuildDisplayReading(LiveConversionOutput()), "かんじ");
}

TEST(DisplayStatusTest, PreLiveConversionReadingIsExposed) {
  Output output = ComposingOutput();
  output.set_pre_live_conversion_reading(true);
  EXPECT_EQ(BuildDisplayReading(output), "かんじ");

  // Several segments, with and without a key.
  AddSegment("n", "ん", &output);
  EXPECT_EQ(BuildDisplayReading(output), "かんじん");
}

TEST(DisplayStatusTest, NoFlagsReturnsEmpty) {
  EXPECT_EQ(BuildDisplayReading(ComposingOutput()), "");
  EXPECT_EQ(BuildDisplayReading(Output()), "");

  // The flag alone, without a preedit, exposes nothing.
  Output flag_only;
  flag_only.set_pre_live_conversion_reading(true);
  EXPECT_EQ(BuildDisplayReading(flag_only), "");
}

TEST(DisplayStatusTest, MalformedReadingIsNotShown) {
  Output output;
  output.set_consumed(true);
  output.set_pre_live_conversion_reading(true);
  AddSegment("\xFF\xFE", "", &output);
  EXPECT_EQ(BuildDisplayReading(output), "");
}

// ---------------------------------------------------------------------------
// Aux line

TEST(DisplayStatusTest, AuxTextComposition) {
  EXPECT_EQ(BuildAuxText("", "", ""), "");
  EXPECT_EQ(BuildAuxText("かんじ", "", ""), "かんじ");
  EXPECT_EQ(BuildAuxText("", "Mozc", ""), "Mozc");
  EXPECT_EQ(BuildAuxText("", "", "1/5"), "[1/5]");
  EXPECT_EQ(BuildAuxText("かんじ", "Zenz", ""), "かんじ Zenz");
  EXPECT_EQ(BuildAuxText("", "Zenz", "1/5"), "Zenz [1/5]");
  EXPECT_EQ(BuildAuxText("かんじ", "Zenz", "1/5"), "かんじ Zenz [1/5]");
}

TEST(DisplayStatusTest, AuxTextWithoutStatusIsUnchanged) {
  // The format used before the status label existed.
  EXPECT_EQ(BuildAuxText("かんじ", "", "1/5"), "かんじ [1/5]");
  EXPECT_EQ(BuildAuxText("", "", "No result"), "[No result]");
}

TEST(DisplayStatusTest, AuxSegmentsSeparateTheStatusLabel) {
  using Segments = std::vector<AuxSegment>;
  EXPECT_EQ(BuildAuxSegments("", "", ""), Segments());
  EXPECT_EQ(BuildAuxSegments("かんじ", "", ""), (Segments{{"かんじ", false}}));
  EXPECT_EQ(BuildAuxSegments("", "Mozc", ""), (Segments{{"Mozc", true}}));
  EXPECT_EQ(BuildAuxSegments("", "", "1/5"), (Segments{{"[1/5]", false}}));
  // The separators stay outside the badge.
  EXPECT_EQ(BuildAuxSegments("かんじ", "Zenz", ""),
            (Segments{{"かんじ ", false}, {"Zenz", true}}));
  EXPECT_EQ(BuildAuxSegments("", "Zenz", "1/5"),
            (Segments{{"Zenz", true}, {" [1/5]", false}}));
  EXPECT_EQ(
      BuildAuxSegments("かんじ", "入力中", "1/5"),
      (Segments{{"かんじ ", false}, {"入力中", true}, {" [1/5]", false}}));
  EXPECT_EQ(BuildAuxSegments("かんじ", "", "1/5"),
            (Segments{{"かんじ [1/5]", false}}));
}

TEST(DisplayStatusTest, AuxSegmentsJoinToTheAuxText) {
  for (const char* reading : {"", "かんじ"}) {
    for (const char* status : {"", "Mozc", "入力中"}) {
      for (const char* footer : {"", "1/5"}) {
        std::string joined;
        int status_segments = 0;
        for (const AuxSegment& segment :
             BuildAuxSegments(reading, status, footer)) {
          EXPECT_FALSE(segment.text.empty());
          joined += segment.text;
          if (segment.is_status) {
            ++status_segments;
            EXPECT_EQ(segment.text, status);
          }
        }
        EXPECT_EQ(joined, BuildAuxText(reading, status, footer));
        EXPECT_EQ(status_segments, *status == '\0' ? 0 : 1);
      }
    }
  }
}

TEST(DisplayStatusTest, StatusLabelNeverOpensAPopupByItself) {
  // Client preedit, reading turned off, no footer: nothing is shown in the
  // panel while typing, and the label must not change that.
  EXPECT_FALSE(StatusLabelHasHost(/*has_reading=*/false, /*has_footer=*/false,
                                  /*panel_shows_preedit=*/false));

  // Next to the reading, next to a candidate footer, or on the line of a
  // preedit the panel draws itself.
  EXPECT_TRUE(StatusLabelHasHost(true, false, false));
  EXPECT_TRUE(StatusLabelHasHost(false, true, false));
  EXPECT_TRUE(StatusLabelHasHost(false, false, true));
  EXPECT_TRUE(StatusLabelHasHost(true, true, true));
}

TEST(DisplayStatusTest, StandaloneOptionLetsTheLabelOpenThePanel) {
  // Default: only with a host.
  EXPECT_FALSE(ShouldShowStatusLabel(/*has_host=*/false, /*standalone=*/false));
  EXPECT_TRUE(ShouldShowStatusLabel(/*has_host=*/true, /*standalone=*/false));
  // Opt-in, as the Windows badge behaves.
  EXPECT_TRUE(ShouldShowStatusLabel(/*has_host=*/false, /*standalone=*/true));
  EXPECT_TRUE(ShouldShowStatusLabel(/*has_host=*/true, /*standalone=*/true));
}

// ---------------------------------------------------------------------------
// Input mode indicator

TEST(DisplayStatusTest, ModeIndicatorLabels) {
  // The labels of GetIndicatorLabel() in renderer/win32/indicator_window.cc.
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::DIRECT), "A");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::HIRAGANA), "あ");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::FULL_KATAKANA), "ア");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::HALF_ASCII), "_A");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::FULL_ASCII), "Ａ");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::HALF_KATAKANA), "_ｱ");
  EXPECT_EQ(ModeIndicatorLabel(mozc::commands::NUM_OF_COMPOSITIONS), "");
}

TEST(DisplayStatusTest, ModeIndicatorFollowsTheSharedSettings) {
  // The master switch turns both triggers off.
  EXPECT_FALSE(ModeIndicatorEnabledFor(ModeIndicatorTrigger::kModeChanged,
                                       /*use_mode_indicator=*/false,
                                       /*use_mode_indicator_on_focus=*/true));
  EXPECT_FALSE(
      ModeIndicatorEnabledFor(ModeIndicatorTrigger::kFocusIn, false, true));

  // The focus switch concerns only the focus.
  EXPECT_TRUE(
      ModeIndicatorEnabledFor(ModeIndicatorTrigger::kModeChanged, true, false));
  EXPECT_FALSE(
      ModeIndicatorEnabledFor(ModeIndicatorTrigger::kFocusIn, true, false));

  EXPECT_TRUE(
      ModeIndicatorEnabledFor(ModeIndicatorTrigger::kModeChanged, true, true));
  EXPECT_TRUE(
      ModeIndicatorEnabledFor(ModeIndicatorTrigger::kFocusIn, true, true));
}

TEST(DisplayStatusTest, ModeIndicatorTextMarksSecureInput) {
  EXPECT_EQ(BuildModeIndicatorText(mozc::commands::HIRAGANA,
                                   /*secure_input=*/false, "保護入力"),
            "あ");
  EXPECT_EQ(BuildModeIndicatorText(mozc::commands::HIRAGANA,
                                   /*secure_input=*/true, "保護入力"),
            "あ 保護入力");
  EXPECT_EQ(BuildModeIndicatorText(mozc::commands::DIRECT, true, "保護入力"),
            "A 保護入力");
  // No mark to show.
  EXPECT_EQ(BuildModeIndicatorText(mozc::commands::HIRAGANA, true, ""), "あ");
  // A mode without a label shows nothing, not the mark alone.
  EXPECT_EQ(BuildModeIndicatorText(mozc::commands::NUM_OF_COMPOSITIONS, true,
                                   "保護入力"),
            "");
}

// ---------------------------------------------------------------------------
// Candidate pin

CandidateWindow ConversionWindow() {
  CandidateWindow window;
  window.set_category(mozc::commands::CONVERSION);
  window.set_focused_index(0);
  window.set_pin_reading("かんじ");
  AddCandidate("漢字", &window);
  AddCandidate("感じ", &window);
  AddCandidate("幹事", &window);
  window.mutable_candidate(0)->set_pin_eligible(true);
  window.mutable_candidate(1)->set_pin_eligible(true);
  window.mutable_candidate(1)->set_pinned(true);
  // candidate(2) is neither eligible nor pinned (a meta candidate, say).
  return window;
}

TEST(DisplayStatusTest, PinnedCandidateMark) {
  EXPECT_EQ(kPinnedCandidateMark, "固");
}

TEST(DisplayStatusTest, PinActionForConversionCandidates) {
  const CandidateWindow window = ConversionWindow();
  EXPECT_EQ(CandidatePinActionFor(window, window.candidate(0),
                                  /*secure_input=*/false),
            CandidatePinAction::kPin);
  EXPECT_EQ(CandidatePinActionFor(window, window.candidate(1), false),
            CandidatePinAction::kUnpin);
  EXPECT_EQ(CandidatePinActionFor(window, window.candidate(2), false),
            CandidatePinAction::kNone);
}

TEST(DisplayStatusTest, PinnedCandidateCanBeUnpinnedWithoutEligibility) {
  CandidateWindow window = ConversionWindow();
  window.mutable_candidate(1)->set_pin_eligible(false);
  EXPECT_EQ(CandidatePinActionFor(window, window.candidate(1), false),
            CandidatePinAction::kUnpin);
}

TEST(DisplayStatusTest, PinIsOfferedOnlyWhereTheServerAnnotatesIt) {
  // Not a conversion list.
  for (const mozc::commands::Category category :
       {mozc::commands::PREDICTION, mozc::commands::SUGGESTION,
        mozc::commands::TRANSLITERATION, mozc::commands::USAGE}) {
    CandidateWindow window = ConversionWindow();
    window.set_category(category);
    EXPECT_EQ(CandidatePinActionFor(window, window.candidate(0), false),
              CandidatePinAction::kNone)
        << category;
    EXPECT_EQ(CandidatePinActionFor(window, window.candidate(1), false),
              CandidatePinAction::kNone)
        << category;
  }

  // No reading to pin for (several segments, or an older server).
  CandidateWindow no_reading = ConversionWindow();
  no_reading.clear_pin_reading();
  EXPECT_EQ(CandidatePinActionFor(no_reading, no_reading.candidate(0), false),
            CandidatePinAction::kNone);
  EXPECT_EQ(CandidatePinActionFor(no_reading, no_reading.candidate(1), false),
            CandidatePinAction::kNone);

  // A candidate that cannot be identified.
  CandidateWindow no_id = ConversionWindow();
  no_id.mutable_candidate(0)->clear_id();
  EXPECT_EQ(CandidatePinActionFor(no_id, no_id.candidate(0), false),
            CandidatePinAction::kNone);
  CandidateWindow no_value = ConversionWindow();
  no_value.mutable_candidate(0)->set_value("");
  EXPECT_EQ(CandidatePinActionFor(no_value, no_value.candidate(0), false),
            CandidatePinAction::kNone);
}

TEST(DisplayStatusTest, PinIsNeverOfferedInSecureInput) {
  const CandidateWindow window = ConversionWindow();
  for (int i = 0; i < window.candidate_size(); ++i) {
    EXPECT_EQ(CandidatePinActionFor(window, window.candidate(i),
                                    /*secure_input=*/true),
              CandidatePinAction::kNone)
        << i;
    SessionCommand command;
    command.set_type(SessionCommand::SUBMIT);
    EXPECT_FALSE(BuildCandidatePinCommand(window, window.candidate(i),
                                          /*secure_input=*/true, &command));
    EXPECT_FALSE(command.has_type());
  }
}

TEST(DisplayStatusTest, PinCommandCarriesIdValueAndReading) {
  const CandidateWindow window = ConversionWindow();

  SessionCommand pin;
  ASSERT_TRUE(BuildCandidatePinCommand(window, window.candidate(0),
                                       /*secure_input=*/false, &pin));
  EXPECT_EQ(pin.type(), SessionCommand::PIN_CANDIDATE);
  EXPECT_EQ(pin.id(), window.candidate(0).id());
  EXPECT_EQ(pin.text(), "漢字");
  EXPECT_EQ(pin.pin_reading(), "かんじ");
  // The token belongs to out-of-process renderers; this client builds the
  // command from the Output it has just drawn.
  EXPECT_FALSE(pin.has_renderer_callback_token());

  SessionCommand unpin;
  ASSERT_TRUE(
      BuildCandidatePinCommand(window, window.candidate(1), false, &unpin));
  EXPECT_EQ(unpin.type(), SessionCommand::UNPIN_CANDIDATE);
  EXPECT_EQ(unpin.id(), window.candidate(1).id());
  EXPECT_EQ(unpin.text(), "感じ");
  EXPECT_EQ(unpin.pin_reading(), "かんじ");

  // Nothing to offer: the command is left without a type, also when it held
  // something before.
  SessionCommand none;
  none.set_type(SessionCommand::SUBMIT);
  none.set_id(7);
  EXPECT_FALSE(
      BuildCandidatePinCommand(window, window.candidate(2), false, &none));
  EXPECT_FALSE(none.has_type());
  EXPECT_FALSE(none.has_id());
}

}  // namespace
}  // namespace fcitx
