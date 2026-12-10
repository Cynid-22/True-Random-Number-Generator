#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "../../core/output_settings.h"
#include "uniform_draw.h"

namespace CSPRNG {

inline constexpr int MIN_YEAR = 1;
inline constexpr int MAX_YEAR = 9999;
inline constexpr uint64_t MILLISECONDS_PER_DAY = 86400000;
inline constexpr uint64_t DAYS_FROM_YEAR_ONE_TO_UNIX_EPOCH = 719162;
inline constexpr int64_t SECONDS_FROM_YEAR_ONE_TO_UNIX_EPOCH = 62135596800;
inline constexpr size_t COLOR_BYTE_COUNT = 3;
inline constexpr int COLOR_RANDOM_BITS = 24;

struct CivilDate {
  int year = MIN_YEAR;
  int month = 1;
  int day = 1;
};

struct DateTimeRange {
  uint64_t firstStep = 0;
  uint64_t stepCount = 0;
  int resolution = DATE_TIME_SECOND;
  std::string error;
};

struct HslColor {
  int hue = 0;
  int saturation = 0;
  int lightness = 0;
};

bool IsLeapYear(int year);
int DaysInMonth(int year, int month);
uint64_t DaysSinceYearOne(const CivilDate &date);
CivilDate CivilDateOf(uint64_t daysSinceYearOne);

uint64_t StepMilliseconds(int resolution);
const char *DateTimeResolutionName(int resolution);
const char *DateTimeStyleName(int style);

bool ParseDateTime(const std::string &text, bool fillToEndOfDay,
                   uint64_t &millisecondsSinceYearOne, std::string &error);
DateTimeRange DateTimeRangeOf(const OutputSettings &settings);
std::string DateTimeError(const OutputSettings &settings);
double DateTimeBits(const DateTimeRange &range);

std::string FormatDateTime(uint64_t millisecondsSinceYearOne, int resolution, int style);
std::vector<char> GenerateDateTime(UniformDraws &draws, const DateTimeRange &range,
                                   int style, std::vector<uint8_t> &binaryValue);

const char *ColorNotationName(int notation);
HslColor HslOf(uint8_t red, uint8_t green, uint8_t blue);
std::string ColorText(uint8_t red, uint8_t green, uint8_t blue, int notation,
                      bool uppercase);
std::vector<char> GenerateColor(const std::vector<uint8_t> &randomBytes, int notation,
                                bool uppercase, std::vector<uint8_t> &binaryValue);

}
