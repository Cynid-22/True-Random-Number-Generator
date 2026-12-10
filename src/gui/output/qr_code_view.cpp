#include "qr_code_view.h"
#include "../../core/app_state.h"
#include "../../logic/formats/qr_code.h"
#include "../../logic/output_items.h"
#include "../../platform/screen_capture.h"
#include "../widgets.h"
#include "generation_task.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

constexpr const char *QR_POPUP_TITLE = "QR Code";
constexpr float QR_MAX_SHARE_OF_WINDOW = 0.6f;
constexpr float QR_MIN_MODULE_PIXELS = 2.0f;
constexpr float QR_MAX_MODULE_PIXELS = 10.0f;
constexpr ImU32 QR_LIGHT_COLOR = IM_COL32(255, 255, 255, 255);
constexpr ImU32 QR_DARK_COLOR = IM_COL32(0, 0, 0, 255);

struct QrCodeViewState {
  bool openRequested = false;
  uint64_t outputRevision = 0;
  std::vector<ItemSpan> items;
  size_t itemIndex = 0;
  bool itemFits = false;
  QrCode::Symbol symbol;
};

QrCodeViewState s_view;

size_t OutputTextLength() {
  size_t length = g_state.generatedOutput.size();
  if (length > 0 && g_state.generatedOutput.back() == '\0')
    length--;
  return length;
}

void WipeSymbol() {
  Crypto::SecureClearVector(s_view.symbol.modules);
  s_view.symbol = QrCode::Symbol();
  s_view.itemFits = false;
}

void EncodeSelectedItem() {
  WipeSymbol();
  const ItemSpan &item = s_view.items[s_view.itemIndex];
  const auto *text = reinterpret_cast<const uint8_t *>(g_state.generatedOutput.data());
  s_view.itemFits = QrCode::Encode(text + item.offset, item.length, s_view.symbol);
}

bool StartView() {
  s_view.items =
      ItemSpansOf(g_state.generatedOutput.data(), OutputTextLength(),
                  g_state.generatedOutputDetails);
  if (s_view.items.empty())
    return false;
  s_view.itemIndex = 0;
  s_view.outputRevision = g_state.generatedOutputRevision;
  EncodeSelectedItem();
  return true;
}

bool ShouldCloseView() {
  return s_view.outputRevision != g_state.generatedOutputRevision ||
         s_view.items.empty() || !Platform::IsProtectedWindowInForeground() ||
         ImGui::IsKeyPressed(ImGuiKey_Escape);
}

void RenderItemPicker() {
  const size_t count = s_view.items.size();
  if (count < 2)
    return;
  ImGui::BeginDisabled(s_view.itemIndex == 0);
  if (ImGui::ArrowButton("##PreviousQrItem", ImGuiDir_Left)) {
    s_view.itemIndex--;
    EncodeSelectedItem();
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::Text("Item %s of %s", WithThousandsSeparators(s_view.itemIndex + 1).c_str(),
              WithThousandsSeparators(count).c_str());
  ImGui::SameLine();
  ImGui::BeginDisabled(s_view.itemIndex + 1 >= count);
  if (ImGui::ArrowButton("##NextQrItem", ImGuiDir_Right)) {
    s_view.itemIndex++;
    EncodeSelectedItem();
  }
  ImGui::EndDisabled();
}

float ModulePixels(int modulesAcross) {
  const ImVec2 window = ImGui::GetMainViewport()->Size;
  const float maxSide = std::min(window.x, window.y) * QR_MAX_SHARE_OF_WINDOW;
  return std::clamp(std::floor(maxSide / static_cast<float>(modulesAcross)),
                    QR_MIN_MODULE_PIXELS, QR_MAX_MODULE_PIXELS);
}

void DrawSymbol() {
  const QrCode::Symbol &symbol = s_view.symbol;
  const int modulesAcross = symbol.size + 2 * QrCode::QUIET_ZONE_MODULES;
  const float modulePixels = ModulePixels(modulesAcross);
  const float side = modulePixels * static_cast<float>(modulesAcross);

  const ImVec2 cursor = ImGui::GetCursorScreenPos();
  const ImVec2 origin(std::floor(cursor.x), std::floor(cursor.y));
  ImGui::Dummy(ImVec2(side, side));

  ImDrawList *drawList = ImGui::GetWindowDrawList();
  drawList->AddRectFilled(origin, ImVec2(origin.x + side, origin.y + side),
                          QR_LIGHT_COLOR);
  const float left = origin.x + modulePixels * QrCode::QUIET_ZONE_MODULES;
  const float top = origin.y + modulePixels * QrCode::QUIET_ZONE_MODULES;
  for (int y = 0; y < symbol.size; y++) {
    int x = 0;
    while (x < symbol.size) {
      if (!symbol.IsDark(x, y)) {
        x++;
        continue;
      }
      const int runStart = x;
      while (x < symbol.size && symbol.IsDark(x, y))
        x++;
      drawList->AddRectFilled(
          ImVec2(left + modulePixels * runStart, top + modulePixels * y),
          ImVec2(left + modulePixels * x, top + modulePixels * (y + 1)),
          QR_DARK_COLOR);
    }
  }
}

void RenderSymbolOrTooLong() {
  const size_t itemLength = s_view.items[s_view.itemIndex].length;
  if (!s_view.itemFits) {
    ImGui::TextColored(UiColor::Warning,
                       "This item is %s bytes; a QR code holds at most %s.",
                       WithThousandsSeparators(itemLength).c_str(),
                       WithThousandsSeparators(QrCode::MaxByteCapacity()).c_str());
    return;
  }
  DrawSymbol();
  ImGui::TextColored(UiColor::DimText,
                     "Version %d (%d x %d), error correction %s, %s bytes",
                     s_view.symbol.version, s_view.symbol.size, s_view.symbol.size,
                     QrCode::ErrorCorrectionName(s_view.symbol.errorCorrection),
                     WithThousandsSeparators(itemLength).c_str());
}

void RenderCaptureWarning() {
  if (g_state.screenCaptureBlocked)
    return;
  ImGui::TextColored(UiColor::Warning,
                     g_state.allowScreenCapture
                         ? "Screen capture is allowed, so screenshots and screen "
                           "sharing can record this code."
                         : "Windows refused to hide TRNG from screen capture, so "
                           "screenshots can record this code.");
}

void WipeView() {
  WipeSymbol();
  s_view.items.clear();
  s_view.itemIndex = 0;
}

}

bool CanShowQrCode() {
  return !g_state.generatedOutput.empty() &&
         !g_state.generatedOutputDetails.type.empty() &&
         !g_state.hasOneTimePadResult() && !IsGenerationRunning();
}

void RequestQrCodeView() { s_view.openRequested = true; }

void RenderQrCodeView() {
  if (s_view.openRequested) {
    s_view.openRequested = false;
    if (CanShowQrCode() && StartView())
      ImGui::OpenPopup(QR_POPUP_TITLE);
  }

  if (!ImGui::BeginPopupModal(QR_POPUP_TITLE, nullptr,
                              ImGuiWindowFlags_AlwaysAutoResize |
                                  ImGuiWindowFlags_NoSavedSettings)) {
    if (!s_view.items.empty())
      WipeView();
    return;
  }

  if (ShouldCloseView()) {
    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    WipeView();
    return;
  }

  RenderItemPicker();
  RenderSymbolOrTooLong();
  RenderCaptureWarning();
  ImGui::TextColored(UiColor::DimText,
                     "Closes when you switch away from TRNG or minimize it.");
  if (ImGui::Button("Close", ImVec2(80, 0))) {
    ImGui::CloseCurrentPopup();
    WipeView();
  }
  ImGui::EndPopup();
}

void WipeQrCodeView() {
  s_view.openRequested = false;
  WipeView();
}
