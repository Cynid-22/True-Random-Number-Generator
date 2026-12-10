#pragma once
#include "card_formats.h"
#include "key_formats.h"

namespace CSPRNG {

inline bool ItemsSpanLines(const OutputSettings &settings) {
  return KeyItemsSpanLines(settings) || CardItemsSpanLines(settings);
}

}
