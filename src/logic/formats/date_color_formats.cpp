#include "date_color_formats.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace CSPRNG {

namespace {

constexpr uint64_t MILLISECONDS_PER_HOUR = 3600000;
constexpr uint64_t MILLISECONDS_PER_MINUTE = 60000;
constexpr uint64_t MILLISECONDS_PER_SECOND = 1000;
constexpr uint64_t DAYS_PER_400_YEARS = 146097;
constexpr uint64_t DAYS_PER_100_YEARS = 36524;
constexpr uint64_t DAYS_PER_4_YEARS = 1461;
constexpr uint64_t DAYS_PER_YEAR = 365;
constexpr uint64_t MAX_LEAP_CYCLE_STEPS = 3;
constexpr int MONTHS_PER_YEAR = 12;
constexpr int FEBRUARY = 2;
constexpr int DAYS_BEFORE_MONTH[MONTHS_PER_YEAR] = {0,   31,  59,  90,  120, 151,
                                                    181, 212, 243, 273, 304, 334};
constexpr int DAYS_IN_MONTH[MONTHS_PER_YEAR] = {31, 28, 31, 30, 31, 30,
                                                31, 31, 30, 31, 30, 31};
constexpr int LAST_HOUR = 23;
constexpr int LAST_MINUTE = 59;
constexpr int LAST_SECOND = 59;
constexpr int LAST_MILLISECOND = 999;
constexpr int YEAR_DIGITS = 4;
constexpr int FIELD_DIGITS = 2;
constexpr int FRACTION_DIGITS = 3;
constexpr size_t UINT64_BYTES = 8;

constexpr int CHANNEL_MAX = 255;
constexpr int PERCENT = 100;
constexpr int DEGREES_PER_SEXTANT = 60;
constexpr int SEXTANTS = 6;
constexpr int FULL_CIRCLE_DEGREES = 360;

constexpr const char *RESOLUTION_NAMES[DATE_TIME_RESOLUTION_COUNT] = {
    "Day", "Minute", "Second", "Millisecond"};
constexpr const char *STYLE_NAMES[DATE_TIME_STYLE_COUNT] = {"ISO 8601", "Date and time",
                                                            "Unix time"};
constexpr const char *NOTATION_NAMES[COLOR_NOTATION_COUNT] = {"Hex", "RGB", "HSL"};

constexpr char DATE_TIME_FORMAT_HELP[] =
    "use YYYY-MM-DD, optionally followed by HH:MM, HH:MM:SS or HH:MM:SS.mmm.";

class TextReader {
public:
  explicit TextReader(const std::string &text) : m_text(text) {}

  bool AtEnd() const { return m_position >= m_text.size(); }

  bool Accept(char expected) {
    if (AtEnd() || m_text[m_position] != expected)
      return false;
    m_position++;
    return true;
  }

  bool ReadDigits(int count, int &value) {
    value = 0;
    for (int i = 0; i < count; i++) {
      if (!NextIsDigit())
        return false;
      value = value * 10 + (m_text[m_position++] - '0');
    }
    return true;
  }

  int ReadUpToDigits(int maxCount, int &value) {
    value = 0;
    int count = 0;
    while (count < maxCount && NextIsDigit()) {
      value = value * 10 + (m_text[m_position++] - '0');
      count++;
    }
    return count;
  }

private:
  bool NextIsDigit() const {
    return !AtEnd() && m_text[m_position] >= '0' && m_text[m_position] <= '9';
  }

  const std::string &m_text;
  size_t m_position = 0;
};

std::string Trimmed(const std::string &text) {
  const size_t first = text.find_first_not_of(' ');
  if (first == std::string::npos)
    return std::string();
  const size_t last = text.find_last_not_of(' ');
  return text.substr(first, last - first + 1);
}

std::string BufferText(const std::vector<char> &buffer) {
  return std::string(buffer.data(), strnlen(buffer.data(), buffer.size()));
}

int DaysBeforeMonth(int year, int month) {
  return DAYS_BEFORE_MONTH[month - 1] + (month > FEBRUARY && IsLeapYear(year) ? 1 : 0);
}

int RoundedRatio(int numerator, int denominator) {
  return (2 * numerator + denominator) / (2 * denominator);
}

const char *NameAt(const char *const *names, int count, int index) {
  return index >= 0 && index < count ? names[index] : "";
}

}

bool IsLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int DaysInMonth(int year, int month) {
  if (month < 1 || month > MONTHS_PER_YEAR)
    return 0;
  return DAYS_IN_MONTH[month - 1] + (month == FEBRUARY && IsLeapYear(year) ? 1 : 0);
}

uint64_t DaysSinceYearOne(const CivilDate &date) {
  const uint64_t yearsBefore = static_cast<uint64_t>(date.year - 1);
  return yearsBefore * DAYS_PER_YEAR + yearsBefore / 4 - yearsBefore / 100 +
         yearsBefore / 400 + static_cast<uint64_t>(DaysBeforeMonth(date.year, date.month)) +
         static_cast<uint64_t>(date.day - 1);
}

CivilDate CivilDateOf(uint64_t daysSinceYearOne) {
  uint64_t days = daysSinceYearOne;
  const uint64_t fourHundreds = days / DAYS_PER_400_YEARS;
  days %= DAYS_PER_400_YEARS;
  const uint64_t hundreds = std::min(days / DAYS_PER_100_YEARS, MAX_LEAP_CYCLE_STEPS);
  days -= hundreds * DAYS_PER_100_YEARS;
  const uint64_t fours = days / DAYS_PER_4_YEARS;
  days %= DAYS_PER_4_YEARS;
  const uint64_t ones = std::min(days / DAYS_PER_YEAR, MAX_LEAP_CYCLE_STEPS);
  days -= ones * DAYS_PER_YEAR;

  CivilDate date;
  date.year = static_cast<int>(400 * fourHundreds + 100 * hundreds + 4 * fours + ones + 1);
  const int dayOfYear = static_cast<int>(days);
  date.month = 1;
  while (date.month < MONTHS_PER_YEAR && dayOfYear >= DaysBeforeMonth(date.year, date.month + 1))
    date.month++;
  date.day = dayOfYear - DaysBeforeMonth(date.year, date.month) + 1;
  return date;
}

uint64_t StepMilliseconds(int resolution) {
  switch (resolution) {
  case DATE_TIME_DAY:
    return MILLISECONDS_PER_DAY;
  case DATE_TIME_MINUTE:
    return MILLISECONDS_PER_MINUTE;
  case DATE_TIME_MILLISECOND:
    return 1;
  default:
    return MILLISECONDS_PER_SECOND;
  }
}

const char *DateTimeResolutionName(int resolution) {
  return NameAt(RESOLUTION_NAMES, DATE_TIME_RESOLUTION_COUNT, resolution);
}

const char *DateTimeStyleName(int style) {
  return NameAt(STYLE_NAMES, DATE_TIME_STYLE_COUNT, style);
}

const char *ColorNotationName(int notation) {
  return NameAt(NOTATION_NAMES, COLOR_NOTATION_COUNT, notation);
}

bool ParseDateTime(const std::string &text, bool fillToEndOfDay,
                   uint64_t &millisecondsSinceYearOne, std::string &error) {
  const std::string trimmed = Trimmed(text);
  TextReader reader(trimmed);
  CivilDate date;
  if (!reader.ReadDigits(YEAR_DIGITS, date.year) || !reader.Accept('-') ||
      !reader.ReadDigits(FIELD_DIGITS, date.month) || !reader.Accept('-') ||
      !reader.ReadDigits(FIELD_DIGITS, date.day)) {
    error = DATE_TIME_FORMAT_HELP;
    return false;
  }

  int hour = fillToEndOfDay ? LAST_HOUR : 0;
  int minute = fillToEndOfDay ? LAST_MINUTE : 0;
  int second = fillToEndOfDay ? LAST_SECOND : 0;
  int millisecond = fillToEndOfDay ? LAST_MILLISECOND : 0;
  if (reader.Accept('T') || reader.Accept(' ')) {
    if (!reader.ReadDigits(FIELD_DIGITS, hour) || !reader.Accept(':') ||
        !reader.ReadDigits(FIELD_DIGITS, minute)) {
      error = DATE_TIME_FORMAT_HELP;
      return false;
    }
    if (reader.Accept(':')) {
      if (!reader.ReadDigits(FIELD_DIGITS, second)) {
        error = DATE_TIME_FORMAT_HELP;
        return false;
      }
      if (reader.Accept('.')) {
        int digits = reader.ReadUpToDigits(FRACTION_DIGITS, millisecond);
        if (digits == 0) {
          error = DATE_TIME_FORMAT_HELP;
          return false;
        }
        for (; digits < FRACTION_DIGITS; digits++)
          millisecond *= 10;
      }
    }
  }
  reader.Accept('Z');
  if (!reader.AtEnd()) {
    error = DATE_TIME_FORMAT_HELP;
    return false;
  }

  if (date.year < MIN_YEAR) {
    error = "years go from 0001 to 9999.";
    return false;
  }
  if (date.day < 1 || date.day > DaysInMonth(date.year, date.month)) {
    char message[48];
    snprintf(message, sizeof(message), "there is no %04d-%02d-%02d.", date.year,
             date.month, date.day);
    error = message;
    return false;
  }
  if (hour > LAST_HOUR || minute > LAST_MINUTE || second > LAST_SECOND) {
    error = "hours go up to 23, minutes and seconds up to 59.";
    return false;
  }

  millisecondsSinceYearOne = DaysSinceYearOne(date) * MILLISECONDS_PER_DAY +
                             static_cast<uint64_t>(hour) * MILLISECONDS_PER_HOUR +
                             static_cast<uint64_t>(minute) * MILLISECONDS_PER_MINUTE +
                             static_cast<uint64_t>(second) * MILLISECONDS_PER_SECOND +
                             static_cast<uint64_t>(millisecond);
  return true;
}

DateTimeRange DateTimeRangeOf(const OutputSettings &settings) {
  DateTimeRange range;
  range.resolution =
      std::clamp(settings.dateTimeResolution, 0, DATE_TIME_RESOLUTION_COUNT - 1);

  uint64_t start = 0;
  uint64_t end = 0;
  std::string error;
  if (!ParseDateTime(BufferText(settings.dateTimeStart), false, start, error)) {
    range.error = "Start: " + error;
    return range;
  }
  if (!ParseDateTime(BufferText(settings.dateTimeEnd), true, end, error)) {
    range.error = "End: " + error;
    return range;
  }

  const uint64_t step = StepMilliseconds(range.resolution);
  const uint64_t firstStep =
      range.resolution == DATE_TIME_DAY ? start / step : (start + step - 1) / step;
  const uint64_t lastStep = end / step;
  if (lastStep < firstStep) {
    range.error = "The end comes before the start.";
    return range;
  }
  range.firstStep = firstStep;
  range.stepCount = lastStep - firstStep + 1;
  return range;
}

std::string DateTimeError(const OutputSettings &settings) {
  if (settings.outputFormat != FORMAT_DATE_TIME)
    return "";
  return DateTimeRangeOf(settings).error;
}

double DateTimeBits(const DateTimeRange &range) {
  return range.stepCount > 0 ? std::log2(static_cast<double>(range.stepCount)) : 0.0;
}

std::string FormatDateTime(uint64_t millisecondsSinceYearOne, int resolution, int style) {
  if (style == DATE_TIME_STYLE_UNIX) {
    const int64_t secondsSinceYearOne =
        static_cast<int64_t>(millisecondsSinceYearOne / MILLISECONDS_PER_SECOND);
    if (resolution == DATE_TIME_MILLISECOND)
      return std::to_string(static_cast<int64_t>(millisecondsSinceYearOne) -
                            SECONDS_FROM_YEAR_ONE_TO_UNIX_EPOCH *
                                static_cast<int64_t>(MILLISECONDS_PER_SECOND));
    return std::to_string(secondsSinceYearOne - SECONDS_FROM_YEAR_ONE_TO_UNIX_EPOCH);
  }

  const CivilDate date = CivilDateOf(millisecondsSinceYearOne / MILLISECONDS_PER_DAY);
  char text[48];
  snprintf(text, sizeof(text), "%04d-%02d-%02d", date.year, date.month, date.day);
  std::string result = text;
  if (resolution == DATE_TIME_DAY)
    return result;

  const uint64_t timeOfDay = millisecondsSinceYearOne % MILLISECONDS_PER_DAY;
  const unsigned hour = static_cast<unsigned>(timeOfDay / MILLISECONDS_PER_HOUR);
  const unsigned minute =
      static_cast<unsigned>(timeOfDay / MILLISECONDS_PER_MINUTE % (LAST_MINUTE + 1));
  const unsigned second =
      static_cast<unsigned>(timeOfDay / MILLISECONDS_PER_SECOND % (LAST_SECOND + 1));
  const unsigned millisecond = static_cast<unsigned>(timeOfDay % MILLISECONDS_PER_SECOND);

  result += style == DATE_TIME_STYLE_ISO ? 'T' : ' ';
  snprintf(text, sizeof(text), "%02u:%02u", hour, minute);
  result += text;
  if (resolution == DATE_TIME_SECOND || resolution == DATE_TIME_MILLISECOND) {
    snprintf(text, sizeof(text), ":%02u", second);
    result += text;
  }
  if (resolution == DATE_TIME_MILLISECOND) {
    snprintf(text, sizeof(text), ".%03u", millisecond);
    result += text;
  }
  if (style == DATE_TIME_STYLE_ISO)
    result += 'Z';
  return result;
}

std::vector<char> GenerateDateTime(UniformDraws &draws, const DateTimeRange &range,
                                   int style, std::vector<uint8_t> &binaryValue) {
  binaryValue.clear();
  if (range.stepCount == 0)
    throw std::invalid_argument("Date & Time: the range holds no date.");

  const uint64_t offset = draws.Below(range.stepCount);
  binaryValue.resize(UINT64_BYTES);
  for (size_t i = 0; i < UINT64_BYTES; i++)
    binaryValue[i] = static_cast<uint8_t>(offset >> (8 * i));

  const std::string text = FormatDateTime(
      (range.firstStep + offset) * StepMilliseconds(range.resolution), range.resolution,
      style);
  return std::vector<char>(text.begin(), text.end());
}

HslColor HslOf(uint8_t red, uint8_t green, uint8_t blue) {
  const int r = red;
  const int g = green;
  const int b = blue;
  const int largest = std::max({r, g, b});
  const int smallest = std::min({r, g, b});
  const int spread = largest - smallest;
  const int sum = largest + smallest;

  HslColor hsl;
  hsl.lightness = RoundedRatio(PERCENT * sum, 2 * CHANNEL_MAX);
  if (spread == 0)
    return hsl;
  hsl.saturation = RoundedRatio(PERCENT * spread, CHANNEL_MAX - std::abs(sum - CHANNEL_MAX));

  int sextantsTimesSpread = 0;
  if (largest == r)
    sextantsTimesSpread = g - b;
  else if (largest == g)
    sextantsTimesSpread = b - r + 2 * spread;
  else
    sextantsTimesSpread = r - g + 4 * spread;
  if (sextantsTimesSpread < 0)
    sextantsTimesSpread += SEXTANTS * spread;
  hsl.hue = RoundedRatio(DEGREES_PER_SEXTANT * sextantsTimesSpread, spread) %
            FULL_CIRCLE_DEGREES;
  return hsl;
}

std::string ColorText(uint8_t red, uint8_t green, uint8_t blue, int notation,
                      bool uppercase) {
  char text[48];
  switch (notation) {
  case COLOR_RGB:
    snprintf(text, sizeof(text), "rgb(%u, %u, %u)", static_cast<unsigned>(red),
             static_cast<unsigned>(green), static_cast<unsigned>(blue));
    break;
  case COLOR_HSL: {
    const HslColor hsl = HslOf(red, green, blue);
    snprintf(text, sizeof(text), "hsl(%d, %d%%, %d%%)", hsl.hue, hsl.saturation,
             hsl.lightness);
    break;
  }
  default:
    snprintf(text, sizeof(text), uppercase ? "#%02X%02X%02X" : "#%02x%02x%02x",
             static_cast<unsigned>(red), static_cast<unsigned>(green),
             static_cast<unsigned>(blue));
    break;
  }
  return text;
}

std::vector<char> GenerateColor(const std::vector<uint8_t> &randomBytes, int notation,
                                bool uppercase, std::vector<uint8_t> &binaryValue) {
  if (randomBytes.size() < COLOR_BYTE_COUNT)
    throw std::invalid_argument("Color: not enough random bytes.");
  binaryValue.assign(randomBytes.begin(), randomBytes.begin() + COLOR_BYTE_COUNT);
  const std::string text =
      ColorText(randomBytes[0], randomBytes[1], randomBytes[2], notation, uppercase);
  return std::vector<char>(text.begin(), text.end());
}

}
