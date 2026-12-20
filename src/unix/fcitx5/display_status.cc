// Copyright 2026 The Mozkey Authors
// Licensed under the Apache License, Version 2.0.

#include "unix/fcitx5/display_status.h"

#include <string>
#include <string_view>
#include <vector>

#include "protocol/candidate_window.pb.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "renderer/live_conversion_reading.h"

namespace fcitx {

ConversionDisplayStatus ResolveConversionDisplayStatus(
    const mozc::commands::Output& output) {
  if (!output.has_preedit() || output.preedit().segment_size() == 0) {
    return ConversionDisplayStatus::kHidden;
  }
  if (output.zenz_live_correction_pending()) {
    return ConversionDisplayStatus::kZenzPending;
  }
  if (output.zenz_live_correction_applied()) {
    return ConversionDisplayStatus::kZenz;
  }
  if (output.live_conversion()) {
    return ConversionDisplayStatus::kMozc;
  }
  // Before live conversion starts, or when the user is composing normally,
  // there is no materialized Mozc/Zenz conversion to attribute.
  return ConversionDisplayStatus::kReading;
}

bool IsPassiveSuggestionWindow(
    const mozc::commands::CandidateWindow& candidate_window) {
  return candidate_window.category() == mozc::commands::SUGGESTION &&
         candidate_window.candidate_size() > 0 &&
         !candidate_window.has_focused_index();
}

std::string ConversionStatusLabel(
    const mozc::commands::Output& output,
    mozc::config::Config::ConversionStatusIndicatorLabel label_style) {
  // Unfocused suggestions are companions to ongoing composition.  Hide the
  // status only while a conversion, prediction or suggestion list is being
  // navigated.
  if (output.has_candidate_window() &&
      !IsPassiveSuggestionWindow(output.candidate_window())) {
    return {};
  }

  // The colour-only badge of Windows carries no text.  Fcitx has no colours
  // to give to the label, so the one-letter form stands in for it.
  const bool symbol =
      label_style != mozc::config::Config::CONVERSION_STATUS_FULL_LABEL;
  switch (ResolveConversionDisplayStatus(output)) {
    case ConversionDisplayStatus::kMozc:
      return symbol ? "M" : "Mozc";
    case ConversionDisplayStatus::kZenzPending:
      // U+2026 HORIZONTAL ELLIPSIS.
      return symbol ? "\xE2\x80\xA6" : "Zenz\xE2\x80\xA6";
    case ConversionDisplayStatus::kZenz:
      return symbol ? "Z" : "Zenz";
    case ConversionDisplayStatus::kReading:
      // "あ" / "入力中".  Whether this opens a popup while the user is only
      // typing is decided by ShouldShowStatusLabel(), not here.
      return symbol ? "\xE3\x81\x82" : "\xE5\x85\xA5\xE5\x8A\x9B\xE4\xB8\xAD";
    case ConversionDisplayStatus::kHidden:
      return {};
  }
  return {};
}

bool StatusLabelHasHost(bool has_reading, bool has_footer,
                        bool panel_shows_preedit) {
  return has_reading || has_footer || panel_shows_preedit;
}

bool ShouldShowStatusLabel(bool has_host, bool standalone) {
  return has_host || standalone;
}

std::string BuildDisplayReading(const mozc::commands::Output& output) {
  if (output.live_conversion()) {
    return mozc::renderer::BuildLiveConversionReading(output);
  }
  if (!output.pre_live_conversion_reading() || !output.has_preedit()) {
    return {};
  }
  // The shared helper answers only for live-conversion Outputs.  Ask it about
  // the same preedit so both phases use one definition of "reading".
  mozc::commands::Output probe;
  probe.set_live_conversion(true);
  *probe.mutable_preedit() = output.preedit();
  return mozc::renderer::BuildLiveConversionReading(probe);
}

std::string BuildAuxText(std::string_view reading,
                         std::string_view status_label,
                         std::string_view footer) {
  std::string aux;
  for (const AuxSegment& segment :
       BuildAuxSegments(reading, status_label, footer)) {
    aux += segment.text;
  }
  return aux;
}

std::vector<AuxSegment> BuildAuxSegments(std::string_view reading,
                                         std::string_view status_label,
                                         std::string_view footer) {
  std::vector<AuxSegment> segments;
  // Plain text is collected into one run; the status label is a run of its
  // own, so that the separators around it are never part of the badge.
  std::string plain(reading);
  const auto flush_plain = [&segments, &plain]() {
    if (!plain.empty()) {
      segments.push_back({.text = std::move(plain), .is_status = false});
      plain.clear();
    }
  };
  if (!status_label.empty()) {
    if (!plain.empty()) {
      plain += " ";
    }
    flush_plain();
    segments.push_back({.text = std::string(status_label), .is_status = true});
  }
  if (!footer.empty()) {
    if (!segments.empty() || !plain.empty()) {
      plain += " ";
    }
    plain += "[";
    plain += footer;
    plain += "]";
  }
  flush_plain();
  return segments;
}

std::string_view ModeIndicatorLabel(mozc::commands::CompositionMode mode) {
  switch (mode) {
    case mozc::commands::DIRECT:
      return "A";
    case mozc::commands::HIRAGANA:
      return "\xE3\x81\x82";  // あ
    case mozc::commands::FULL_KATAKANA:
      return "\xE3\x82\xA2";  // ア
    case mozc::commands::HALF_ASCII:
      return "_A";
    case mozc::commands::FULL_ASCII:
      return "\xEF\xBC\xA1";  // Ａ
    case mozc::commands::HALF_KATAKANA:
      return "_\xEF\xBD\xB1";  // _ｱ
    default:
      return {};
  }
}

bool ModeIndicatorEnabledFor(ModeIndicatorTrigger trigger,
                             bool use_mode_indicator,
                             bool use_mode_indicator_on_focus) {
  if (!use_mode_indicator) {
    return false;
  }
  switch (trigger) {
    case ModeIndicatorTrigger::kFocusIn:
      return use_mode_indicator_on_focus;
    case ModeIndicatorTrigger::kModeChanged:
      return true;
  }
  return false;
}

std::string BuildModeIndicatorText(mozc::commands::CompositionMode mode,
                                   bool secure_input,
                                   std::string_view secure_input_mark) {
  std::string text(ModeIndicatorLabel(mode));
  if (text.empty()) {
    return text;
  }
  if (secure_input && !secure_input_mark.empty()) {
    text += " ";
    text += secure_input_mark;
  }
  return text;
}

CandidatePinAction CandidatePinActionFor(
    const mozc::commands::CandidateWindow& window,
    const mozc::commands::CandidateWindow::Candidate& candidate,
    bool secure_input) {
  if (secure_input || window.category() != mozc::commands::CONVERSION ||
      window.pin_reading().empty() || !candidate.has_id() ||
      candidate.value().empty()) {
    return CandidatePinAction::kNone;
  }
  if (candidate.pinned()) {
    // A pin can always be removed, also one whose candidate is no longer
    // pin-eligible.
    return CandidatePinAction::kUnpin;
  }
  return candidate.pin_eligible() ? CandidatePinAction::kPin
                                  : CandidatePinAction::kNone;
}

bool BuildCandidatePinCommand(
    const mozc::commands::CandidateWindow& window,
    const mozc::commands::CandidateWindow::Candidate& candidate,
    bool secure_input, mozc::commands::SessionCommand* command) {
  command->Clear();
  const CandidatePinAction action =
      CandidatePinActionFor(window, candidate, secure_input);
  if (action == CandidatePinAction::kNone) {
    return false;
  }
  command->set_type(action == CandidatePinAction::kUnpin
                        ? mozc::commands::SessionCommand::UNPIN_CANDIDATE
                        : mozc::commands::SessionCommand::PIN_CANDIDATE);
  command->set_id(candidate.id());
  command->set_text(candidate.value());
  command->set_pin_reading(window.pin_reading());
  return true;
}

}  // namespace fcitx
