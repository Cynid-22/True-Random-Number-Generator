#pragma once
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
#include "../core/app_state.h"

struct ItemSpan {
  size_t offset;
  size_t length;
};

template <typename ItemVisitor>
void ForEachJoinedItem(const char *text, size_t length,
                       const GeneratedOutputDetails &details,
                       ItemVisitor visitItem) {
  size_t itemStart = 0;
  for (size_t i = 0; i < details.joinedItemLengths.size(); i++) {
    const size_t itemLength = details.joinedItemLengths[i];
    if (itemStart > length || itemLength > length - itemStart)
      return;
    visitItem(i, text + itemStart, itemLength);
    itemStart += itemLength + details.joinedSeparatorLength;
  }
}

template <typename ItemVisitor>
void ForEachItem(const char *text, size_t length,
                 const GeneratedOutputDetails &details, ItemVisitor visitItem) {
  if (!details.joinedItemLengths.empty()) {
    ForEachJoinedItem(text, length, details, visitItem);
    return;
  }
  const bool numberedItems = details.numberedItems;
  size_t itemIndex = 0;
  size_t lineStart = 0;
  while (lineStart < length) {
    const char *lineEnd = static_cast<const char *>(
        memchr(text + lineStart, '\n', length - lineStart));
    const size_t lineLength =
        lineEnd ? static_cast<size_t>(lineEnd - (text + lineStart))
                : length - lineStart;
    const bool isBlankLineBetweenItems = lineLength == 0;

    if (!isBlankLineBetweenItems) {
      const char *item = text + lineStart;
      size_t itemLength = lineLength;
      if (numberedItems) {
        const std::string numberPrefix = std::to_string(itemIndex + 1) + ". ";
        if (itemLength >= numberPrefix.size() &&
            memcmp(item, numberPrefix.data(), numberPrefix.size()) == 0) {
          item += numberPrefix.size();
          itemLength -= numberPrefix.size();
        }
      }
      visitItem(itemIndex, item, itemLength);
      itemIndex++;
    }
    lineStart += lineLength + 1;
  }
}

inline std::vector<ItemSpan> ItemSpansOf(const char *text, size_t length,
                                         const GeneratedOutputDetails &details) {
  std::vector<ItemSpan> spans;
  ForEachItem(text, length, details,
              [&spans, text](size_t, const char *item, size_t itemLength) {
                spans.push_back({static_cast<size_t>(item - text), itemLength});
              });
  return spans;
}
