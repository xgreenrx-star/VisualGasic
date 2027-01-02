#ifndef VG_DATE_CONTRACTS_H
#define VG_DATE_CONTRACTS_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace VGDate {

using godot::PackedStringArray;
using godot::String;
using godot::Variant;

struct DateTime {
    int year = 1899;
    int month = 12;
    int day = 30;
    int hour = 0;
    int minute = 0;
    int second = 0;
    bool has_date = false;
    bool has_time = false;
};

inline int64_t floor_div(int64_t a, int64_t b) {
    int64_t q = a / b;
    return q - (a % b < 0 ? 1 : 0);
}

inline int64_t floor_mod(int64_t a, int64_t b) {
    return a - floor_div(a, b) * b;
}

inline bool leap(int y) {
    return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
}

inline int month_days(int y, int m) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[m - 1] + (m == 2 && leap(y) ? 1 : 0);
}

inline bool valid(const DateTime &d) {
    return d.year >= 100 && d.year <= 9999 && d.month >= 1 && d.month <= 12 &&
            d.day >= 1 && d.day <= month_days(d.year, d.month) &&
            d.hour >= 0 && d.hour < 24 && d.minute >= 0 && d.minute < 60 &&
            d.second >= 0 && d.second < 60;
}

// Proleptic Gregorian days, relative to 1970-01-01.
inline int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int era = y / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned mp = static_cast<unsigned>(m + (m > 2 ? -3 : 9));
    const unsigned doy = (153 * mp + 2) / 5 + static_cast<unsigned>(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + doe - 719468;
}

inline bool civil_from_days(int64_t z, DateTime &d) {
    if (z < days_from_civil(100, 1, 1) || z > days_from_civil(9999, 12, 31)) return false;
    z += 719468;
    const int64_t era = floor_div(z, 146097);
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d.day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    d.month = static_cast<int>(mp) + (mp < 10 ? 3 : -9);
    d.year = y + (d.month <= 2);
    return true;
}

inline int64_t seconds(const DateTime &d) {
    return days_from_civil(d.year, d.month, d.day) * 86400 +
            d.hour * 3600 + d.minute * 60 + d.second;
}

inline bool from_seconds(int64_t value, DateTime &d) {
    const int64_t day = floor_div(value, 86400);
    const int time = static_cast<int>(floor_mod(value, 86400));
    if (!civil_from_days(day, d)) return false;
    d.hour = time / 3600;
    d.minute = (time / 60) % 60;
    d.second = time % 60;
    return true;
}

inline bool digits(const String &s, int &out) {
    if (s.is_empty() || s.length() > 6) return false;
    int n = 0;
    for (int i = 0; i < s.length(); ++i) {
        const char32_t c = s.unicode_at(i);
        if (c < '0' || c > '9') return false;
        n = n * 10 + static_cast<int>(c - '0');
    }
    out = n;
    return true;
}

inline int named_month(const String &text) {
    static const char *names[] = {"january", "february", "march", "april", "may", "june",
            "july", "august", "september", "october", "november", "december"};
    const String lower = text.to_lower();
    for (int i = 0; i < 12; ++i) {
        const String full = names[i];
        if (lower == full || lower == full.substr(0, 3)) return i + 1;
    }
    return 0;
}

inline bool parse_date(const String &text, DateTime &d) {
    const bool iso = text.contains("-");
    const PackedStringArray p = text.split(iso ? "-" : "/");
    if (p.size() != 3) return false;
    int a, b, c;
    if (iso && named_month(p[1]) != 0) {
        if (!digits(p[0], a) || !digits(p[2], c)) return false;
        d.day = a; d.month = named_month(p[1]); d.year = c;
        if (p[2].length() <= 2 && d.year < 100) d.year += d.year < 30 ? 2000 : 1900;
        d.has_date = true;
        return valid(d);
    }
    if (!digits(p[0], a) || !digits(p[1], b) || !digits(p[2], c)) return false;
    if (iso) {
        d.year = a; d.month = b; d.day = c;
    } else {
        d.month = a; d.day = b; d.year = c;
    }
    const String year_text = iso ? p[0] : p[2];
    if (year_text.length() <= 2 && d.year < 100) d.year += d.year < 30 ? 2000 : 1900;
    d.has_date = true;
    return valid(d);
}

inline bool parse_time(String text, DateTime &d) {
    text = text.strip_edges();
    String upper = text.to_upper();
    bool am = upper.ends_with("AM");
    bool pm = upper.ends_with("PM");
    if (am || pm) text = text.substr(0, text.length() - 2).strip_edges();
    PackedStringArray p = text.split(":");
    if (p.size() < 2 || p.size() > 3) return false;
    int h, m, s = 0;
    if (!digits(p[0], h) || !digits(p[1], m) || (p.size() == 3 && !digits(p[2], s))) return false;
    if (am || pm) {
        if (h < 1 || h > 12) return false;
        h = h % 12 + (pm ? 12 : 0);
    }
    d.hour = h; d.minute = m; d.second = s; d.has_time = true;
    return valid(d);
}

inline bool parse(const Variant &value, DateTime &d) {
    if (value.get_type() == Variant::INT || value.get_type() == Variant::FLOAT) {
        // Existing component functions interpret numeric values as Unix seconds.
        const double n = static_cast<double>(value);
        if (!std::isfinite(n) || n < static_cast<double>(days_from_civil(100, 1, 1) * 86400) ||
                n >= static_cast<double>((days_from_civil(9999, 12, 31) + 1) * 86400)) return false;
        d.has_date = d.has_time = true;
        return from_seconds(static_cast<int64_t>(n), d);
    }
    if (value.get_type() != Variant::STRING) return false;
    String text = String(value).strip_edges();
    if (text.is_empty()) return false;
    const int space = text.find(" ");
    const String first = space < 0 ? text : text.substr(0, space);
    if (first.contains("/") || first.contains("-")) {
        if (!parse_date(first, d)) return false;
        if (space >= 0) return parse_time(text.substr(space + 1), d);
        return true;
    }
    if (!first.contains(":")) {
        PackedStringArray words = text.split(" ", false);
        if (words.size() < 3 || words.size() > 5) return false;
        const int first_month = named_month(words[0]);
        const int second_month = named_month(words[1]);
        if (first_month == 0 && second_month == 0) return false;
        String day_text = first_month ? words[1] : words[0];
        if (day_text.ends_with(",")) day_text = day_text.substr(0, day_text.length() - 1);
        int day, year;
        if (!digits(day_text, day) || !digits(words[2], year)) return false;
        d.day = day;
        d.month = first_month ? first_month : second_month;
        d.year = words[2].length() <= 2 && year < 100 ? year + (year < 30 ? 2000 : 1900) : year;
        d.has_date = true;
        if (!valid(d)) return false;
        if (words.size() > 3) {
            String time_text = words[3];
            if (words.size() == 5) time_text += " " + words[4];
            return parse_time(time_text, d);
        }
        return true;
    }
    return parse_time(text, d);
}

inline String number(int value, int width = 0) {
    String s = String::num_int64(value);
    return width > 0 ? s.pad_zeros(width) : s;
}

inline String date_string(const DateTime &d) {
    return number(d.month) + "/" + number(d.day) + "/" + number(d.year);
}

inline String time_string(const DateTime &d, bool with_seconds = true) {
    int h = d.hour % 12;
    if (h == 0) h = 12;
    String out = number(h) + ":" + number(d.minute, 2);
    if (with_seconds) out += ":" + number(d.second, 2);
    return out + (d.hour < 12 ? " AM" : " PM");
}

inline String datetime_string(const DateTime &d) {
    if (!d.has_date) return time_string(d);
    return date_string(d) + (d.has_time ? " " + time_string(d) : String());
}

inline bool serial(int64_t y, int64_t m, int64_t day, DateTime &d) {
    if (y < -32768 || y > 32767 || m < -32768 || m > 32767 || day < -32768 || day > 32767) return false;
    if (y >= 0 && y <= 99) y += y < 30 ? 2000 : 1900;
    if (y < 0 || y > 10000) return false;
    const int64_t month_index = y * 12 + m - 1;
    y = floor_div(month_index, 12);
    m = floor_mod(month_index, 12) + 1;
    if (y < 100 || y > 9999) return false;
    if (!civil_from_days(days_from_civil(static_cast<int>(y), static_cast<int>(m), 1) + day - 1, d)) return false;
    d.has_date = true;
    return true;
}

inline bool time_serial(int64_t h, int64_t m, int64_t s, DateTime &d) {
    if (h < -32768 || h > 32767 || m < -32768 || m > 32767 || s < -32768 || s > 32767) return false;
    const int64_t offset = h * 3600 + m * 60 + s;
    d.has_date = offset < 0 || offset >= 86400;
    d.has_time = true;
    return from_seconds(seconds(d) + offset, d);
}

inline int weekday(const DateTime &d, int first = 1) {
    return static_cast<int>(floor_mod(days_from_civil(d.year, d.month, d.day) + 4 - (first - 1), 7)) + 1;
}

inline bool add(const String &interval, int64_t amount, DateTime &d) {
    if (amount < -400000000000LL || amount > 400000000000LL) return false;
    if (interval == "yyyy" || interval == "q" || interval == "m") {
        const int64_t months = interval == "yyyy" ? amount * 12 : interval == "q" ? amount * 3 : amount;
        const int64_t index = static_cast<int64_t>(d.year) * 12 + d.month - 1 + months;
        const int64_t y = floor_div(index, 12);
        if (y < 100 || y > 9999) return false;
        d.year = static_cast<int>(y);
        d.month = static_cast<int>(floor_mod(index, 12) + 1);
        d.day = std::min(d.day, month_days(d.year, d.month));
        if (months != 0) d.has_date = true;
        return true;
    }
    int64_t unit = 0;
    if (interval == "y" || interval == "d" || interval == "w") unit = 86400;
    else if (interval == "ww") unit = 604800;
    else if (interval == "h") unit = 3600;
    else if (interval == "n") unit = 60;
    else if (interval == "s") unit = 1;
    else return false;
    if (amount < -400000000000LL / unit || amount > 400000000000LL / unit) return false;
    const int64_t start_day = days_from_civil(d.year, d.month, d.day);
    if (!from_seconds(seconds(d) + amount * unit, d)) return false;
    if (interval == "h" || interval == "n" || interval == "s") d.has_time = true;
    if (!d.has_date && days_from_civil(d.year, d.month, d.day) != start_day) d.has_date = true;
    return true;
}

inline bool diff(const String &interval, const DateTime &a, const DateTime &b, int first, int64_t &result) {
    const int64_t da = days_from_civil(a.year, a.month, a.day);
    const int64_t db = days_from_civil(b.year, b.month, b.day);
    if (interval == "yyyy") result = b.year - a.year;
    else if (interval == "q") result = (b.year * 4 + (b.month - 1) / 3) - (a.year * 4 + (a.month - 1) / 3);
    else if (interval == "m") result = (b.year * 12 + b.month) - (a.year * 12 + a.month);
    else if (interval == "d" || interval == "y") result = db - da;
    else if (interval == "w") result = (db - da) / 7;
    else if (interval == "ww") result = floor_div(db - weekday(b, first) + 1, 7) - floor_div(da - weekday(a, first) + 1, 7);
    else if (interval == "h") result = floor_div(seconds(b), 3600) - floor_div(seconds(a), 3600);
    else if (interval == "n") result = floor_div(seconds(b), 60) - floor_div(seconds(a), 60);
    else if (interval == "s") result = seconds(b) - seconds(a);
    else return false;
    return true;
}

inline int first_week_start(int year, int first_day, int first_week) {
    DateTime jan;
    jan.year = year; jan.month = 1; jan.day = 1;
    const int offset = weekday(jan, first_day) - 1;
    if (first_week == 3) return offset == 0 ? 0 : 7 - offset;
    if (first_week == 2 && offset > 3) return 7 - offset;
    return -offset;
}

inline bool part(const String &interval, const DateTime &d, int first_day, int first_week, int64_t &out) {
    const int day_of_year = static_cast<int>(days_from_civil(d.year, d.month, d.day) - days_from_civil(d.year, 1, 1));
    if (interval == "yyyy") out = d.year;
    else if (interval == "q") out = (d.month - 1) / 3 + 1;
    else if (interval == "m") out = d.month;
    else if (interval == "y") out = day_of_year + 1;
    else if (interval == "d") out = d.day;
    else if (interval == "w") out = weekday(d, first_day);
    else if (interval == "ww") {
        int start = first_week_start(d.year, first_day, first_week);
        if (day_of_year < start) {
            if (d.year == 100) return false;
            int previous_days = leap(d.year - 1) ? 366 : 365;
            out = (previous_days + day_of_year - first_week_start(d.year - 1, first_day, first_week)) / 7 + 1;
        } else {
            out = (day_of_year - start) / 7 + 1;
        }
    } else if (interval == "h") out = d.hour;
    else if (interval == "n") out = d.minute;
    else if (interval == "s") out = d.second;
    else return false;
    return true;
}

inline const char *month_name(int m) {
    static const char *names[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    return names[m - 1];
}

inline const char *weekday_name(int w) {
    static const char *names[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    return names[w - 1];
}

inline String format(const DateTime &d, const String &pattern) {
    if (pattern.is_empty()) return datetime_string(d);
    if (pattern.nocasecmp_to("Short Date") == 0) return date_string(d);
    if (pattern.nocasecmp_to("Long Date") == 0) return String(month_name(d.month)) + " " + number(d.day) + ", " + number(d.year);
    if (pattern.nocasecmp_to("Short Time") == 0) return time_string(d, false);
    if (pattern.nocasecmp_to("Long Time") == 0) return time_string(d);
    const String lower = pattern.to_lower();
    const bool ampm = lower.contains("am/pm") || lower.contains("a/p");
    String out;
    bool after_hour = false;
    for (int i = 0; i < pattern.length();) {
        const char32_t c = lower.unicode_at(i);
        if (c == '"' || c == '\\') {
            if (c == '\\' && i + 1 < pattern.length()) out += pattern.substr(i + 1, 1), i += 2;
            else if (c == '"') {
                int end = pattern.find("\"", i + 1);
                if (end < 0) end = pattern.length();
                out += pattern.substr(i + 1, end - i - 1);
                i = end < pattern.length() ? end + 1 : end;
            } else { out += pattern.substr(i, 1); ++i; }
            continue;
        }
        if (lower.substr(i, 5) == "am/pm") {
            out += d.hour < 12 ? "AM" : "PM"; i += 5; continue;
        }
        if (lower.substr(i, 3) == "a/p") {
            out += d.hour < 12 ? "A" : "P"; i += 3; continue;
        }
        int count = 1;
        while (i + count < lower.length() && lower.unicode_at(i + count) == c) ++count;
        if (c == 'y') {
            if (count == 1) out += number(static_cast<int>(days_from_civil(d.year, d.month, d.day) - days_from_civil(d.year, 1, 1) + 1));
            else out += number(count >= 4 ? d.year : d.year % 100, count >= 4 ? 4 : 2);
        }
        else if (c == 'm') {
            if (after_hour && count <= 2) out += number(d.minute, count == 2 ? 2 : 0);
            else if (count >= 3) {
                String name = month_name(d.month);
                out += count == 3 ? name.substr(0, 3) : name;
            } else out += number(d.month, count == 2 ? 2 : 0);
            after_hour = false;
        } else if (c == 'd') {
            if (count >= 3) {
                String name = weekday_name(weekday(d));
                out += count == 3 ? name.substr(0, 3) : name;
            } else out += number(d.day, count == 2 ? 2 : 0);
            after_hour = false;
        } else if (c == 'h') {
            int h = ampm ? d.hour % 12 : d.hour;
            if (ampm && h == 0) h = 12;
            out += number(h, count >= 2 ? 2 : 0);
            after_hour = true;
        } else if (c == 'n') {
            out += number(d.minute, count >= 2 ? 2 : 0); after_hour = false;
        } else if (c == 's') {
            out += number(d.second, count >= 2 ? 2 : 0); after_hour = false;
        } else {
            out += pattern.substr(i, count);
            if (c != ':' && c != ' ') after_hour = false;
        }
        i += count;
    }
    return out;
}

} // namespace VGDate

#endif
