#include "TimeUtil.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>

namespace sap {

namespace {

// Howard Hinnant's days_from_civil: number of days since 1970-01-01 for a
// proleptic Gregorian date. Pure integer arithmetic, works on every platform.
std::int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

void civilFromDays(std::int64_t z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y = static_cast<int>(yoe) + static_cast<int>(era * 400) + (m <= 2);
}

bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

unsigned daysInMonth(int y, unsigned m) {
    static const unsigned dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (m == 2 && isLeap(y)) ? 29 : dm[m - 1];
}

}  // namespace

Minutes parseIsoMinutes(const std::string& iso) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    char sep = 0;
    // %c consumes exactly one char: accepts 'T' or ' ' between date and time.
    int n = std::sscanf(iso.c_str(), "%4d-%2d-%2d%c%2d:%2d:%2d", &y, &mo, &d, &sep, &h, &mi, &s);
    if (n < 6 || (sep != 'T' && sep != ' '))
        throw std::invalid_argument("Invalid datetime '" + iso + "', expected YYYY-MM-DDTHH:MM");
    if (y < 1970 || y > 9999 || mo < 1 || mo > 12 || d < 1 ||
        d > static_cast<int>(daysInMonth(y, static_cast<unsigned>(mo))) || h < 0 || h > 23 ||
        mi < 0 || mi > 59 || s < 0 || s > 59)
        throw std::invalid_argument("Datetime field out of range: '" + iso + "'");
    std::int64_t days = daysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d));
    return days * 24 * 60 + h * 60 + mi;
}

std::string formatIsoMinutes(Minutes m) {
    std::int64_t days = m >= 0 ? m / 1440 : (m - 1439) / 1440;
    int rem = static_cast<int>(m - days * 1440);
    int y;
    unsigned mo, d;
    civilFromDays(days, y, mo, d);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02d:%02d", y, mo, d, rem / 60, rem % 60);
    return buf;
}

bool isValidIso(const std::string& iso) {
    try {
        parseIsoMinutes(iso);
        return true;
    } catch (...) {
        return false;
    }
}

Minutes nowMinutes() {
    std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    std::int64_t days = daysFromCivil(local.tm_year + 1900, static_cast<unsigned>(local.tm_mon + 1),
                                      static_cast<unsigned>(local.tm_mday));
    return days * 1440 + local.tm_hour * 60 + local.tm_min;
}

}  // namespace sap
