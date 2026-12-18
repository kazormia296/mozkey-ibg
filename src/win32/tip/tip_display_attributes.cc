// Copyright 2010-2021, Google Inc.
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "win32/tip/tip_display_attributes.h"

#include <windows.h>

#include <cstdint>
#include <memory>
#include <string_view>

#include "absl/base/nullability.h"
#include "base/win32/com.h"
#include "config/config_handler.h"
#include "protocol/config.pb.h"

namespace mozc {
namespace win32 {
namespace tsf {

namespace {

constexpr std::wstring_view kInputDescription =
    L"TextService Display Attribute Input";
constexpr TF_DISPLAYATTRIBUTE kInputAttribute = {
    {TF_CT_NONE, {}},  // text color
    {TF_CT_NONE, {}},  // background color
    TF_LS_DOT,         // underline style
    FALSE,             // underline boldness
    {TF_CT_NONE, {}},  // underline color
    TF_ATTR_INPUT      // attribute info
};

constexpr std::wstring_view kConvertedDescription =
    L"TextService Display Attribute Converted";
constexpr TF_DISPLAYATTRIBUTE kConvertedAttribute = {
    {TF_CT_NONE, {}},         // text color
    {TF_CT_NONE, {}},         // background color
    TF_LS_SOLID,              // underline style
    TRUE,                     // underline boldness
    {TF_CT_NONE, {}},         // underline color
    TF_ATTR_TARGET_CONVERTED  // attribute info
};

constexpr std::wstring_view kZenzLiveCorrectionDescription =
    L"TextService Display Attribute Zenz Live Correction";
constexpr std::wstring_view kPendingRomanDescription =
    L"TextService Display Attribute Pending Roman";

COLORREF RgbHexToColorRef(const uint32_t rgb) {
  const BYTE r = static_cast<BYTE>((rgb >> 16) & 0xff);
  const BYTE g = static_cast<BYTE>((rgb >> 8) & 0xff);
  const BYTE b = static_cast<BYTE>(rgb & 0xff);
  return RGB(r, g, b);
}

TF_DA_COLOR NoColor() {
  TF_DA_COLOR color = {};
  color.type = TF_CT_NONE;
  return color;
}

TF_DA_COLOR CustomColor(const uint32_t rgb) {
  TF_DA_COLOR color = {};
  color.type = TF_CT_COLORREF;
  color.cr = RgbHexToColorRef(rgb);
  return color;
}

TF_DA_COLOR SystemColor(const int index) {
  TF_DA_COLOR color = {};
  color.type = TF_CT_SYSCOLOR;
  color.nIndex = index;
  return color;
}

enum class PendingRomanDisplayMode {
  kCompatibilityFallback,
  kSystemGrayText,
  kSampledColors,
};

struct PendingRomanDisplayState {
  PendingRomanDisplayMode mode =
      PendingRomanDisplayMode::kCompatibilityFallback;
  COLORREF text_color = RGB(0, 0, 0);
  COLORREF background_color = RGB(0, 0, 0);
  bool use_explicit_background = true;
};

struct GeckoDisplayCompatibilityState {
  bool has_background = false;
  bool use_explicit_background = false;
  COLORREF background_color = RGB(0, 0, 0);
};

// ITfDisplayAttributeInfo::GetAttributeInfo() is queried in the host process.
// Keep presentation choices thread-local so independent TSF threads do not
// leak one editor's sampled background into another.
thread_local PendingRomanDisplayState g_pending_roman_display_state;
thread_local GeckoDisplayCompatibilityState
    g_gecko_display_compatibility_state;

TF_DA_COLOR ColorRefColor(const COLORREF color_ref) {
  TF_DA_COLOR color = {};
  color.type = TF_CT_COLORREF;
  color.cr = color_ref;
  return color;
}

TF_DISPLAYATTRIBUTE CreatePendingRomanAttribute() {
  TF_DISPLAYATTRIBUTE attr = kInputAttribute;

  switch (g_pending_roman_display_state.mode) {
    case PendingRomanDisplayMode::kSystemGrayText:
      attr.crText = SystemColor(COLOR_GRAYTEXT);
      attr.crBk = NoColor();
      attr.lsStyle = TF_LS_DOT;
      attr.fBoldLine = FALSE;
      attr.crLine = SystemColor(COLOR_GRAYTEXT);
      break;

    case PendingRomanDisplayMode::kSampledColors:
      attr.crText =
          ColorRefColor(g_pending_roman_display_state.text_color);
      attr.crBk =
          g_pending_roman_display_state.use_explicit_background
              ? ColorRefColor(
                    g_pending_roman_display_state.background_color)
              : NoColor();
      attr.lsStyle = TF_LS_DOT;
      attr.fBoldLine = FALSE;
      attr.crLine = SystemColor(COLOR_GRAYTEXT);
      break;

    case PendingRomanDisplayMode::kCompatibilityFallback:
      // Color-free fallback: Gecko keeps the page background untouched.
      attr.crText = NoColor();
      attr.crBk = NoColor();
      attr.lsStyle = TF_LS_DOT;
      attr.fBoldLine = FALSE;
      attr.crLine = SystemColor(COLOR_GRAYTEXT);
      break;
  }

  attr.bAttr = TF_ATTR_INPUT;
  return attr;
}

std::shared_ptr<const config::Config> ReloadAndGetConfig() {
  // The config dialog runs in another process.  Reload here so that
  // GetAttributeInfo() can pick up newly saved values when TSF asks for
  // updated display attributes.
  config::ConfigHandler::Reload();
  return config::ConfigHandler::GetSharedConfig();
}

TF_DISPLAYATTRIBUTE CreateInputAttributeFromConfig() {
  TF_DISPLAYATTRIBUTE attr = kInputAttribute;

  const std::shared_ptr<const config::Config> config = ReloadAndGetConfig();
  if (config == nullptr) {
    return attr;
  }

  attr.crText =
      config->use_custom_preedit_text_color()
          ? CustomColor(config->preedit_text_color())
          : NoColor();

  attr.crBk =
      config->use_custom_preedit_background_color()
          ? CustomColor(config->preedit_background_color())
          : NoColor();

  attr.crLine =
      config->use_custom_preedit_underline_color()
          ? CustomColor(config->preedit_underline_color())
          : NoColor();

  ApplyGeckoDisplayCompatibilityBackground(&attr);
  return attr;
}

TF_DISPLAYATTRIBUTE CreateConvertedAttributeFromConfig() {
  TF_DISPLAYATTRIBUTE attr = kConvertedAttribute;

  const std::shared_ptr<const config::Config> config = ReloadAndGetConfig();
  if (config == nullptr) {
    return attr;
  }

  attr.crText =
      config->use_custom_preedit_target_text_color()
          ? CustomColor(config->preedit_target_text_color())
          : NoColor();

  attr.crBk =
      config->use_custom_preedit_target_background_color()
          ? CustomColor(config->preedit_target_background_color())
          : NoColor();

  attr.crLine =
      config->use_custom_preedit_target_underline_color()
          ? CustomColor(config->preedit_target_underline_color())
          : NoColor();

  ApplyGeckoDisplayCompatibilityBackground(&attr);
  return attr;
}

TF_DISPLAYATTRIBUTE CreateZenzLiveCorrectionAttributeFromConfig() {
  TF_DISPLAYATTRIBUTE attr = kConvertedAttribute;

  const std::shared_ptr<const config::Config> config = ReloadAndGetConfig();
  if (config == nullptr) {
    return attr;
  }

  attr.crText =
      config->use_custom_zenz_live_correction_text_color()
          ? CustomColor(config->zenz_live_correction_text_color())
          : (config->use_custom_preedit_target_text_color()
                 ? CustomColor(config->preedit_target_text_color())
                 : NoColor());

  attr.crBk =
      config->use_custom_zenz_live_correction_background_color()
          ? CustomColor(config->zenz_live_correction_background_color())
          : (config->use_custom_preedit_target_background_color()
                 ? CustomColor(config->preedit_target_background_color())
                 : NoColor());

  attr.crLine =
      config->use_custom_zenz_live_correction_underline_color()
          ? CustomColor(config->zenz_live_correction_underline_color())
          : (config->use_custom_preedit_target_underline_color()
                 ? CustomColor(config->preedit_target_underline_color())
                 : NoColor());

  ApplyGeckoDisplayCompatibilityBackground(&attr);
  return attr;
}

#ifdef GOOGLE_JAPANESE_INPUT_BUILD

// Clause presentation identities: [whole][alternate].
constexpr GUID kDisplayAttributeClauses[2][2] = {
    {
        {0x7606d148, 0xb445, 0x5538,
         {0xa2, 0x1d, 0x20, 0xf7, 0x3f, 0x42, 0xf8, 0xd6}},
        {0xd6a50643, 0xae07, 0x57a2,
         {0xb1, 0x75, 0xd2, 0x55, 0xa2, 0xe2, 0x66, 0xff}},
    },
    {
        {0x2e1b28c3, 0x16db, 0x5689,
         {0x99, 0xfb, 0xca, 0x7b, 0x58, 0xe5, 0x0f, 0x59}},
        {0x66547a77, 0x7d9c, 0x5832,
         {0x99, 0x69, 0x16, 0x8e, 0x8b, 0x3e, 0x6a, 0x74}},
    },
};

// {DDF5CDBA-C3FF-4BAF-B817-CC9210FAD27E}
constexpr GUID kDisplayAttributeInput = {
    0xddf5cdba,
    0xc3ff,
    0x4baf,
    {0xb8, 0x17, 0xcc, 0x92, 0x10, 0xfa, 0xd2, 0x7e}};

// {F829C8C0-0EBB-4D29-BD2F-E413A944B7E4}
constexpr GUID kDisplayAttributeConverted = {
    0xf829c8c0,
    0x0ebb,
    0x4d29,
    {0xbd, 0x2f, 0xe4, 0x13, 0xa9, 0x44, 0xb7, 0xe4}};

// {90D581F4-3D1A-411D-A11F-0ACA7CF9C783}
constexpr GUID kDisplayAttributeZenzLiveCorrection = {
    0x90d581f4,
    0x3d1a,
    0x411d,
    {0xa1, 0x1f, 0x0a, 0xca, 0x7c, 0xf9, 0xc7, 0x83}};

// {08E60AFF-F2EB-461D-A053-67C971B4D6CC}
constexpr GUID kDisplayAttributePendingRoman = {
    0x08e60aff,
    0xf2eb,
    0x461d,
    {0xa0, 0x53, 0x67, 0xc9, 0x71, 0xb4, 0xd6, 0xcc}};

#else  // GOOGLE_JAPANESE_INPUT_BUILD

// Mozkey IbG display attribute GUIDs.  Every one is fork-specific and must
// differ from upstream Mozkey's so both TIPs can be registered side by side.

// Clause presentation identities: [whole][alternate].  Each is the UUIDv5 of
// "tsf/display-attribute/clause/whole=<0|1>/alternate=<0|1>" in the namespace
// UUIDv5(URL, "https://github.com/kazormia296/mozkey-ibg").
constexpr GUID kDisplayAttributeClauses[2][2] = {
    {
        {0xb6171125, 0xd7a7, 0x5d68,
         {0x9a, 0x9c, 0xa3, 0x0d, 0x3f, 0xb4, 0xf1, 0x19}},
        {0xc8e79a97, 0xd67f, 0x5b0a,
         {0x87, 0xd2, 0xf3, 0x84, 0x83, 0x75, 0x9c, 0x07}},
    },
    {
        {0x6556a29b, 0x6e7b, 0x56f3,
         {0x80, 0x4b, 0x24, 0xbe, 0x44, 0xb9, 0x53, 0x72}},
        {0x376e56f8, 0x6c0d, 0x5295,
         {0x92, 0xc4, 0x71, 0x87, 0x10, 0xcf, 0x0e, 0x24}},
    },
};

// {1A677FDF-21DA-4577-8A18-E77B928CFD2D}
constexpr GUID kDisplayAttributeInput = {
    0x1a677fdf,
    0x21da,
    0x4577,
    {0x8a, 0x18, 0xe7, 0x7b, 0x92, 0x8c, 0xfd, 0x2d}};

// {57FDCD30-8BE0-46F9-B3E5-25BBB17DBB82}
constexpr GUID kDisplayAttributeConverted = {
    0x57fdcd30,
    0x8be0,
    0x46f9,
    {0xb3, 0xe5, 0x25, 0xbb, 0xb1, 0x7d, 0xbb, 0x82}};

// {7AF91EB2-4170-4EB8-A483-0BB29DC4D9B6}
constexpr GUID kDisplayAttributeZenzLiveCorrection = {
    0x7af91eb2,
    0x4170,
    0x4eb8,
    {0xa4, 0x83, 0x0b, 0xb2, 0x9d, 0xc4, 0xd9, 0xb6}};

// {390F880F-9BEB-4258-AAD8-023E5CAA4C35}
constexpr GUID kDisplayAttributePendingRoman = {
    0x390f880f,
    0x9beb,
    0x4258,
    {0xaa, 0xd8, 0x02, 0x3e, 0x5c, 0xaa, 0x4c, 0x35}};

#endif  // !GOOGLE_JAPANESE_INPUT_BUILD

}  // namespace

void SetPendingRomanDisplayAttributeSystemGray() {
  g_pending_roman_display_state.mode =
      PendingRomanDisplayMode::kSystemGrayText;
}

void SetGeckoDisplayCompatibilityBackground(
    const COLORREF background_color,
    const bool use_explicit_background) {
  g_gecko_display_compatibility_state.has_background = true;
  g_gecko_display_compatibility_state.use_explicit_background =
      use_explicit_background;
  g_gecko_display_compatibility_state.background_color =
      background_color;
}

void ClearGeckoDisplayCompatibilityBackground() {
  g_gecko_display_compatibility_state =
      GeckoDisplayCompatibilityState();
}

void ApplyGeckoDisplayCompatibilityBackground(
    TF_DISPLAYATTRIBUTE* attribute) {
  if (attribute == nullptr ||
      !g_gecko_display_compatibility_state.has_background ||
      !g_gecko_display_compatibility_state.use_explicit_background) {
    return;
  }
  if (attribute->crText.type != TF_CT_NONE &&
      attribute->crBk.type == TF_CT_NONE) {
    attribute->crBk = ColorRefColor(
        g_gecko_display_compatibility_state.background_color);
  }
}

void SetPendingRomanDisplayAttributeSampledColors(
    const COLORREF text_color, const COLORREF background_color,
    const bool use_explicit_background) {
  g_pending_roman_display_state.mode =
      PendingRomanDisplayMode::kSampledColors;
  g_pending_roman_display_state.text_color = text_color;
  g_pending_roman_display_state.background_color = background_color;
  g_pending_roman_display_state.use_explicit_background =
      use_explicit_background;
}

void SetPendingRomanDisplayAttributeCompatibilityFallback() {
  g_pending_roman_display_state.mode =
      PendingRomanDisplayMode::kCompatibilityFallback;
}

TipDisplayAttribute::TipDisplayAttribute(const GUID& guid,
                                         const TF_DISPLAYATTRIBUTE& attribute,
                                         const std::wstring_view description)
    : guid_(guid),
      description_(description),
      attribute_(attribute),
      original_attribute_(attribute) {}

STDMETHODIMP TipDisplayAttribute::GetGUID(GUID* absl_nullable guid) {
  return SaveToOutParam(guid_, guid);
}

STDMETHODIMP
TipDisplayAttribute::GetDescription(BSTR* absl_nullable description) {
  return SaveToOutParam(MakeUniqueBSTR(description_), description);
}

STDMETHODIMP
TipDisplayAttribute::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  return SaveToOutParam(attribute_, attribute);
}

STDMETHODIMP
TipDisplayAttribute::SetAttributeInfo(
    const TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  if (attribute == nullptr) {
    return E_INVALIDARG;
  }
  attribute_ = *attribute;
  return S_OK;
}

STDMETHODIMP TipDisplayAttribute::Reset() {
  attribute_ = original_attribute_;
  return S_OK;
}

TipDisplayAttributeInput::TipDisplayAttributeInput()
    : TipDisplayAttribute(kDisplayAttributeInput, kInputAttribute,
                          kInputDescription) {}

STDMETHODIMP TipDisplayAttributeInput::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  return SaveToOutParam(CreateInputAttributeFromConfig(), attribute);
}

const GUID& TipDisplayAttributeInput::guid() { return kDisplayAttributeInput; }

TipDisplayAttributeConverted::TipDisplayAttributeConverted()
    : TipDisplayAttribute(kDisplayAttributeConverted, kConvertedAttribute,
                          kConvertedDescription) {}

STDMETHODIMP TipDisplayAttributeConverted::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  return SaveToOutParam(CreateConvertedAttributeFromConfig(), attribute);
}

const GUID& TipDisplayAttributeConverted::guid() {
  return kDisplayAttributeConverted;
}

TipDisplayAttributeClause::TipDisplayAttributeClause(bool whole, bool alternate)
    : TipDisplayAttribute(guid(whole, alternate), kInputAttribute,
                          L"TextService Display Attribute Converted Clause"),
      whole_(whole) {}

STDMETHODIMP TipDisplayAttributeClause::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  TF_DISPLAYATTRIBUTE attr = whole_ ? CreateConvertedAttributeFromConfig()
                                    : CreateInputAttributeFromConfig();
  attr.lsStyle = TF_LS_SOLID;
  // Live preview is not a selected clause. Keep both clause styles thin.
  attr.fBoldLine = FALSE;
  attr.bAttr = TF_ATTR_CONVERTED;
  return SaveToOutParam(attr, attribute);
}

const GUID& TipDisplayAttributeClause::guid(bool whole, bool alternate) {
  return kDisplayAttributeClauses[whole][alternate];
}

TipDisplayAttributeZenzLiveCorrection::TipDisplayAttributeZenzLiveCorrection()
    : TipDisplayAttribute(kDisplayAttributeZenzLiveCorrection,
                          kConvertedAttribute,
                          kZenzLiveCorrectionDescription) {}

STDMETHODIMP TipDisplayAttributeZenzLiveCorrection::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  return SaveToOutParam(
      CreateZenzLiveCorrectionAttributeFromConfig(), attribute);
}

const GUID& TipDisplayAttributeZenzLiveCorrection::guid() {
  return kDisplayAttributeZenzLiveCorrection;
}

TipDisplayAttributePendingRoman::TipDisplayAttributePendingRoman()
    : TipDisplayAttribute(kDisplayAttributePendingRoman,
                          CreatePendingRomanAttribute(),
                          kPendingRomanDescription) {}

STDMETHODIMP TipDisplayAttributePendingRoman::GetAttributeInfo(
    TF_DISPLAYATTRIBUTE* absl_nullable attribute) {
  return SaveToOutParam(CreatePendingRomanAttribute(), attribute);
}

const GUID& TipDisplayAttributePendingRoman::guid() {
  return kDisplayAttributePendingRoman;
}

}  // namespace tsf
}  // namespace win32
}  // namespace mozc
