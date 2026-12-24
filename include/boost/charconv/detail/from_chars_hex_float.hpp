// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt

#ifndef BOOST_CHARCONV_DETAIL_FROM_CHARS_HEX_FLOAT_HPP
#define BOOST_CHARCONV_DETAIL_FROM_CHARS_HEX_FLOAT_HPP

#include <boost/charconv/detail/config.hpp>
#include <boost/charconv/detail/from_chars_result.hpp>
#include <system_error>
#include <type_traits>
#include <limits>
#include <cstdint>
#include <cstring>

// Reading chars_format::hex floating-point text: [-]hexdigits[.hexdigits][(p|P)[+|-]digits]
//
// The significand is base 16 and the exponent is a power of 2 written in decimal.
// The text is scanned into a 128 bit window of significant bits plus a sticky flag
// for every nonzero digit that does not fit, so rounding to any target of up to 113
// bits is exact: round to nearest, ties to even, with correct subnormals.

namespace boost { namespace charconv { namespace detail {

namespace hex_float {

enum class kind
{
    finite,     // q * 2^exp2 is the correctly rounded value
    zero,       // the text is exactly zero
    underflow,  // nonzero, but rounds to zero
    overflow    // rounds to infinity
};

struct scan_result
{
    bool sign;
    bool zero;
    bool sticky;            // nonzero digits were dropped below the window
    std::uint64_t high;     // significant bits, normalized so that bit 127 is set
    std::uint64_t low;
    std::int64_t exponent;  // the value is in [2^exponent, 2^(exponent + 1))
    const char* end;
};

struct round_result
{
    kind result;
    std::uint64_t high;     // significand q, at most 113 bits
    std::uint64_t low;
    std::int64_t exp2;      // value = q * 2^exp2
};

inline int digit_value(char c) noexcept
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    else if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    else if (c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }

    return -1;
}

inline int count_leading_zeros(std::uint64_t v) noexcept
{
    if (v == 0U)
    {
        return 64;
    }

    int n {};
    if ((v >> 32) == 0U)
    {
        n += 32;
        v <<= 32;
    }
    if ((v >> 48) == 0U)
    {
        n += 16;
        v <<= 16;
    }
    if ((v >> 56) == 0U)
    {
        n += 8;
        v <<= 8;
    }
    if ((v >> 60) == 0U)
    {
        n += 4;
        v <<= 4;
    }
    if ((v >> 62) == 0U)
    {
        n += 2;
        v <<= 2;
    }
    if ((v >> 63) == 0U)
    {
        n += 1;
    }

    return n;
}

// Text beginning with inf or nan is not hex float notation and keeps its own handling
inline bool starts_nonfinite(const char* first, const char* last) noexcept
{
    if (first >= last)
    {
        return false;
    }

    if (*first == '-')
    {
        ++first;
    }

    return first != last && (*first == 'i' || *first == 'I' || *first == 'n' || *first == 'N');
}

// Accumulates up to 32 significant hex digits (128 bits) and tracks what is dropped
struct accumulator
{
    std::uint64_t high {};
    std::uint64_t low {};
    std::int64_t adjust {};     // value = (high:low) * 2^adjust
    int digits {};
    bool nonzero {};
    bool sticky {};

    void add(const int d, const bool fractional) noexcept
    {
        if (!nonzero)
        {
            if (d == 0)
            {
                // A zero before the first significant digit only moves the radix point
                if (fractional)
                {
                    adjust -= 4;
                }
                return;
            }

            nonzero = true;
        }

        if (digits < 32)
        {
            high = (high << 4) | (low >> 60);
            low = (low << 4) | static_cast<std::uint64_t>(d);
            ++digits;
            if (fractional)
            {
                adjust -= 4;
            }
        }
        else
        {
            // Beyond the window: only the sticky information (and the scale of an integer digit) remains
            if (d != 0)
            {
                sticky = true;
            }
            if (!fractional)
            {
                adjust += 4;
            }
        }
    }
};

// Scans the text. Returns invalid_argument (nothing consumed) or errc() with s filled in.
// A malformed exponent (e.g. 1.8p or 1.8p+) is not consumed, like the decimal path.
inline std::errc scan(const char* first, const char* last, scan_result& s) noexcept
{
    s.sign = false;
    s.zero = false;
    s.sticky = false;
    s.high = 0U;
    s.low = 0U;
    s.exponent = 0;
    s.end = first;

    const char* next {first};
    if (first >= last)
    {
        return std::errc::invalid_argument;
    }

    if (*next == '-')
    {
        s.sign = true;
        ++next;
    }

    accumulator acc {};
    bool any_digit {false};

    while (next != last && digit_value(*next) >= 0)
    {
        acc.add(digit_value(*next), false);
        any_digit = true;
        ++next;
    }

    if (next != last && *next == '.')
    {
        ++next;
        while (next != last && digit_value(*next) >= 0)
        {
            acc.add(digit_value(*next), true);
            any_digit = true;
            ++next;
        }
    }

    if (!any_digit)
    {
        return std::errc::invalid_argument;
    }

    // The exponent is saturated so that any number of digits can be consumed
    const char* end {next};
    std::int64_t exp_value {};
    if (next != last && (*next == 'p' || *next == 'P'))
    {
        const char* p {next + 1};
        bool negative {false};
        if (p != last && (*p == '+' || *p == '-'))
        {
            negative = *p == '-';
            ++p;
        }

        if (p != last && *p >= '0' && *p <= '9')
        {
            constexpr std::int64_t exp_limit {INT64_C(1000000000000)};
            while (p != last && *p >= '0' && *p <= '9')
            {
                if (exp_value < exp_limit)
                {
                    exp_value = exp_value * 10 + (*p - '0');
                }
                ++p;
            }

            end = p;
            if (negative)
            {
                exp_value = -exp_value;
            }
        }
    }

    s.end = end;

    if (!acc.nonzero)
    {
        s.zero = true;
        return std::errc();
    }

    // Normalize so that bit 127 is set
    const int shift {acc.high != 0U ? count_leading_zeros(acc.high) : 64 + count_leading_zeros(acc.low)};
    if (shift >= 64)
    {
        acc.high = acc.low << (shift - 64);
        acc.low = 0U;
    }
    else if (shift > 0)
    {
        acc.high = (acc.high << shift) | (acc.low >> (64 - shift));
        acc.low <<= shift;
    }

    s.high = acc.high;
    s.low = acc.low;
    s.sticky = acc.sticky;
    s.exponent = acc.adjust + exp_value + 127 - shift;

    return std::errc();
}

// Rounds to a target with `digits` significand bits and the given minimum and maximum
// exponents (of a value written as 1.xxx * 2^e). Round to nearest, ties to even.
inline round_result round(const scan_result& s, const int digits, const std::int64_t min_exp, const std::int64_t max_exp) noexcept
{
    round_result r {kind::finite, 0U, 0U, 0};

    if (s.zero)
    {
        r.result = kind::zero;
        return r;
    }

    const std::int64_t e {s.exponent};
    if (e > max_exp)
    {
        r.result = kind::overflow;
        return r;
    }

    // Subnormals have fewer bits: the number kept is digits - (min_exp - e)
    std::int64_t keep {digits};
    if (e < min_exp)
    {
        keep -= min_exp - e;
    }

    if (keep < 0)
    {
        r.result = kind::underflow;
        return r;
    }

    // q = the leading `keep` bits (keep <= 113, so every shift below is less than 128)
    std::uint64_t q_high {};
    std::uint64_t q_low {};
    if (keep > 0)
    {
        const int right {static_cast<int>(128 - keep)};
        if (right >= 64)
        {
            q_low = s.high >> (right - 64);
        }
        else
        {
            q_high = s.high >> right;
            q_low = (s.high << (64 - right)) | (s.low >> right);
        }
    }

    // The bit below q decides the rounding; everything below that bit is the remainder
    const int round_pos {static_cast<int>(127 - keep)};
    const bool round_bit {round_pos >= 64 ? ((s.high >> (round_pos - 64)) & 1U) != 0U : ((s.low >> round_pos) & 1U) != 0U};
    const int below {static_cast<int>(keep + 1)};
    std::uint64_t rest_high {};
    std::uint64_t rest_low {};
    if (below >= 64)
    {
        rest_high = s.low << (below - 64);
        rest_low = 0U;
    }
    else
    {
        rest_high = (s.high << below) | (s.low >> (64 - below));
        rest_low = s.low << below;
    }

    const bool rest {s.sticky || rest_high != 0U || rest_low != 0U};

    if (round_bit && (rest || (q_low & 1U) != 0U))
    {
        ++q_low;
        if (q_low == 0U)
        {
            ++q_high;
        }
    }

    if (q_high == 0U && q_low == 0U)
    {
        r.result = kind::underflow;
        return r;
    }

    std::int64_t exp2 {(e < min_exp ? min_exp : e) - (digits - 1)};

    // Rounding up can carry out of the significand: 2^digits becomes 2^(digits - 1) with the exponent raised
    const bool carried {digits >= 64 ? (q_high == (UINT64_C(1) << (digits - 64)) && q_low == 0U) :
                                       (q_high == 0U && q_low == (UINT64_C(1) << digits))};
    if (carried)
    {
        q_low = (q_low >> 1) | (q_high << 63);
        q_high >>= 1;
        ++exp2;
    }

    if (exp2 + (digits - 1) > max_exp)
    {
        r.result = kind::overflow;
        return r;
    }

    r.high = q_high;
    r.low = q_low;
    r.exp2 = exp2;
    return r;
}

// Scans and rounds. The result is invalid_argument with nothing consumed, result_out_of_range
// (underflow or overflow, the whole text consumed) or success.
inline from_chars_result parse_and_round(const char* first, const char* last, const int digits, const std::int64_t min_exp,
                                         const std::int64_t max_exp, bool& sign, round_result& rounded) noexcept
{
    scan_result s {};
    const auto ec = scan(first, last, s);
    if (ec != std::errc())
    {
        return {first, ec};
    }

    sign = s.sign;
    rounded = round(s, digits, min_exp, max_exp);

    from_chars_result r {s.end, std::errc()};
    if (rounded.result == kind::underflow || rounded.result == kind::overflow)
    {
        r.ec = std::errc::result_out_of_range;
    }

    return r;
}

} // namespace hex_float

// float and double: the rounded significand and exponent are packed into the IEEE 754 layout.
// On a range error value is set to +-HUGE_VAL or +-0 like the decimal path (from_chars_erange).
template <typename T>
from_chars_result from_chars_hex_float_ieee(const char* first, const char* last, T& value) noexcept
{
    static_assert(std::numeric_limits<T>::is_iec559 && std::numeric_limits<T>::radix == 2 &&
                  (sizeof(T) == sizeof(std::uint32_t) || sizeof(T) == sizeof(std::uint64_t)),
                  "Packing is for binary32 and binary64");

    using bits_type = typename std::conditional<sizeof(T) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>::type;
    constexpr int digits {std::numeric_limits<T>::digits};
    constexpr int min_exp {std::numeric_limits<T>::min_exponent - 1};
    constexpr int max_exp {std::numeric_limits<T>::max_exponent - 1};

    bool sign {};
    hex_float::round_result rounded {};
    const auto r = hex_float::parse_and_round(first, last, digits, min_exp, max_exp, sign, rounded);
    if (r.ec != std::errc() && r.ec != std::errc::result_out_of_range)
    {
        return r;
    }

    std::uint64_t bits {};
    if (rounded.result == hex_float::kind::finite)
    {
        // The field is 0 for subnormals and the carry from the significand's leading bit adds the implicit one
        const auto field = static_cast<std::uint64_t>(rounded.exp2 - (min_exp - digits + 1));
        bits = (field << (digits - 1)) + rounded.low;
    }
    else if (rounded.result == hex_float::kind::overflow)
    {
        // The field of infinity. It is a named constant because MSVC 14.0 warns (C4554) on the sum inside the shift
        constexpr std::uint64_t infinity_field {static_cast<std::uint64_t>(max_exp - min_exp + 2)};
        bits = infinity_field << (digits - 1);
    }

    if (sign)
    {
        bits |= UINT64_C(1) << (sizeof(T) * 8U - 1U);
    }

    const auto packed = static_cast<bits_type>(bits);
    std::memcpy(&value, &packed, sizeof(T));

    return r;
}

// Types that are not packed by hand (long double wider than 64 bits, __float128, the 16 bit types):
// q is exactly representable in T, so scale is exact and does no rounding of its own.
template <typename T>
from_chars_result from_chars_hex_float_scaled(const char* first, const char* last, T& value, const int digits,
                                              const int min_exp, const int max_exp, const T infinity, T (*scale)(T, int)) noexcept
{
    bool sign {};
    hex_float::round_result rounded {};
    const auto r = hex_float::parse_and_round(first, last, digits, min_exp, max_exp, sign, rounded);
    if (r.ec != std::errc() && r.ec != std::errc::result_out_of_range)
    {
        return r;
    }

    T result {};
    if (rounded.result == hex_float::kind::finite)
    {
        const T q {scale(static_cast<T>(rounded.high), 64) + static_cast<T>(rounded.low)};
        result = scale(q, static_cast<int>(rounded.exp2));
    }
    else if (rounded.result == hex_float::kind::overflow)
    {
        result = infinity;
    }

    value = sign ? -result : result;

    return r;
}

}}} // Namespaces

#endif // BOOST_CHARCONV_DETAIL_FROM_CHARS_HEX_FLOAT_HPP
