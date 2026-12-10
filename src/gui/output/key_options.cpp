#include "format_options.h"
#include "../../core/app_state.h"
#include "../../logic/formats/key_formats.h"
#include "../../logic/formats/raw_data_format.h"
#include "../widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cstring>
#include <string>

static const char RAW_BYTES_HELP[] =
    "For the raw bytes, use File > Export Output and pick Binary (.bin).\n"
    "With PEM, the binary file holds the DER encoding of the key.";

static std::string AlgorithmLabel(const CSPRNG::KeyAlgorithm &algorithm) {
  if (algorithm.HasCustomSize())
    return algorithm.name;
  return std::string(algorithm.name) + " (" + std::to_string(algorithm.byteCount) +
         " bytes)";
}

static float WidestAlgorithmLabel(const CSPRNG::KeyAlgorithmList &list) {
  float widest = 0.0f;
  for (int i = 0; i < list.count; i++)
    widest = std::max(widest,
                      ImGui::CalcTextSize(AlgorithmLabel(list.algorithms[i]).c_str()).x);
  return widest;
}

static bool RenderAlgorithmRow(int kind) {
  const CSPRNG::KeyAlgorithmList list = CSPRNG::KeyAlgorithmsOf(kind);
  const int selectedIndex = CSPRNG::SelectedKeyAlgorithmIndex(g_state);
  bool changed = false;

  BeginOptionRow("Algorithm:");
  ImGui::SetNextItemWidth(ComboWidthForText(WidestAlgorithmLabel(list)));
  if (ImGui::BeginCombo("##KeyAlgorithm",
                        AlgorithmLabel(list.algorithms[selectedIndex]).c_str(),
                        ImGuiComboFlags_HeightLargest)) {
    const char *previousGroup = nullptr;
    for (int i = 0; i < list.count; i++) {
      const CSPRNG::KeyAlgorithm &algorithm = list.algorithms[i];
      if (!previousGroup || strcmp(previousGroup, algorithm.group) != 0) {
        ImGui::SeparatorText(algorithm.group);
        previousGroup = algorithm.group;
      }
      const bool selected = (i == selectedIndex);
      ImGui::PushID(i);
      if (ImGui::Selectable(AlgorithmLabel(algorithm).c_str(), selected) && !selected) {
        g_state.keyAlgorithm[kind] = i;
        changed = true;
      }
      ImGui::PopID();
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  return changed;
}

static bool RenderSizeRow(int kind) {
  const CSPRNG::KeyAlgorithm &algorithm = CSPRNG::SelectedKeyAlgorithm(g_state);
  bool changed = false;

  BeginOptionRow("Size:", algorithm.HasCustomSize());
  if (algorithm.HasCustomSize()) {
    ImGui::SetNextItemWidth(230);
    if (ImGui::InputInt("##KeyCustomBytes", &g_state.keyCustomByteCount[kind]))
      changed = true;
    g_state.keyCustomByteCount[kind] =
        std::clamp(g_state.keyCustomByteCount[kind], AppConfig::KEY_MIN_CUSTOM_BYTES,
                   AppConfig::KEY_MAX_CUSTOM_BYTES);
    ImGui::SameLine();
    ImGui::TextUnformatted("bytes");
  } else {
    ImGui::TextColored(UiColor::Highlight, "%d bytes", algorithm.byteCount);
  }

  const int byteCount = CSPRNG::KeyByteCount(g_state);
  ImGui::SameLine();
  ImGui::TextDisabled("(%.0f random bits)", CSPRNG::KeyBits(algorithm, byteCount));
  return changed;
}

static void RenderAboutRow() {
  const CSPRNG::KeyAlgorithm &algorithm = CSPRNG::SelectedKeyAlgorithm(g_state);
  BeginOptionRow("About:", false);
  ImGui::TextWrapped("%s", algorithm.about);
  if (algorithm.warning) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", algorithm.warning);
    ImGui::PopStyleColor();
  }
}

static int RawEncodingOf(int keyEncoding) {
  switch (keyEncoding) {
  case KEY_ENCODING_BASE64:
    return CSPRNG::RAW_BASE64;
  case KEY_ENCODING_BASE64URL:
    return CSPRNG::RAW_BASE64URL;
  default:
    return CSPRNG::RAW_HEX;
  }
}

static void RenderEncodingHint(int encoding) {
  ImGui::SameLine();
  switch (encoding) {
  case KEY_ENCODING_JWK:
    ImGui::TextDisabled("(JSON Web Key, RFC 7517)");
    break;
  case KEY_ENCODING_PEM:
    ImGui::TextDisabled("(PKCS#8 PRIVATE KEY block, RFC 5208)");
    break;
  default: {
    const uint64_t bits = static_cast<uint64_t>(CSPRNG::KeyByteCount(g_state)) * 8;
    ImGui::TextDisabled(
        "(%llu characters)",
        (unsigned long long)CSPRNG::GetRawDataLayout(RawEncodingOf(encoding), bits)
            .characterCount);
    break;
  }
  }
}

static void RenderEncodingRow(int kind) {
  const CSPRNG::KeyAlgorithm &algorithm = CSPRNG::SelectedKeyAlgorithm(g_state);
  const int selectedEncoding = CSPRNG::SelectedKeyEncoding(g_state);

  float widest = 0.0f;
  for (int encoding = 0; encoding < KEY_ENCODING_COUNT; encoding++)
    widest = std::max(widest, ImGui::CalcTextSize(CSPRNG::KeyEncodingName(encoding)).x);

  BeginOptionRow("Encoding:");
  ImGui::SetNextItemWidth(ComboWidthForText(widest));
  if (ImGui::BeginCombo("##KeyEncoding", CSPRNG::KeyEncodingName(selectedEncoding))) {
    for (int encoding = 0; encoding < KEY_ENCODING_COUNT; encoding++) {
      if (!CSPRNG::KeyEncodingFits(kind, algorithm, encoding))
        continue;
      const bool selected = (encoding == selectedEncoding);
      if (ImGui::Selectable(CSPRNG::KeyEncodingName(encoding), selected))
        g_state.keyEncoding[kind] = encoding;
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }

  if (selectedEncoding == KEY_ENCODING_HEX) {
    ImGui::SameLine();
    ImGui::Checkbox("Uppercase", &g_state.keyHexUppercase);
  }
  RenderEncodingHint(selectedEncoding);
  HelpMarker(RAW_BYTES_HELP);
}

bool RenderKeyOptions() {
  const int kind = KeyKindOf(g_state.outputFormat);
  bool changed = RenderAlgorithmRow(kind);
  if (RenderSizeRow(kind))
    changed = true;
  RenderAboutRow();
  RenderEncodingRow(kind);
  return changed;
}
