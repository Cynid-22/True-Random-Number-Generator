#include "test_framework.h"
#include "test_data.h"
#include "../src/core/app_state.h"
#include "../src/logic/formats/date_color_formats.h"
#include "../src/logic/logic.h"
#include "../src/logic/output_export.h"
#include "../src/logic/output_generator.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using CSPRNG::CivilDate;
using CSPRNG::DateTimeRange;
using CSPRNG::GenerationResult;
using CSPRNG::UniformDraws;
using Tests::MICROPHONE_ONLY;
using Tests::TextOf;

namespace {

constexpr uint64_t LAST_DAY_INDEX = 3652058;

uint64_t MillisecondsOf(int year, int month, int day, int hour = 0, int minute = 0,
                        int second = 0, int millisecond = 0) {
    return CSPRNG::DaysSinceYearOne({year, month, day}) * CSPRNG::MILLISECONDS_PER_DAY +
           static_cast<uint64_t>(hour) * 3600000 + static_cast<uint64_t>(minute) * 60000 +
           static_cast<uint64_t>(second) * 1000 + static_cast<uint64_t>(millisecond);
}

void SetText(std::vector<char>& buffer, const std::string& text) {
    std::fill(buffer.begin(), buffer.end(), '\0');
    std::copy(text.begin(), text.end(), buffer.begin());
}

DateTimeRange RangeOf(const std::string& start, const std::string& end, int resolution) {
    OutputSettings settings;
    SetText(settings.dateTimeStart, start);
    SetText(settings.dateTimeEnd, end);
    settings.dateTimeResolution = resolution;
    return CSPRNG::DateTimeRangeOf(settings);
}

bool Parses(const std::string& text, bool fillToEndOfDay, uint64_t expected) {
    uint64_t value = 0;
    std::string error;
    return CSPRNG::ParseDateTime(text, fillToEndOfDay, value, error) && value == expected;
}

std::string ParseError(const std::string& text) {
    uint64_t value = 0;
    std::string error;
    CSPRNG::ParseDateTime(text, false, value, error);
    return error;
}

bool SameDate(const CivilDate& a, const CivilDate& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

std::string OutputText(const GenerationResult& result) {
    return std::string(result.output.begin(),
                       std::find(result.output.begin(), result.output.end(), '\0'));
}

}

TEST(CalendarMatchesKnownDates) {
    CHECK_EQ(CSPRNG::DaysSinceYearOne({1, 1, 1}), uint64_t(0));
    CHECK_EQ(CSPRNG::DaysSinceYearOne({1970, 1, 1}), CSPRNG::DAYS_FROM_YEAR_ONE_TO_UNIX_EPOCH);
    CHECK_EQ(CSPRNG::DaysSinceYearOne({2000, 2, 29}), uint64_t(730178));
    CHECK_EQ(CSPRNG::DaysSinceYearOne({2100, 3, 1}), uint64_t(766703));
    CHECK_EQ(CSPRNG::DaysSinceYearOne({9999, 12, 31}), LAST_DAY_INDEX);
    CHECK(CSPRNG::IsLeapYear(2000));
    CHECK(CSPRNG::IsLeapYear(2024));
    CHECK(!CSPRNG::IsLeapYear(1900));
    CHECK(!CSPRNG::IsLeapYear(2100));
    CHECK_EQ(CSPRNG::DaysInMonth(2023, 2), 28);
    CHECK_EQ(CSPRNG::DaysInMonth(2024, 2), 29);
    CHECK_EQ(CSPRNG::DaysInMonth(2024, 13), 0);
}

TEST(CalendarRoundTripsEveryDay) {
    size_t mismatches = 0;
    CivilDate previous = CSPRNG::CivilDateOf(0);
    CHECK(SameDate(previous, CivilDate{1, 1, 1}));
    for (uint64_t day = 1; day <= LAST_DAY_INDEX; day++) {
        const CivilDate date = CSPRNG::CivilDateOf(day);
        const bool nextDay =
            (date.year == previous.year && date.month == previous.month &&
             date.day == previous.day + 1) ||
            (date.year == previous.year && date.month == previous.month + 1 && date.day == 1 &&
             previous.day == CSPRNG::DaysInMonth(previous.year, previous.month)) ||
            (date.year == previous.year + 1 && date.month == 1 && date.day == 1 &&
             previous.month == 12 && previous.day == 31);
        if (!nextDay || CSPRNG::DaysSinceYearOne(date) != day)
            mismatches++;
        previous = date;
    }
    CHECK_EQ(mismatches, size_t(0));
    CHECK(SameDate(previous, CivilDate{9999, 12, 31}));
}

TEST(DateTimeTextIsParsed) {
    CHECK(Parses("2024-05-17", false, MillisecondsOf(2024, 5, 17)));
    CHECK(Parses("2024-05-17", true, MillisecondsOf(2024, 5, 17, 23, 59, 59, 999)));
    CHECK(Parses(" 2024-05-17 13:45 ", false, MillisecondsOf(2024, 5, 17, 13, 45)));
    CHECK(Parses("2024-05-17T13:45", true, MillisecondsOf(2024, 5, 17, 13, 45, 59, 999)));
    CHECK(Parses("2024-05-17T13:45:09Z", true, MillisecondsOf(2024, 5, 17, 13, 45, 9, 999)));
    CHECK(Parses("2024-05-17 13:45:09.123", false, MillisecondsOf(2024, 5, 17, 13, 45, 9, 123)));
    CHECK(Parses("2024-05-17 13:45:09.5", true, MillisecondsOf(2024, 5, 17, 13, 45, 9, 500)));

    const std::string formatHelp = ParseError("2024-5-17");
    CHECK(!formatHelp.empty());
    CHECK_EQ(ParseError("2024-05-17 13"), formatHelp);
    CHECK_EQ(ParseError("2024-05-17 13:45:09."), formatHelp);
    CHECK_EQ(ParseError("2024-05-17x"), formatHelp);
    CHECK_EQ(ParseError(""), formatHelp);
    CHECK_EQ(ParseError("0000-01-01"), std::string("years go from 0001 to 9999."));
    CHECK_EQ(ParseError("2023-02-29"), std::string("there is no 2023-02-29."));
    CHECK_EQ(ParseError("2024-13-01"), std::string("there is no 2024-13-01."));
    CHECK(!ParseError("2024-05-17 24:00").empty());
    CHECK(!ParseError("2024-05-17 12:60").empty());
    CHECK(ParseError("2024-02-29").empty());
}

TEST(DateTimeRangesCountTheirSteps) {
    CHECK_EQ(RangeOf("2024-01-01", "2024-12-31", DATE_TIME_DAY).stepCount, uint64_t(366));
    CHECK_EQ(RangeOf("2023-01-01 18:00", "2023-12-31 06:00", DATE_TIME_DAY).stepCount,
             uint64_t(365));
    CHECK_EQ(RangeOf("2024-05-17", "2024-05-17", DATE_TIME_SECOND).stepCount, uint64_t(86400));
    CHECK_EQ(RangeOf("2024-05-17 10:00:00.001", "2024-05-17 10:00:02", DATE_TIME_SECOND).stepCount,
             uint64_t(2));
    CHECK_EQ(RangeOf("0001-01-01", "9999-12-31", DATE_TIME_MILLISECOND).stepCount,
             uint64_t(315537897600000));
    CHECK_EQ(RangeOf("2024-05-17 10:00", "2024-05-17 10:00", DATE_TIME_MINUTE).stepCount,
             uint64_t(1));

    const DateTimeRange reversed = RangeOf("2024-05-18", "2024-05-17", DATE_TIME_DAY);
    CHECK_EQ(reversed.error, std::string("The end comes before the start."));
    CHECK_EQ(reversed.stepCount, uint64_t(0));
    CHECK_EQ(RangeOf("2024-05-17 10:00:00.500", "2024-05-17 10:00:00.900", DATE_TIME_SECOND).error,
             std::string("The end comes before the start."));
    CHECK_EQ(RangeOf("2023-02-29", "2024-01-01", DATE_TIME_DAY).error,
             std::string("Start: there is no 2023-02-29."));
    CHECK_EQ(RangeOf("2024-01-01", "soon", DATE_TIME_DAY).error.substr(0, 5), std::string("End: "));
    CHECK(std::fabs(CSPRNG::DateTimeBits(RangeOf("2024-01-01", "2024-12-31", DATE_TIME_DAY)) -
                    std::log2(366.0)) < 1e-9);
}

TEST(DateTimesAreFormattedInEveryStyle) {
    const uint64_t moment = MillisecondsOf(2024, 5, 17, 13, 45, 9, 123);
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_DAY, DATE_TIME_STYLE_ISO),
             std::string("2024-05-17"));
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_MINUTE, DATE_TIME_STYLE_ISO),
             std::string("2024-05-17T13:45Z"));
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_SECOND, DATE_TIME_STYLE_ISO),
             std::string("2024-05-17T13:45:09Z"));
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_MILLISECOND, DATE_TIME_STYLE_SPACED),
             std::string("2024-05-17 13:45:09.123"));
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_SECOND, DATE_TIME_STYLE_UNIX),
             std::string("1715953509"));
    CHECK_EQ(CSPRNG::FormatDateTime(moment, DATE_TIME_MILLISECOND, DATE_TIME_STYLE_UNIX),
             std::string("1715953509123"));
    CHECK_EQ(CSPRNG::FormatDateTime(MillisecondsOf(1970, 1, 1), DATE_TIME_SECOND,
                                    DATE_TIME_STYLE_UNIX),
             std::string("0"));
    CHECK_EQ(CSPRNG::FormatDateTime(MillisecondsOf(1969, 12, 31, 23, 59, 59), DATE_TIME_SECOND,
                                    DATE_TIME_STYLE_UNIX),
             std::string("-1"));
    CHECK_EQ(CSPRNG::FormatDateTime(0, DATE_TIME_SECOND, DATE_TIME_STYLE_UNIX),
             std::string("-62135596800"));
    CHECK_EQ(CSPRNG::FormatDateTime(MillisecondsOf(9999, 12, 31, 23, 59, 59, 999),
                                    DATE_TIME_MILLISECOND, DATE_TIME_STYLE_UNIX),
             std::string("253402300799999"));
}

TEST(DateTimesMatchKnownDraws) {
    const DateTimeRange days = RangeOf("2024-01-01", "2024-12-31", DATE_TIME_DAY);
    const std::vector<uint8_t> bytes = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    std::vector<uint8_t> binaryValue;
    UniformDraws draws(bytes);
    CHECK_EQ(TextOf(CSPRNG::GenerateDateTime(draws, days, DATE_TIME_STYLE_ISO, binaryValue)),
             std::string("2024-08-31"));
    CHECK(binaryValue == std::vector<uint8_t>({243, 0, 0, 0, 0, 0, 0, 0}));

    std::vector<uint8_t> rejectedFirst(8, 0);
    rejectedFirst.insert(rejectedFirst.end(), bytes.begin(), bytes.end());
    UniformDraws retried(rejectedFirst);
    CHECK_EQ(TextOf(CSPRNG::GenerateDateTime(retried, days, DATE_TIME_STYLE_ISO, binaryValue)),
             std::string("2024-08-31"));

    const DateTimeRange seconds =
        RangeOf("2024-05-17 13:00", "2024-05-17 13:59:59", DATE_TIME_SECOND);
    const std::vector<uint8_t> secondBytes = {0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10};
    UniformDraws secondDraws(secondBytes);
    CHECK_EQ(TextOf(CSPRNG::GenerateDateTime(secondDraws, seconds, DATE_TIME_STYLE_SPACED,
                                             binaryValue)),
             std::string("2024-05-17 13:12:00"));

    UniformDraws noDraws(bytes);
    CHECK_THROWS(CSPRNG::GenerateDateTime(noDraws, DateTimeRange{}, DATE_TIME_STYLE_ISO,
                                          binaryValue));
}

TEST(ColorsAreWrittenInEveryNotation) {
    CHECK_EQ(CSPRNG::ColorText(63, 162, 196, COLOR_HEX, false), std::string("#3fa2c4"));
    CHECK_EQ(CSPRNG::ColorText(63, 162, 196, COLOR_HEX, true), std::string("#3FA2C4"));
    CHECK_EQ(CSPRNG::ColorText(63, 162, 196, COLOR_RGB, false), std::string("rgb(63, 162, 196)"));
    CHECK_EQ(CSPRNG::ColorText(63, 162, 196, COLOR_HSL, false), std::string("hsl(195, 53%, 51%)"));

    const struct {
        uint8_t r, g, b;
        int hue, saturation, lightness;
    } cases[] = {
        {255, 0, 0, 0, 100, 50},     {0, 255, 0, 120, 100, 50},  {0, 0, 255, 240, 100, 50},
        {255, 255, 255, 0, 0, 100},  {0, 0, 0, 0, 0, 0},         {128, 128, 128, 0, 0, 50},
        {18, 52, 86, 210, 65, 20},   {250, 250, 210, 60, 80, 90}, {255, 0, 255, 300, 100, 50},
        {1, 2, 3, 210, 50, 1},       {200, 100, 50, 20, 60, 49},
    };
    for (const auto& c : cases) {
        const CSPRNG::HslColor hsl = CSPRNG::HslOf(c.r, c.g, c.b);
        CHECK_EQ(hsl.hue, c.hue);
        CHECK_EQ(hsl.saturation, c.saturation);
        CHECK_EQ(hsl.lightness, c.lightness);
    }

    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GenerateColor({0x12, 0x34, 0x56, 0x78}, COLOR_RGB, false,
                                          binaryValue)),
             std::string("rgb(18, 52, 86)"));
    CHECK(binaryValue == std::vector<uint8_t>({0x12, 0x34, 0x56}));
    CHECK_THROWS(CSPRNG::GenerateColor({0x12, 0x34}, COLOR_HEX, false, binaryValue));
}

TEST(DatesAndColorsGenerateEndToEnd) {
    g_state.entropyPool.SecureWipe();
    g_state.entropyPool.AddDataPoints(
        Tests::SamplePoints(Entropy::EntropySource::Microphone, Tests::FIRST_FULL_CREDIT_SEED, 0,
                            Entropy::STARTUP_SAMPLE_COUNT),
        MICROPHONE_ONLY);

    OutputSettings dates;
    dates.outputFormat = FORMAT_DATE_TIME;
    SetText(dates.dateTimeStart, "2024-02-28");
    SetText(dates.dateTimeEnd, "2024-03-01");
    dates.dateTimeResolution = DATE_TIME_DAY;
    dates.outputQuantity = 50;
    const GenerationResult dateResult = CSPRNG::GenerateOutput(MICROPHONE_ONLY, dates);
    CHECK(dateResult.success);
    const std::string dateText = OutputText(dateResult);
    size_t outside = 0;
    size_t lines = 0;
    for (size_t start = 0; start <= dateText.size(); lines++) {
        const size_t end = std::min(dateText.find('\n', start), dateText.size());
        const std::string line = dateText.substr(start, end - start);
        if (line != "2024-02-28" && line != "2024-02-29" && line != "2024-03-01")
            outside++;
        start = end + 1;
    }
    CHECK_EQ(lines, size_t(50));
    CHECK_EQ(outside, size_t(0));
    CHECK_EQ(dateResult.binaryOutput.size(), size_t(50 * 8));

    SetText(dates.dateTimeEnd, "2024-02-27");
    const GenerationResult reversed = CSPRNG::GenerateOutput(MICROPHONE_ONLY, dates);
    CHECK(!reversed.success);
    CHECK_EQ(reversed.errorMessage, std::string("The end comes before the start."));
    CHECK(reversed.output.empty());

    OutputSettings colors;
    colors.outputFormat = FORMAT_COLOR;
    colors.colorUppercase = true;
    colors.outputQuantity = 20;
    const GenerationResult colorResult = CSPRNG::GenerateOutput(MICROPHONE_ONLY, colors);
    CHECK(colorResult.success);
    const std::string colorText = OutputText(colorResult);
    CHECK_EQ(colorText.size(), size_t(20 * 7 + 19));
    CHECK(colorText.find_first_not_of("#0123456789ABCDEF\n") == std::string::npos);
    CHECK_EQ(colorResult.binaryOutput.size(), size_t(20 * 3));
}

TEST(DateAndColorEntropyAndExports) {
    const OutputSettings defaults;
    const auto exportedSettings = []() {
        std::string exported;
        for (const OutputSetting& setting : CaptureOutputSettings())
            exported += setting.name + "=" + setting.value + ";";
        return exported;
    };

    g_state.outputFormat = FORMAT_DATE_TIME;
    g_state.outputQuantity = 30;
    SetText(g_state.dateTimeStart, "2024-01-01");
    SetText(g_state.dateTimeEnd, "2024-12-31");
    g_state.dateTimeResolution = DATE_TIME_SECOND;
    CHECK(std::fabs(CalculateRequiredEntropy() - 30 * std::log2(366.0 * 86400.0)) < 0.01);
    CHECK_EQ(exportedSettings(),
             std::string("quantity=30;start=2024-01-01;end=2024-12-31;timeZone=UTC;"
                         "resolution=Second;style=ISO 8601;"));

    g_state.outputFormat = FORMAT_COLOR;
    g_state.outputQuantity = 30;
    CHECK(std::fabs(CalculateRequiredEntropy() - 720.0) < 0.01);
    CHECK_EQ(exportedSettings(), std::string("quantity=30;notation=Hex;uppercase=false;"));
    g_state.colorNotation = COLOR_HSL;
    CHECK_EQ(exportedSettings(), std::string("quantity=30;notation=HSL;"));

    g_state.outputFormat = FORMAT_DECIMAL;
    g_state.outputQuantity = 1;
    g_state.colorNotation = defaults.colorNotation;
    g_state.dateTimeResolution = defaults.dateTimeResolution;
    g_state.dateTimeStart = defaults.dateTimeStart;
    g_state.dateTimeEnd = defaults.dateTimeEnd;
}
