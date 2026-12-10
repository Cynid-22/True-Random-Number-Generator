#include "../../core/app_state.h"
#include "../../logic/formats/card_formats.h"
#include "../../logic/formats/character_minimums.h"
#include "../../logic/formats/date_color_formats.h"
#include "../../logic/formats/dice_formats.h"
#include "../../logic/formats/identifier_formats.h"
#include "../../logic/formats/one_time_pad_format.h"
#include "../../logic/list_input.h"
#include "../../logic/logic.h"
#include "../../logic/output_items.h"
#include "../../logic/word_lists.h"
#include "../../platform/unicode_path.h"
#include "../gui.h"
#include "../widgets.h"
#include "generation_task.h"
#include "one_time_pad_result.h"
#include "qr_code_view.h"
#include "imgui.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

static const int OUTPUT_BOX_MIN_LINES = 6;
static const float RESULT_BUTTON_MIN_WIDTH = 80.0f;
static const char QR_CODE_BUTTON_LABEL[] = "QR Code";
static constexpr float SWATCH_WIDTH_IN_LINES = 3.0f;
static constexpr float SWATCH_EXTRA_HEIGHT_IN_LINES = 0.35f;
static constexpr float SWATCH_ROW_GAP_IN_LINES = 0.5f;
static constexpr float SWATCH_TEXT_GAP_IN_LINES = 1.0f;
static constexpr ImVec4 SWATCH_BORDER(0.45f, 0.45f, 0.45f, 1.0f);

static void RenderGeneratedOutputMode() {
  const std::string &mode = g_state.generatedOutputDetails.securityMode;
  if (mode.empty())
    return;
  const bool isTrueRandom =
      mode == CSPRNG::ModeName(CSPRNG::GenerationMode::TrueRandom);
  InlineDivider();
  ImGui::TextColored(UiColor::LabelText, "Made in");
  ImGui::SameLine();
  ImGui::TextColored(isTrueRandom ? UiColor::StatusActive : UiColor::Warning,
                     "%s", mode.c_str());
  ImGui::SetItemTooltip("The mode that made the output shown below.\n"
                        "Next output, at the top, is the mode the next "
                        "generation will use.");
}

static void RenderOutputHeader() {
  ImGui::Spacing();
  ImGui::AlignTextToFramePadding();
  ImGui::Text("Generated Output:");
  ImGui::SameLine();
  ImGui::TextColored(UiColor::DimText, "(Result is NOT logged)");
  RenderGeneratedOutputMode();

  ImGui::SameLine();
  float availableWidth = ImGui::GetContentRegionAvail().x;
  float labelWidth = ImGui::CalcTextSize("Truncate display (Prevent UI Lag)").x;
  float boxAndPaddingWidth =
      ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
  float checkboxWidth = labelWidth + boxAndPaddingWidth;
  if (availableWidth > checkboxWidth) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                         (availableWidth - checkboxWidth));
  }
  ImGui::Checkbox("Truncate display (Prevent UI Lag)",
                  &g_state.truncateOutputView);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip(
        "Limits visual rendering in the box below to the first 500 and last "
        "500 characters to prevent UI freezing.\nCopy/Export will still "
        "retrieve the FULL generated output intact.");
  }
}

static const std::vector<ItemSpan> &ColorLinesOf(const char *text, size_t length) {
  static std::vector<ItemSpan> s_lines;
  static uint64_t s_revision = 0;
  static const char *s_text = nullptr;
  static size_t s_length = 0;
  if (s_revision == g_state.generatedOutputRevision && s_text == text && s_length == length)
    return s_lines;
  s_lines.clear();
  size_t lineStart = 0;
  while (lineStart < length) {
    const char *lineEnd =
        static_cast<const char *>(memchr(text + lineStart, '\n', length - lineStart));
    const size_t lineLength =
        lineEnd ? static_cast<size_t>(lineEnd - (text + lineStart)) : length - lineStart;
    if (lineLength > 0)
      s_lines.push_back({lineStart, lineLength});
    lineStart += lineLength + 1;
  }
  s_revision = g_state.generatedOutputRevision;
  s_text = text;
  s_length = length;
  return s_lines;
}

static bool RenderColorOutputWithSwatches(const char *text, size_t length) {
  if (g_state.generatedOutputDetails.format != FORMAT_COLOR)
    return false;
  const std::vector<ItemSpan> &lines = ColorLinesOf(text, length);
  const std::vector<uint8_t> &colorBytes = g_state.generatedBinaryOutput;
  if (lines.empty() || colorBytes.size() != lines.size() * CSPRNG::COLOR_BYTE_COUNT)
    return false;

  ImGui::PushFont(OutputFont(), 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
  const float lineHeight = ImGui::GetTextLineHeight();
  const ImVec2 swatchSize(lineHeight * SWATCH_WIDTH_IN_LINES,
                          lineHeight * (1.0f + SWATCH_EXTRA_HEIGHT_IN_LINES));
  const float rowHeight = swatchSize.y + lineHeight * SWATCH_ROW_GAP_IN_LINES;
  const float textOffsetX = swatchSize.x + lineHeight * SWATCH_TEXT_GAP_IN_LINES;
  const float textOffsetY = (swatchSize.y - lineHeight) * 0.5f;
  const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
  const ImU32 borderColor = ImGui::GetColorU32(SWATCH_BORDER);
  ImDrawList *drawList = ImGui::GetWindowDrawList();

  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(lines.size()), rowHeight);
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
      const size_t index = static_cast<size_t>(row);
      const uint8_t *rgb = colorBytes.data() + index * CSPRNG::COLOR_BYTE_COUNT;
      const ImVec2 rowStart = ImGui::GetCursorScreenPos();
      const ImVec2 swatchEnd(rowStart.x + swatchSize.x, rowStart.y + swatchSize.y);
      drawList->AddRectFilled(rowStart, swatchEnd, IM_COL32(rgb[0], rgb[1], rgb[2], 255));
      drawList->AddRect(rowStart, swatchEnd, borderColor);
      const char *lineText = text + lines[index].offset;
      drawList->AddText(ImVec2(rowStart.x + textOffsetX, rowStart.y + textOffsetY), textColor,
                        lineText, lineText + lines[index].length);
      ImGui::Dummy(ImVec2(textOffsetX + ImGui::CalcTextSize(lineText,
                                                            lineText + lines[index].length).x,
                          rowHeight));
    }
  }
  clipper.End();
  ImGui::PopStyleVar();
  ImGui::PopFont();
  return true;
}

static void RenderOutputText() {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.10f, 0.10f, 1.00f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
  const float footerHeight = ImGui::GetTextLineHeightWithSpacing();
  const float boxHeight =
      std::max(ImGui::GetContentRegionAvail().y - footerHeight,
               ImGui::GetTextLineHeightWithSpacing() * OUTPUT_BOX_MIN_LINES);
  if (ImGui::BeginChild("##OutputChild", ImVec2(-1, boxHeight), true)) {
    if (g_state.hasOneTimePadResult()) {
      RenderOneTimePadResult();
    } else if (!g_state.generatedOutput.empty()) {
      size_t length = g_state.generatedOutput.size();
      if (g_state.generatedOutput.back() == '\0')
        length--;
      if (!RenderColorOutputWithSwatches(g_state.generatedOutput.data(), length))
        RenderTruncatableText(g_state.generatedOutput.data(), length,
                              g_state.truncateOutputView);
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

static void RenderEntropyWarning(bool hasMinimumEntropy, bool canUseTruePath) {
  if (!hasMinimumEntropy) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.2f, 0.2f, 1.0f));
    ImGui::Text("BLOCKED: Collect at least %.0f bits before generating.",
                AppConfig::MINIMUM_ENTROPY_BITS);
    ImGui::PopStyleColor();
    ImGui::Spacing();
  } else if (!canUseTruePath) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::Text("WARNING: The next output will be PSEUDO-RANDOM: the true random "
                "reserve doesn't cover it. Collect more for TRUE RANDOM.");
    ImGui::PopStyleColor();
    ImGui::Spacing();
  }
}

static void RenderGenerationProgress() {
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                        ImVec4(0.8f, 0.3f, 0.3f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                        ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
  if (ImGui::Button("Cancel", ImVec2(100, 0))) {
    g_state.cancelGenerationRequested = true;
  }
  ImGui::PopStyleColor(3);

  ImGui::SameLine();
  if (g_state.cancelGenerationRequested) {
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                       "Cancelling generation, please wait... ");
  } else {
    ImGui::TextColored(UiColor::InProgress,
                       "Generation in progress, please wait... ");
  }
  ImGui::SameLine();
  ImGui::Text("%s", CurrentSpinnerFrame());
}

static const char *FindOneTimePadInputError() {
  if (g_state.oneTimePadInputMode == ONE_TIME_PAD_TEXT_INPUT &&
      g_state.oneTimePadMessage[0] == '\0')
    return "Enter a message first.";

  if (g_state.oneTimePadInputMode != ONE_TIME_PAD_FILE_INPUT)
    return nullptr;
  const char *path = g_state.oneTimePadFilePath.data();
  if (path[0] == '\0')
    return "Browse for a file first.";
  Platform::FileStamp currentStamp;
  if (!Platform::FileStampOf(path, currentStamp))
    return "Failed to open the input file.";
  const Platform::FileStamp selectedStamp{g_state.oneTimePadFileSize,
                                          g_state.oneTimePadFileLastWriteTime};
  if (currentStamp != selectedStamp)
    return CSPRNG::ONE_TIME_PAD_FILE_CHANGED_ERROR;
  if (currentStamp.size == 0)
    return "The selected file is empty.";
  return nullptr;
}

static std::string FindErrorPreventingGeneration(bool canUseTruePath) {
  if (g_state.outputFormat == FORMAT_RANDOM_CHARACTERS) {
    const std::string rulesError =
        CSPRNG::CharacterRulesError(CSPRNG::CharacterRulesOf(g_state));
    if (!rulesError.empty())
      return rulesError;
  }

  if (g_state.outputFormat == FORMAT_PASSPHRASE) {
    const WordLists::WordList &wordList =
        WordLists::Get(g_state.passphraseWordList);
    if (!wordList.IsUsable())
      return wordList.loadError;
  }

  if (IsListFormat(g_state.outputFormat))
    return CSPRNG::ListInputError(g_state);

  if (g_state.outputFormat == FORMAT_DICE)
    return CSPRNG::DiceNotationError(g_state);

  if (g_state.outputFormat == FORMAT_DEAL_CARDS)
    return CSPRNG::CardDealError(g_state);

  if (g_state.outputFormat == FORMAT_NANOID)
    return CSPRNG::NanoIdError(g_state);

  if (g_state.outputFormat == FORMAT_DATE_TIME)
    return CSPRNG::DateTimeError(g_state);

  if (g_state.outputFormat != FORMAT_ONE_TIME_PAD)
    return "";
  if (const char *inputError = FindOneTimePadInputError())
    return inputError;
  if (!canUseTruePath)
    return "One-Time Pad requires TRUE RANDOM mode.\n"
           "Collect more entropy until the true random reserve bar reaches "
           "100%.\n"
           "Each pad uses up the reserve bits it draws; they never count "
           "again.";
  return "";
}

static void RenderGenerateButton(bool hasMinimumEntropy, bool canUseTruePath) {
  const bool canGenerate = hasMinimumEntropy && !g_state.selfTestFailed;
  if (!canGenerate)
    ImGui::BeginDisabled();

  if (ImGui::Button("Generate", ImVec2(100, 0))) {
    const std::string error = FindErrorPreventingGeneration(canUseTruePath);
    if (!error.empty()) {
      ShowOutputText("[ERROR] " + error);
    } else {
      StartGeneration();
    }
  }
  if (g_state.selfTestFailed &&
      ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("Generating is turned off: the cryptographic self-test "
                      "failed at launch.");

  if (!canGenerate)
    ImGui::EndDisabled();
}

static void RenderCopyAndClearButtons() {
  const bool hasOutput = !g_state.generatedOutput.empty();
  if (!hasOutput)
    ImGui::BeginDisabled();
  if (ImGui::Button("Copy", ImVec2(80, 0))) {
    size_t length = g_state.generatedOutput.size();
    if (length > 0 && g_state.generatedOutput.back() == '\0')
      length--;
    CopySecretText(g_state.generatedOutput.data(), length);
  }
  RenderSecretCopyTooltip();
  if (!hasOutput)
    ImGui::EndDisabled();

  ImGui::SameLine();

  const bool canShowQrCode = CanShowQrCode();
  if (!canShowQrCode)
    ImGui::BeginDisabled();
  const float qrCodeButtonWidth =
      std::max(RESULT_BUTTON_MIN_WIDTH,
               ImGui::CalcTextSize(QR_CODE_BUTTON_LABEL).x +
                   ImGui::GetStyle().FramePadding.x * 2);
  if (ImGui::Button(QR_CODE_BUTTON_LABEL, ImVec2(qrCodeButtonWidth, 0)))
    RequestQrCodeView();
  ImGui::SetItemTooltip("Show an item as a QR code to scan with a phone, "
                        "without the clipboard.");
  if (!canShowQrCode)
    ImGui::EndDisabled();

  ImGui::SameLine();

  const bool canClear = (hasOutput || g_state.hasOneTimePadResult()) &&
                        !IsGenerationRunning();
  if (!canClear)
    ImGui::BeginDisabled();
  if (ImGui::Button("Clear", ImVec2(80, 0))) {
    g_state.wipeGeneratedOutput();
    g_state.wipeOneTimePadResult();
    g_state.generatedAtText = "";
    g_state.generationTimeText = "";

    WipeInputTextBufferKeepingItsSize(g_state.oneTimePadMessage);
    WipeTextInputBuffers();
    UpdateTargetEntropy();
  }
  if (!canClear)
    ImGui::EndDisabled();

  if (!g_state.generationTimeText.empty()) {
    ImGui::SameLine();
    ImGui::TextColored(UiColor::DimText, "Took %s",
                       g_state.generationTimeText.c_str());
  }
}

static void RenderOutputFooter() {
  ImGui::TextColored(
      UiColor::DimText,
      "Note: The current time and a generation counter are mixed into every "
      "generation for uniqueness.");
}

void RenderOutputSection() {
  bool hasMinimumEntropy = g_state.hasMinimumEntropy();
  bool canUseTruePath = g_state.canUseTruePath();

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  if (IsGenerationRunning())
    RenderGenerationProgress();
  else
    RenderGenerateButton(hasMinimumEntropy, canUseTruePath);

  ImGui::SameLine();

  RenderCopyAndClearButtons();

  RenderEntropyWarning(hasMinimumEntropy, canUseTruePath);

  RenderOutputHeader();
  RenderOutputText();
  RenderOutputFooter();
  RenderQrCodeView();
}
