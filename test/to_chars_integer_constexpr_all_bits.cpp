// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// Constexpr to_chars of an integer whose text fills the whole internal buffer (base 2 with every
// bit of the type in use) must be a constant expression. This is a compile test.

#include <boost/charconv.hpp>
#include <cstdint>
#include <limits>
#include <system_error>

// Same guard as the other constexpr tests, plus the condition under which to_chars is constexpr
#if !(defined(__GNUC__) && __GNUC__ == 5) && !defined(BOOST_NO_CXX14_CONSTEXPR) && !defined(BOOST_CHARCONV_NO_CONSTEXPR_DETECTION)

// to_chars into a buffer larger than any text, then from_chars back, must give the same value
template <typename T>
constexpr bool round_trips(const T value, const int base)
{
    char buffer[160] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + 160, value, base);
    if (r.ec != std::errc())
    {
        return false;
    }

    T back {};
    const boost::charconv::from_chars_result fr = boost::charconv::from_chars(buffer, r.ptr, back, base);
    return fr.ec == std::errc() && fr.ptr == r.ptr && back == value;
}

// The same for the power of two bases, base 10, and bases that use the generic digit loop.
// A short list keeps each static_assert below the constexpr step limits of the compilers.
template <typename T>
constexpr bool round_trips_all_bases(const T value)
{
    const int bases[] = {2, 3, 4, 8, 10, 16, 32, 36};

    for (int i {0}; i < 8; ++i)
    {
        if (!round_trips(value, bases[i]))
        {
            return false;
        }
    }

    return true;
}

// Base 2 text of exactly `digits` characters (plus an optional sign) of which all digits are '1'
template <typename T>
constexpr bool all_ones_text(const T value, const bool negative, const int digits)
{
    char buffer[160] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + 160, value, 2);
    const int offset {negative ? 1 : 0};
    if (r.ec != std::errc() || r.ptr - buffer != digits + offset || (negative && buffer[0] != '-'))
    {
        return false;
    }

    for (int i {offset}; i < digits + offset; ++i)
    {
        if (buffer[i] != '1')
        {
            return false;
        }
    }

    return true;
}

// Base 2 text of a one followed by digits - 1 zeros, with an optional sign
template <typename T>
constexpr bool top_bit_text(const T value, const bool negative, const int digits)
{
    char buffer[160] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + 160, value, 2);
    const int offset {negative ? 1 : 0};
    if (r.ec != std::errc() || r.ptr - buffer != digits + offset || (negative && buffer[0] != '-') || buffer[offset] != '1')
    {
        return false;
    }

    for (int i {offset + 1}; i < digits + offset; ++i)
    {
        if (buffer[i] != '0')
        {
            return false;
        }
    }

    return true;
}

// Unsigned: all ones, only the top bit, and the neighbors
template <typename T>
constexpr bool unsigned_cases(const int bits)
{
    const T max {std::numeric_limits<T>::max()};
    const T top {static_cast<T>(max - static_cast<T>(max >> 1))};

    return all_ones_text(max, false, bits) &&
           top_bit_text(top, false, bits) &&
           round_trips_all_bases(max) &&
           round_trips_all_bases(top) &&
           round_trips_all_bases(static_cast<T>(max >> 1)) &&
           round_trips_all_bases(static_cast<T>(1));
}

// Signed: the minimum has a magnitude with every bit of the unsigned type in use
template <typename T>
constexpr bool signed_cases(const int bits)
{
    const T max {std::numeric_limits<T>::max()};
    const T min {std::numeric_limits<T>::min()};

    return all_ones_text(max, false, bits - 1) &&
           top_bit_text(min, true, bits) &&
           round_trips_all_bases(max) &&
           round_trips_all_bases(min) &&
           round_trips_all_bases(static_cast<T>(-1)) &&
           round_trips_all_bases(static_cast<T>(1));
}

static_assert(unsigned_cases<std::uint8_t>(8), "8 bit unsigned");
static_assert(unsigned_cases<std::uint16_t>(16), "16 bit unsigned");
static_assert(unsigned_cases<std::uint32_t>(32), "32 bit unsigned");
static_assert(unsigned_cases<std::uint64_t>(64), "64 bit unsigned");

static_assert(signed_cases<std::int8_t>(8), "8 bit signed");
static_assert(signed_cases<std::int16_t>(16), "16 bit signed");
static_assert(signed_cases<std::int32_t>(32), "32 bit signed");
static_assert(signed_cases<std::int64_t>(64), "64 bit signed");

// The exact values of the failing case: u32{0xFFFFFFFF} in base 2
static_assert(all_ones_text(UINT32_C(0xFFFFFFFF), false, 32), "u32 all ones");
static_assert(all_ones_text(static_cast<std::uint8_t>(255), false, 8), "u8 all ones");

#ifdef BOOST_CHARCONV_HAS_INT128

// numeric_limits is not specialized for __int128 in strict mode, so build the limits by hand
constexpr bool int128_cases()
{
    const boost::uint128_type umax {~static_cast<boost::uint128_type>(0)};
    const boost::uint128_type utop {static_cast<boost::uint128_type>(1) << 127};
    const boost::int128_type smax {static_cast<boost::int128_type>(umax >> 1)};
    const boost::int128_type smin {static_cast<boost::int128_type>(-smax - 1)};

    return all_ones_text(umax, false, 128) &&
           top_bit_text(utop, false, 128) &&
           all_ones_text(smax, false, 127) &&
           top_bit_text(smin, true, 128) &&
           round_trips(umax, 2) &&
           round_trips(smin, 2) &&
           round_trips(static_cast<boost::int128_type>(-1), 2);
}

// Other bases in a second constant expression of their own
constexpr bool int128_other_bases()
{
    const boost::uint128_type umax {~static_cast<boost::uint128_type>(0)};
    const boost::int128_type smax {static_cast<boost::int128_type>(umax >> 1)};
    const boost::int128_type smin {static_cast<boost::int128_type>(-smax - 1)};

    return round_trips_all_bases(umax) && round_trips_all_bases(smin);
}

static_assert(int128_cases(), "128 bit");
static_assert(int128_other_bases(), "128 bit other bases");

#endif // BOOST_CHARCONV_HAS_INT128

#endif // constexpr to_chars is available
