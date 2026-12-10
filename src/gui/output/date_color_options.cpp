#include "format_options.h"
#include "../../core/app_state.h"
#include "../../logic/formats/date_color_formats.h"
#include "../widgets.h"
#include "imgui.h"
#include <cstdio>
#include <string>

static const char DATE_TIME_RANGE_HELP[] =
    "Both ends are included and read as UTC, so every moment in the range\n"
    "is equally likely and no daylight-saving gap or repeated hour skews it.\n"
    "\n"
    "Type YYYY-MM-DD, optionally followed by HH:MM, HH:MM:SS or\n"
    "HH:MM:SS.mmm. A start without a time begins at 00:00; an end without\n"
    "a time covers that whole day. At Day resolution only the dates count.\n"
    "Years go from 0001 to 9999.\n"
    "\n"
    "Each item is one uniform draw over every step in the range, with the\n"
    "same rejection sampling as Integer Range.";

static const char COLOR_HELP[] =
    "Each color is 3 random bytes, red, green and blue from 0 to 255, so\n"
    "all 16,777,216 sRGB colors are equally likely.\n"
    "\n"
    "Hex, RGB and HSL write the same color three ways. HSL is rounded to\n"
    "whole degrees and percents, so some nearby colors share the same HSL\n"
    "text; the .bin export keeps the exact bytes.";

static const char DATE_TIME_WIDEST_TEXT[] = "0000-00-00 00:00:00.000";
static const CSPRNG::CivilDate EXAMPLE_DATE = {2024, 5, 17};
static constexpr uint64_t EXAMPLE_TIME_OF_DAY_MS = 49509123;
static const uint8_t EXAMPLE_COLOR[CSPRNG::COLOR_BYTE_COUNT] = {0x3F, 0xA2, 0xC4};
static constexpr float CHANNEL_MAX = 255.0f;

static std::string ExampleDateTime() {
  const CSPRNG::DateTimeRange range = CSPRNG::DateTimeRangeOf(g_state);
  const uint64_t step = CSPRNG::StepMilliseconds(range.resolution);
  const uint64_t exampleMs =
      CSPRNG::DaysSinceYearOne(EXAMPLE_DATE) * CSPRNG::MILLISECONDS_PER_DAY +
      EXAMPLE_TIME_OF_DAY_MS;
  return CSPRNG::FormatDateTime(exampleMs / step * step, range.resolution,
                                g_state.dateTimeStyle);
}

static bool DateTimeInput(const char *id, std::vector<char> &buffer) {
  ImGui::SetNextItemWidth(ImGui::CalcTextSize(DATE_TIME_WIDEST_TEXT).x +
                          ImGui::GetStyle().FramePadding.x * 2.0f);
  return ImGui::InputTextWithHint(id, "YYYY-MM-DD HH:MM:SS", buffer.data(), buffer.size());
}

static void RenderDateTimeStats() {
  BeginOptionRow("Per item:", false);
  const CSPRNG::DateTimeRange range = CSPRNG::DateTimeRangeOf(g_state);
  if (!range.error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", range.error.c_str());
    ImGui::PopStyleColor();
    return;
  }
  HighlightedStat(WithThousandsSeparators(range.stepCount),
                  range.stepCount == 1 ? "possible value" : "possible values");
  InlineDivider();
  char bitsText[32];
  snprintf(bitsText, sizeof(bitsText), "%.1f", CSPRNG::DateTimeBits(range));
  HighlightedStat(bitsText, "random bits");
}

bool RenderDateTimeOptions() {
  bool changed = false;
  BeginOptionRow("Range:");
  if (DateTimeInput("##DateTimeStart", g_state.dateTimeStart))
    changed = true;
  ImGui::SameLine();
  ImGui::TextUnformatted("to");
  ImGui::SameLine();
  if (DateTimeInput("##DateTimeEnd", g_state.dateTimeEnd))
    changed = true;
  ImGui::SameLine();
  ImGui::TextDisabled("(UTC)");
  HelpMarker(DATE_TIME_RANGE_HELP);

  BeginOptionRow("Resolution:");
  if (NamedCombo("##DateTimeResolution", g_state.dateTimeResolution,
                 CSPRNG::DateTimeResolutionName, DATE_TIME_RESOLUTION_COUNT))
    changed = true;

  BeginOptionRow("Style:");
  NamedCombo("##DateTimeStyle", g_state.dateTimeStyle, CSPRNG::DateTimeStyleName,
             DATE_TIME_STYLE_COUNT);
  ImGui::SameLine();
  ImGui::TextDisabled("(%s)", ExampleDateTime().c_str());

  RenderDateTimeStats();
  return changed;
}

bool RenderColorOptions() {
  BeginOptionRow("Notation:");
  NamedCombo("##ColorNotation", g_state.colorNotation, CSPRNG::ColorNotationName,
             COLOR_NOTATION_COUNT);
  if (g_state.colorNotation == COLOR_HEX) {
    ImGui::SameLine();
    ImGui::Checkbox("Uppercase", &g_state.colorUppercase);
  }
  ImGui::SameLine();
  const float swatchSide = ImGui::GetFrameHeight();
  ImGui::ColorButton("##ColorExample",
                     ImVec4(EXAMPLE_COLOR[0] / CHANNEL_MAX, EXAMPLE_COLOR[1] / CHANNEL_MAX,
                            EXAMPLE_COLOR[2] / CHANNEL_MAX, 1.0f),
                     ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                     ImVec2(swatchSide, swatchSide));
  ImGui::SameLine();
  ImGui::TextDisabled("(%s)", CSPRNG::ColorText(EXAMPLE_COLOR[0], EXAMPLE_COLOR[1],
                                                EXAMPLE_COLOR[2], g_state.colorNotation,
                                                g_state.colorUppercase)
                                  .c_str());

  BeginOptionRow("Color:", false);
  ImGui::TextColored(UiColor::LabelText, "sRGB, 8 bits per channel,");
  ImGui::SameLine(0.0f, 4.0f);
  HighlightedStat(std::to_string(CSPRNG::COLOR_RANDOM_BITS), "random bits");
  HelpMarker(COLOR_HELP);
  return false;
}
