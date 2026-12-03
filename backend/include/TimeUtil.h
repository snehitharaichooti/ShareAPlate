#pragma once
// ---------------------------------------------------------------------------
// TimeUtil — portable date/time handling without <ctime> time-zone quirks.
//
// All times in ShareAPlate are stored as ISO-8601 local strings
// "YYYY-MM-DDTHH:MM" (seconds optional) and converted internally to
// "minutes since 1970-01-01 00:00" so we can subtract them as integers.
// No time zone is applied: every timestamp in the system is the same
// local clock (e.g. IST), so differences are always correct.
// ---------------------------------------------------------------------------
#include <cstdint>
#include <string>

namespace sap {

using Minutes = std::int64_t;

// Parses "YYYY-MM-DDTHH:MM" or "YYYY-MM-DD HH:MM[:SS]".
// Throws std::invalid_argument on malformed input or out-of-range fields.
Minutes parseIsoMinutes(const std::string& iso);

// Inverse of parseIsoMinutes -> "YYYY-MM-DDTHH:MM".
std::string formatIsoMinutes(Minutes m);

// True if the string parses successfully.
bool isValidIso(const std::string& iso);

// Current local wall-clock time in minutes (uses the machine's local time).
Minutes nowMinutes();

}  // namespace sap
