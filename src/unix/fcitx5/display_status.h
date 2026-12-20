// Copyright 2026 The Mozkey Authors
// Licensed under the Apache License, Version 2.0.

#ifndef MOZC_UNIX_FCITX5_DISPLAY_STATUS_H_
#define MOZC_UNIX_FCITX5_DISPLAY_STATUS_H_

#include <string>
#include <string_view>
#include <vector>

#include "protocol/candidate_window.pb.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"

namespace fcitx {

// Fcitx-free helpers that turn the display related flags of a Mozc Output
// into the text shown in the Fcitx input panel.  Windows and macOS draw the
// same information with renderer overlays and coloured preedit.  Fcitx draws
// the panel itself: an addon hands it text with a few format flags (underline,
// highlight, bold, ...), no colours and no windows of its own.

// What produced the visible preedit.  This mirrors
// mozc::renderer::ConversionDisplayStatus and its resolver in
// renderer/conversion_status_indicator.h, a target that is not visible to
// //unix.  Keep the two in sync.
enum class ConversionDisplayStatus {
  kHidden,
  kReading,
  kMozc,
  kZenzPending,
  kZenz,
};

ConversionDisplayStatus ResolveConversionDisplayStatus(
    const mozc::commands::Output& output);

// A suggestion list nobody navigates yet.  Clicking one of its entries commits
// it (SUBMIT_CANDIDATE); the conversion status stays visible next to it.
bool IsPassiveSuggestionWindow(
    const mozc::commands::CandidateWindow& candidate_window);

// Label for the conversion status, the same text as the Windows badge
// (StatusText() in renderer/win32/conversion_status_window.cc): "入力中"
// (composing, nothing converted yet), "Mozc", "Zenz…" (correction running) or
// "Zenz" (correction applied), or their one-letter forms "あ", "M", "…", "Z".
// The colour-only style has no text on Windows; text is all Fcitx can show, so
// it uses the one-letter form here.  Empty when nothing is composed and while
// a candidate list is being navigated.
std::string ConversionStatusLabel(
    const mozc::commands::Output& output,
    mozc::config::Config::ConversionStatusIndicatorLabel label_style);

// The status label is an annotation of something the input panel displays
// anyway: the reading, the candidate footer, or a preedit drawn in the panel
// because the application cannot show one.  By default it never opens a popup
// by itself, so turning the reading off still means "no popup while typing".
bool StatusLabelHasHost(bool has_reading, bool has_footer,
                        bool panel_shows_preedit);

// Whether the status label is drawn.  `standalone` is the Fcitx option that
// lets the label open the panel by itself, which is what the Windows badge
// does: it is visible for as long as something is composed.
bool ShouldShowStatusLabel(bool has_host, bool standalone);

// The typed reading to show next to the preedit: during live conversion, and
// before it starts when the server asks for it
// (Output.pre_live_conversion_reading).  Empty otherwise.
std::string BuildDisplayReading(const mozc::commands::Output& output);

// Composes the aux line as "<reading> <status> [<footer>]", leaving out the
// empty parts.
std::string BuildAuxText(std::string_view reading,
                         std::string_view status_label,
                         std::string_view footer);

// The aux line of BuildAuxText() cut into runs, so that the status label can
// be drawn as a badge (highlighted) while the rest stays plain.  The texts
// joined in order are exactly BuildAuxText() of the same arguments.
struct AuxSegment {
  std::string text;
  bool is_status = false;

  friend bool operator==(const AuxSegment&, const AuxSegment&) = default;
};
std::vector<AuxSegment> BuildAuxSegments(std::string_view reading,
                                         std::string_view status_label,
                                         std::string_view footer);

// ---------------------------------------------------------------------------
// Input mode indicator
//
// Windows shows a small "あ" / "A" window next to the caret when the input
// mode changes and when a text field gets the focus
// (renderer/win32/indicator_window.cc).  Fcitx shows the same label for a
// moment in the aux line of the input panel.

// Label of the indicator for `mode`.  The same labels as GetIndicatorLabel()
// in renderer/win32/indicator_window.cc.  Empty for an unknown mode.
std::string_view ModeIndicatorLabel(mozc::commands::CompositionMode mode);

// What makes the indicator appear.
enum class ModeIndicatorTrigger {
  // The input context got the focus.
  kFocusIn,
  // The composition mode changed (mode key, menu, ...).
  kModeChanged,
};

// Applies Config.use_mode_indicator (the master switch) and
// Config.use_mode_indicator_on_focus, the settings shared with Windows.
bool ModeIndicatorEnabledFor(ModeIndicatorTrigger trigger,
                             bool use_mode_indicator,
                             bool use_mode_indicator_on_focus);

// The indicator text: the mode label, followed by `secure_input_mark` in a
// password / sensitive field.  Windows draws a shield over the indicator for
// private input; text is what Fcitx can show.  Empty when the mode has no
// label, in which case nothing is displayed.
std::string BuildModeIndicatorText(mozc::commands::CompositionMode mode,
                                   bool secure_input,
                                   std::string_view secure_input_mark);

// ---------------------------------------------------------------------------
// Candidate pin (候補を先頭に固定)
//
// The server annotates the candidates of a single-segment conversion list
// with `pinned` / `pin_eligible` and the list with `pin_reading`, and it
// validates PIN_CANDIDATE / UNPIN_CANDIDATE again when one arrives.  Windows
// and macOS offer them from a context menu on the candidate.

// Mark shown in place of the shortcut of a pinned candidate.  The same mark
// as the Windows candidate window ("固").
inline constexpr std::string_view kPinnedCandidateMark = "\xE5\x9B\xBA";

enum class CandidatePinAction {
  // Nothing to offer for this candidate.
  kNone,
  // Pin the candidate to the top of the list for this reading.
  kPin,
  // Remove the pin of this candidate.
  kUnpin,
};

// What can be offered for `candidate` of `window`.  The same rules as
// CandidateWindow::OnRButtonUp() in renderer/win32/candidate_window.cc: only
// in a conversion list that carries a pin reading, for a candidate with an id
// and a value that is pinned (unpin) or pin-eligible (pin).  Nothing is
// offered in secure input.
CandidatePinAction CandidatePinActionFor(
    const mozc::commands::CandidateWindow& window,
    const mozc::commands::CandidateWindow::Candidate& candidate,
    bool secure_input);

// Fills `command` with the PIN_CANDIDATE / UNPIN_CANDIDATE request for
// `candidate`: its id, its value and the reading of the list, which the
// server compares with its own state before it changes anything.  Returns
// false, leaving `command` empty, when CandidatePinActionFor() is kNone.
bool BuildCandidatePinCommand(
    const mozc::commands::CandidateWindow& window,
    const mozc::commands::CandidateWindow::Candidate& candidate,
    bool secure_input, mozc::commands::SessionCommand* command);

}  // namespace fcitx

#endif  // MOZC_UNIX_FCITX5_DISPLAY_STATUS_H_
