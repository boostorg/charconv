// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// from_chars with chars_format::hex reads hexadecimal floating-point notation:
// the significand is base 16 and the optional exponent after p is a power of 2.
// Results are correctly rounded (nearest, ties to even) with the sticky information
// of every digit, subnormals are exact, and out of range input reports
// std::errc::result_out_of_range like the decimal path (from_chars leaves the value
// unmodified, from_chars_erange stores +-HUGE_VAL or +-0).

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
#include <system_error>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>

#ifdef BOOST_CHARCONV_HAS_QUADMATH
#include <quadmath.h>
#endif

namespace {

struct hex_case
{
    const char* text;
    std::uint64_t double_bits;
    std::uint32_t float_bits;
    int double_range_error;
    int float_range_error;
    std::size_t length;
};

template <typename T> struct bits_type;
template <> struct bits_type<double> { using type = std::uint64_t; };
template <> struct bits_type<float> { using type = std::uint32_t; };

template <typename T>
typename bits_type<T>::type to_bits(const T value)
{
    typename bits_type<T>::type bits {};
    static_assert(sizeof(bits) == sizeof(value), "Unexpected floating point size");
    std::memcpy(&bits, &value, sizeof(value));
    return bits;
}

template <typename T> typename bits_type<T>::type expected_bits(const hex_case& c);
template <> std::uint64_t expected_bits<double>(const hex_case& c) { return c.double_bits; }
template <> std::uint32_t expected_bits<float>(const hex_case& c) { return c.float_bits; }

template <typename T> bool expected_range_error(const hex_case& c);
template <> bool expected_range_error<double>(const hex_case& c) { return c.double_range_error != 0; }
template <> bool expected_range_error<float>(const hex_case& c) { return c.float_range_error != 0; }

// Text, expected bits, range error flag and characters consumed come from an independent
// exact rational reference (round to nearest, ties to even).
// text, double bits, float bits, double range error, float range error, characters consumed
static const hex_case hex_cases[] =
{
    {"1p+0", UINT64_C(0x3ff0000000000000), UINT32_C(0x3f800000), 0, 0, 4},
    {"1p+3", UINT64_C(0x4020000000000000), UINT32_C(0x41000000), 0, 0, 4},
    {"1p-1", UINT64_C(0x3fe0000000000000), UINT32_C(0x3f000000), 0, 0, 4},
    {"1.8p+0", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 6},
    {"1p-1022", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 7},
    {"1.8", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"ff", UINT64_C(0x406fe00000000000), UINT32_C(0x437f0000), 0, 0, 2},
    {"-2a", UINT64_C(0xc045000000000000), UINT32_C(0xc2280000), 0, 0, 3},
    {"-0", UINT64_C(0x8000000000000000), UINT32_C(0x80000000), 0, 0, 2},
    {"0", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 1},
    {"0p5", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 3},
    {"-0p-3", UINT64_C(0x8000000000000000), UINT32_C(0x80000000), 0, 0, 5},
    {"0.0000p99999999999", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 18},
    {"00000", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 5},
    {"0.000", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 5},
    {"1.8P+0", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 6},
    {"1.AP1", UINT64_C(0x400a000000000000), UINT32_C(0x40500000), 0, 0, 5},
    {".8", UINT64_C(0x3fe0000000000000), UINT32_C(0x3f000000), 0, 0, 2},
    {"8.", UINT64_C(0x4020000000000000), UINT32_C(0x41000000), 0, 0, 2},
    {"1.8p3", UINT64_C(0x4028000000000000), UINT32_C(0x41400000), 0, 0, 5},
    {"-1.8p-1", UINT64_C(0xbfe8000000000000), UINT32_C(0xbf400000), 0, 0, 7},
    {"1.3a2bp-10", UINT64_C(0x3f53a2b000000000), UINT32_C(0x3a9d1580), 0, 0, 10},
    {"1.234p-10", UINT64_C(0x3f52340000000000), UINT32_C(0x3a91a000), 0, 0, 9},
    {"-1.3A2BP-10", UINT64_C(0xbf53a2b000000000), UINT32_C(0xba9d1580), 0, 0, 11},
    {"0001.8p0", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 8},
    {"000.0001p0", UINT64_C(0x3ef0000000000000), UINT32_C(0x37800000), 0, 0, 10},
    {"0.0000000000000000000001p0", UINT64_C(0x3a70000000000000), UINT32_C(0x13800000), 0, 0, 26},
    {"0.00000000000000000000000000000000000000000000001p0", UINT64_C(0x3430000000000000), UINT32_C(0x00000000), 0, 1, 51},
    {"0.000000000000000000000000000000000000000000000000000000000000000000000000000001p+300", UINT64_C(0x3f30000000000000), UINT32_C(0x39800000), 0, 0, 85},
    {"1p+0000000000001", UINT64_C(0x4000000000000000), UINT32_C(0x40000000), 0, 0, 16},
    {"1p-00000000000000000000000000001", UINT64_C(0x3fe0000000000000), UINT32_C(0x3f000000), 0, 0, 32},
    {"1p+99999999999999999999", UINT64_C(0x7ff0000000000000), UINT32_C(0x7f800000), 1, 1, 23},
    {"-1p+99999999999999999999", UINT64_C(0xfff0000000000000), UINT32_C(0xff800000), 1, 1, 24},
    {"1p-99999999999999999999", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 23},
    {"-1p-99999999999999999999", UINT64_C(0x8000000000000000), UINT32_C(0x80000000), 1, 1, 24},
    {"10000000000000000000000000000000000000000", UINT64_C(0x49f0000000000000), UINT32_C(0x7f800000), 0, 1, 41},
    {"10000000000000000000000000000000000000001", UINT64_C(0x49f0000000000000), UINT32_C(0x7f800000), 0, 1, 41},
    {"ffffffffffffffffffffffffffffffffffffffff", UINT64_C(0x49f0000000000000), UINT32_C(0x7f800000), 0, 1, 40},
    {"10000000000000000000000000000000000000000.8p-100", UINT64_C(0x43b0000000000000), UINT32_C(0x5d800000), 0, 0, 48},
    {"1.00000000000008p+0", UINT64_C(0x3ff0000000000000), UINT32_C(0x3f800000), 0, 0, 19},
    {"1.00000000000018p+0", UINT64_C(0x3ff0000000000002), UINT32_C(0x3f800000), 0, 0, 19},
    {"1.00000000000017p+0", UINT64_C(0x3ff0000000000001), UINT32_C(0x3f800000), 0, 0, 19},
    {"1.00000000000009p+0", UINT64_C(0x3ff0000000000001), UINT32_C(0x3f800000), 0, 0, 19},
    {"1.00000000000008000000000000000000000000000000001p+0", UINT64_C(0x3ff0000000000001), UINT32_C(0x3f800000), 0, 0, 52},
    {"1.00000000000008000000000000000000000000000000000p+0", UINT64_C(0x3ff0000000000000), UINT32_C(0x3f800000), 0, 0, 52},
    {"1.00000000000018000000000000000000000000000000000p+0", UINT64_C(0x3ff0000000000002), UINT32_C(0x3f800000), 0, 0, 52},
    {"1.00000000000018000000000000000000000000000000001p+0", UINT64_C(0x3ff0000000000002), UINT32_C(0x3f800000), 0, 0, 52},
    {"1.00000000000007ffffffffffffffffffffffffffffffffff", UINT64_C(0x3ff0000000000000), UINT32_C(0x3f800000), 0, 0, 50},
    {"1.00000000000000000000000000000000000000000000001p+0", UINT64_C(0x3ff0000000000000), UINT32_C(0x3f800000), 0, 0, 52},
    {"1.ffffffffffffffffffffffffffffffffffffffffffffffp+0", UINT64_C(0x4000000000000000), UINT32_C(0x40000000), 0, 0, 51},
    {"1.000001p+0", UINT64_C(0x3ff0000010000000), UINT32_C(0x3f800000), 0, 0, 11},
    {"1.000003p+0", UINT64_C(0x3ff0000030000000), UINT32_C(0x3f800002), 0, 0, 11},
    {"1.0000008p+0", UINT64_C(0x3ff0000008000000), UINT32_C(0x3f800000), 0, 0, 12},
    {"1.000001000000000000000000000000000000001p+0", UINT64_C(0x3ff0000010000000), UINT32_C(0x3f800001), 0, 0, 44},
    {"1.000002p+0", UINT64_C(0x3ff0000020000000), UINT32_C(0x3f800001), 0, 0, 11},
    {"1.000002000000000000000000000000000000001p+0", UINT64_C(0x3ff0000020000000), UINT32_C(0x3f800001), 0, 0, 44},
    {"1.0000030000000000000000000000000000000001p+0", UINT64_C(0x3ff0000030000000), UINT32_C(0x3f800002), 0, 0, 45},
    {"3.fffffep+0", UINT64_C(0x400ffffff0000000), UINT32_C(0x40800000), 0, 0, 11},
    {"3.ffffffp+0", UINT64_C(0x400ffffff8000000), UINT32_C(0x40800000), 0, 0, 11},
    {"3.ffffff000000000000000000000001p+0", UINT64_C(0x400ffffff8000000), UINT32_C(0x40800000), 0, 0, 35},
    {"1p-126", UINT64_C(0x3810000000000000), UINT32_C(0x00800000), 0, 0, 6},
    {"1p-127", UINT64_C(0x3800000000000000), UINT32_C(0x00400000), 0, 0, 6},
    {"1p-149", UINT64_C(0x36a0000000000000), UINT32_C(0x00000001), 0, 0, 6},
    {"1p-150", UINT64_C(0x3690000000000000), UINT32_C(0x00000000), 0, 1, 6},
    {"1.8p-150", UINT64_C(0x3698000000000000), UINT32_C(0x00000001), 0, 0, 8},
    {"1.000001p-150", UINT64_C(0x3690000010000000), UINT32_C(0x00000001), 0, 0, 13},
    {"1.fffffep-127", UINT64_C(0x380fffffe0000000), UINT32_C(0x00800000), 0, 0, 13},
    {"1.ffffffp-127", UINT64_C(0x380ffffff0000000), UINT32_C(0x00800000), 0, 0, 13},
    {"1.fffffe8p-127", UINT64_C(0x380fffffe8000000), UINT32_C(0x00800000), 0, 0, 14},
    {"1.ffffff000001p-127", UINT64_C(0x380ffffff0000010), UINT32_C(0x00800000), 0, 0, 19},
    {"1p-151", UINT64_C(0x3680000000000000), UINT32_C(0x00000000), 0, 1, 6},
    {"-1p-151", UINT64_C(0xb680000000000000), UINT32_C(0x80000000), 0, 1, 7},
    {"1p-1074", UINT64_C(0x0000000000000001), UINT32_C(0x00000000), 0, 1, 7},
    {"1p-1075", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 7},
    {"1.8p-1075", UINT64_C(0x0000000000000001), UINT32_C(0x00000000), 0, 1, 9},
    {"1.0000000000001p-1075", UINT64_C(0x0000000000000001), UINT32_C(0x00000000), 0, 1, 21},
    {"-1p-1075", UINT64_C(0x8000000000000000), UINT32_C(0x80000000), 1, 1, 8},
    {"1p-1076", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 7},
    {"-1p-1076", UINT64_C(0x8000000000000000), UINT32_C(0x80000000), 1, 1, 8},
    {"1.fffffffffffffp-1023", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 21},
    {"1.ffffffffffffep-1023", UINT64_C(0x000fffffffffffff), UINT32_C(0x00000000), 0, 1, 21},
    {"1.fffffffffffff7ffp-1023", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 24},
    {"1.fffffffffffff8001p-1023", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 25},
    {"0.fffffffffffff8p-1022", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 22},
    {"0.fffffffffffff7p-1022", UINT64_C(0x000fffffffffffff), UINT32_C(0x00000000), 0, 1, 22},
    {"0.fffffffffffff80000000000000000000000000000000001p-1022", UINT64_C(0x0010000000000000), UINT32_C(0x00000000), 0, 1, 56},
    {"0.0000000000001p-1022", UINT64_C(0x0000000000000001), UINT32_C(0x00000000), 0, 1, 21},
    {"0.0000000000001p-1021", UINT64_C(0x0000000000000002), UINT32_C(0x00000000), 0, 1, 21},
    {"0.8p-1074", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 9},
    {"0.4p-1074", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 9},
    {"1.fffffep+127", UINT64_C(0x47efffffe0000000), UINT32_C(0x7f7fffff), 0, 0, 13},
    {"1.ffffffp+127", UINT64_C(0x47effffff0000000), UINT32_C(0x7f800000), 0, 1, 13},
    {"1.fffffefp+127", UINT64_C(0x47efffffef000000), UINT32_C(0x7f7fffff), 0, 0, 14},
    {"1.fffffe8p+127", UINT64_C(0x47efffffe8000000), UINT32_C(0x7f7fffff), 0, 0, 14},
    {"1p+128", UINT64_C(0x47f0000000000000), UINT32_C(0x7f800000), 0, 1, 6},
    {"-1p+128", UINT64_C(0xc7f0000000000000), UINT32_C(0xff800000), 0, 1, 7},
    {"1p+127", UINT64_C(0x47e0000000000000), UINT32_C(0x7f000000), 0, 0, 6},
    {"1.fffffffffffffp+1023", UINT64_C(0x7fefffffffffffff), UINT32_C(0x7f800000), 0, 1, 21},
    {"1.fffffffffffff8p+1023", UINT64_C(0x7ff0000000000000), UINT32_C(0x7f800000), 1, 1, 22},
    {"1.fffffffffffff7ffp+1023", UINT64_C(0x7fefffffffffffff), UINT32_C(0x7f800000), 0, 1, 24},
    {"1.fffffffffffff80000000000000000001p+1023", UINT64_C(0x7ff0000000000000), UINT32_C(0x7f800000), 1, 1, 41},
    {"1p+1024", UINT64_C(0x7ff0000000000000), UINT32_C(0x7f800000), 1, 1, 7},
    {"-1p+1024", UINT64_C(0xfff0000000000000), UINT32_C(0xff800000), 1, 1, 8},
    {"1p+1023", UINT64_C(0x7fe0000000000000), UINT32_C(0x7f800000), 0, 1, 7},
    {"-1.fffffffffffff8p+1023", UINT64_C(0xfff0000000000000), UINT32_C(0xff800000), 1, 1, 23},
    {"1p+4096", UINT64_C(0x7ff0000000000000), UINT32_C(0x7f800000), 1, 1, 7},
    {"1p-4096", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 1, 1, 7},
    {"1.8pz", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"1.8p", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"1.8p+", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"1.8p-", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"1.8p+0xyz", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 6},
    {"1.8g", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"1.8.8", UINT64_C(0x3ff8000000000000), UINT32_C(0x3fc00000), 0, 0, 3},
    {"ffz", UINT64_C(0x406fe00000000000), UINT32_C(0x437f0000), 0, 0, 2},
    {"0x1p3", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 1},
    {"-1.8p+1 ", UINT64_C(0xc008000000000000), UINT32_C(0xc0400000), 0, 0, 7},
    {"1.8e", UINT64_C(0x3ff8e00000000000), UINT32_C(0x3fc70000), 0, 0, 4},
    {"1p1p1", UINT64_C(0x4000000000000000), UINT32_C(0x40000000), 0, 0, 3},
    {"0pz", UINT64_C(0x0000000000000000), UINT32_C(0x00000000), 0, 0, 1},
};

template <typename T>
void check_case(const hex_case& c)
{
    const auto len = std::strlen(c.text);
    const auto expected = expected_bits<T>(c);
    const auto expected_ec = expected_range_error<T>(c) ? std::errc::result_out_of_range : std::errc();
    const T sentinel {static_cast<T>(7.5)};

    // from_chars_erange stores +-HUGE_VAL or +-0 on a range error
    T v {sentinel};
    const auto r = boost::charconv::from_chars_erange(c.text, c.text + len, v, boost::charconv::chars_format::hex);
    const auto consumed = static_cast<std::size_t>(r.ptr - c.text);
    const bool ok = r.ec == expected_ec && consumed == c.length && to_bits(v) == expected;
    if (!BOOST_TEST(ok))
    {
        // LCOV_EXCL_START
        std::cerr << "... from_chars_erange failure for text='" << c.text << "' ec=" << static_cast<int>(r.ec)
                  << " consumed=" << consumed << " got bits=0x" << std::hex << static_cast<std::uint64_t>(to_bits(v))
                  << " expected bits=0x" << static_cast<std::uint64_t>(expected) << std::dec << std::endl;
        // LCOV_EXCL_STOP
    }

    // from_chars leaves the value unmodified on a range error
    T w {sentinel};
    const auto r2 = boost::charconv::from_chars(c.text, c.text + len, w, boost::charconv::chars_format::hex);
    const auto consumed2 = static_cast<std::size_t>(r2.ptr - c.text);
    const auto expected_strict = expected_ec == std::errc() ? expected : to_bits(sentinel);
    const bool ok2 = r2.ec == expected_ec && consumed2 == c.length && to_bits(w) == expected_strict;
    if (!BOOST_TEST(ok2))
    {
        // LCOV_EXCL_START
        std::cerr << "... from_chars failure for text='" << c.text << "' ec=" << static_cast<int>(r2.ec)
                  << " consumed=" << consumed2 << " got bits=0x" << std::hex << static_cast<std::uint64_t>(to_bits(w))
                  << " expected bits=0x" << static_cast<std::uint64_t>(expected_strict) << std::dec << std::endl;
        // LCOV_EXCL_STOP
    }
}

template <typename T>
void test_invalid()
{
    const char* const texts[] = {"", "+1", ".", "-", "p3", "-p3", "zz", " 1", "-.p1", "+1.8p0"};

    for (const char* text : texts)
    {
        const T sentinel {static_cast<T>(7.5)};
        T v {sentinel};
        const auto r = boost::charconv::from_chars(text, text + std::strlen(text), v, boost::charconv::chars_format::hex);
        const bool ok = r.ec == std::errc::invalid_argument && r.ptr == text && to_bits(v) == to_bits(sentinel);
        if (!BOOST_TEST(ok))
        {
            std::cerr << "... invalid input not rejected: '" << text << "'" << std::endl; // LCOV_EXCL_LINE
        }
    }

    // An empty range never reads the buffer
    const char buffer[] = "1p+0";
    T v {static_cast<T>(7.5)};
    const auto r = boost::charconv::from_chars(buffer, buffer, v, boost::charconv::chars_format::hex);
    BOOST_TEST(r.ec == std::errc::invalid_argument);
    BOOST_TEST(r.ptr == buffer);
}

// last before first is an empty range: nothing is read (the buffer has no terminator, so a read
// at first is out of bounds under a sanitizer) and nothing is modified
template <typename T>
void test_reversed_range()
{
    const std::vector<char> buffer {'1', 'p', '+', '0'};
    const char* const end = buffer.data() + buffer.size();
    const T sentinel {static_cast<T>(7.5)};

    T v {sentinel};
    const auto r = boost::charconv::from_chars(end, buffer.data(), v, boost::charconv::chars_format::hex);
    BOOST_TEST(r.ec == std::errc::invalid_argument);
    BOOST_TEST(r.ptr == end);
    BOOST_TEST(v == sentinel);

    T w {sentinel};
    const auto r2 = boost::charconv::from_chars_erange(end, buffer.data(), w, boost::charconv::chars_format::hex);
    BOOST_TEST(r2.ec == std::errc::invalid_argument);
    BOOST_TEST(r2.ptr == end);
    BOOST_TEST(w == sentinel);
}

template <typename T>
void test_string_view()
{
    T v {};
    const boost::core::string_view sv {"-1.8p+1"};
    const auto r = boost::charconv::from_chars(sv, v, boost::charconv::chars_format::hex);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST(r.ptr == sv.data() + sv.size());
    BOOST_TEST(v == static_cast<T>(-3));
}

// Text that to_chars(hex) writes reads back as the same value
template <typename T>
void test_roundtrip_values()
{
    const T values[] = {
        static_cast<T>(1), static_cast<T>(-1), static_cast<T>(0.1L), static_cast<T>(-12.75L), static_cast<T>(3.0e10L),
        (std::numeric_limits<T>::max)(), (std::numeric_limits<T>::min)(), std::numeric_limits<T>::denorm_min(),
        std::numeric_limits<T>::epsilon()
    };

    for (const auto value : values)
    {
        char buffer[128] {};
        const auto w = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, boost::charconv::chars_format::hex);
        BOOST_TEST(w.ec == std::errc());

        T v {};
        const auto r = boost::charconv::from_chars(buffer, w.ptr, v, boost::charconv::chars_format::hex);
        const bool ok = r.ec == std::errc() && r.ptr == w.ptr && to_bits(v) == to_bits(value);
        if (!BOOST_TEST(ok))
        {
            std::cerr << "... hex round trip failure for text='" << std::string(buffer, w.ptr) << "'" << std::endl; // LCOV_EXCL_LINE
        }
    }
}

template <typename T>
void test_type()
{
    for (const auto& c : hex_cases)
    {
        check_case<T>(c);
    }

    test_invalid<T>();
    test_reversed_range<T>();
    test_string_view<T>();
    test_roundtrip_values<T>();
}

#ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE

// Parse text into a long double with both APIs; value is the exact expected result
void check_long_double(const char* text, const long double expected, const bool range_error = false)
{
    const auto len = std::strlen(text);
    const long double sentinel {7.5L};
    const auto expected_ec = range_error ? std::errc::result_out_of_range : std::errc();

    long double v {sentinel};
    const auto r = boost::charconv::from_chars_erange(text, text + len, v, boost::charconv::chars_format::hex);
    const bool ok = r.ec == expected_ec && static_cast<std::size_t>(r.ptr - text) == len &&
                    v == expected && std::signbit(v) == std::signbit(expected);
    if (!BOOST_TEST(ok))
    {
        std::cerr << "... long double failure for text='" << text << "' ec=" << static_cast<int>(r.ec) << std::endl; // LCOV_EXCL_LINE
    }

    long double w {sentinel};
    const auto r2 = boost::charconv::from_chars(text, text + len, w, boost::charconv::chars_format::hex);
    BOOST_TEST(r2.ec == expected_ec);
    BOOST_TEST(static_cast<std::size_t>(r2.ptr - text) == len);
    BOOST_TEST(w == (range_error ? sentinel : expected));
}

void test_long_double()
{
    const long double inf {std::numeric_limits<long double>::infinity()};
    check_long_double("1p+0", 1.0L);
    check_long_double("1.8p+0", 1.5L);
    check_long_double("1p-1", 0.5L);
    check_long_double("-1.8p+3", -12.0L);
    check_long_double("ff.8p0", 255.5L);
    check_long_double("1p+100", std::ldexp(1.0L, 100));
    check_long_double("1p-100", std::ldexp(1.0L, -100));
    check_long_double("-0", -0.0L);

    // Far below half an ulp of any long double: only the sticky information changes the digits kept
    check_long_double("1.00000000000000000000000000000000000000000000000000000001p+0", 1.0L);
    check_long_double("1p+99999999999999999999", inf, true);
    check_long_double("-1p+99999999999999999999", -inf, true);
    check_long_double("1p-99999999999999999999", 0.0L, true);
    check_long_double("-1p-99999999999999999999", -0.0L, true);

    // 80 bit extended precision
    #if BOOST_CHARCONV_LDBL_BITS == 80
    {
        const long double one_ulp {std::nextafter(1.0L, 2.0L)};
        check_long_double("1.0000000000000002p+0", one_ulp);
        check_long_double("1.0000000000000001p+0", 1.0L);
        check_long_double("1.0000000000000003p+0", std::nextafter(one_ulp, 2.0L));
        check_long_double("1.0000000000000001000000000000000000000001p+0", one_ulp);
        check_long_double("1.0000000000000003000000000000000000000001p+0", std::nextafter(one_ulp, 2.0L));
        check_long_double("1p-16445", std::numeric_limits<long double>::denorm_min());
        check_long_double("1p-16446", 0.0L, true);
        check_long_double("1.8p-16446", std::numeric_limits<long double>::denorm_min());
        check_long_double("1.fffffffffffffffep+16383", (std::numeric_limits<long double>::max)());
        check_long_double("1.ffffffffffffffffp+16383", inf, true);
        check_long_double("-1.ffffffffffffffffp+16383", -inf, true);
        check_long_double("1p+16384", inf, true);
    }
    #endif

    // IEEE binary128 long double
    #if BOOST_CHARCONV_LDBL_BITS == 128
    {
        const long double one_ulp {std::nextafter(1.0L, 2.0L)};
        check_long_double("1.0000000000000000000000000001p+0", one_ulp);
        check_long_double("1.00000000000000000000000000008p+0", 1.0L);
        check_long_double("1.00000000000000000000000000018p+0", std::nextafter(one_ulp, 2.0L));
        check_long_double("1.00000000000000000000000000008000001p+0", one_ulp);
        check_long_double("1p-16494", std::numeric_limits<long double>::denorm_min());
        check_long_double("1p-16495", 0.0L, true);
        check_long_double("1.ffffffffffffffffffffffffffffp+16383", (std::numeric_limits<long double>::max)());
        check_long_double("1.fffffffffffffffffffffffffffff8p+16383", inf, true);
        check_long_double("1p+16384", inf, true);
    }
    #endif
}

#endif // BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE

#ifdef BOOST_CHARCONV_HAS_QUADMATH

void check_float128(const char* text, const __float128 expected, const bool range_error = false)
{
    const auto len = std::strlen(text);
    const __float128 sentinel {7.5Q};
    const auto expected_ec = range_error ? std::errc::result_out_of_range : std::errc();

    __float128 v {sentinel};
    const auto r = boost::charconv::from_chars_erange(text, text + len, v, boost::charconv::chars_format::hex);
    const bool ok = r.ec == expected_ec && static_cast<std::size_t>(r.ptr - text) == len && v == expected;
    if (!BOOST_TEST(ok))
    {
        std::cerr << "... __float128 failure for text='" << text << "' ec=" << static_cast<int>(r.ec) << std::endl; // LCOV_EXCL_LINE
    }

    __float128 w {sentinel};
    const auto r2 = boost::charconv::from_chars(text, text + len, w, boost::charconv::chars_format::hex);
    BOOST_TEST(r2.ec == expected_ec);
    BOOST_TEST(static_cast<std::size_t>(r2.ptr - text) == len);
    BOOST_TEST(w == (range_error ? sentinel : expected));
}

void test_float128()
{
    const __float128 inf {static_cast<__float128>(std::numeric_limits<double>::infinity())};
    const __float128 one_ulp {1.0Q + FLT128_EPSILON};

    check_float128("1p+0", 1.0Q);
    check_float128("1.8p+0", 1.5Q);
    check_float128("-1.8p+3", -12.0Q);
    check_float128("1p-1", 0.5Q);
    check_float128("1p+100", ldexpq(1.0Q, 100));
    check_float128("1p-100", ldexpq(1.0Q, -100));

    // 113 bit significand: ties both ways and the sticky information past 32 digits
    check_float128("1.0000000000000000000000000001p+0", one_ulp);
    check_float128("1.00000000000000000000000000008p+0", 1.0Q);
    check_float128("1.00000000000000000000000000018p+0", one_ulp + FLT128_EPSILON);
    check_float128("1.00000000000000000000000000008000001p+0", one_ulp);
    check_float128("1.00000000000000000000000000000000000000000000000000000001p+0", 1.0Q);

    check_float128("1p-16494", FLT128_DENORM_MIN);
    check_float128("1p-16495", 0.0Q, true);
    check_float128("1.8p-16495", FLT128_DENORM_MIN);
    check_float128("1.ffffffffffffffffffffffffffffp+16383", FLT128_MAX);
    check_float128("1.fffffffffffffffffffffffffffff8p+16383", inf, true);
    check_float128("-1.fffffffffffffffffffffffffffff8p+16383", -inf, true);
    check_float128("1p+16384", inf, true);
    check_float128("1p-99999999999999999999", 0.0Q, true);
    check_float128("1p+99999999999999999999", inf, true);
}

#endif // BOOST_CHARCONV_HAS_QUADMATH

#if defined(BOOST_CHARCONV_HAS_FLOAT16) || defined(BOOST_CHARCONV_HAS_BRAINFLOAT16)

// A value that is a tie for the target type is only a tie if the digits beyond the kept bits are zero,
// so rounding through float first (double rounding) would give the wrong answer
template <typename T>
void check_narrow(const char* text, const float expected, const bool range_error = false)
{
    const auto len = std::strlen(text);
    const auto expected_ec = range_error ? std::errc::result_out_of_range : std::errc();
    T v {};
    const auto r = boost::charconv::from_chars_erange(text, text + len, v, boost::charconv::chars_format::hex);
    const bool ok = r.ec == expected_ec && static_cast<std::size_t>(r.ptr - text) == len &&
                    (range_error || static_cast<float>(v) == expected);
    if (!BOOST_TEST(ok))
    {
        std::cerr << "... narrow type failure for text='" << text << "' ec=" << static_cast<int>(r.ec) << std::endl; // LCOV_EXCL_LINE
    }
}

#endif

#ifdef BOOST_CHARCONV_HAS_FLOAT16

void test_float16()
{
    check_narrow<std::float16_t>("1.8p+0", 1.5F);
    check_narrow<std::float16_t>("1.004p+0", std::ldexp(1025.0F, -10));
    check_narrow<std::float16_t>("1.002p+0", 1.0F);
    check_narrow<std::float16_t>("1.006p+0", std::ldexp(1026.0F, -10));
    check_narrow<std::float16_t>("1.0020000001p+0", std::ldexp(1025.0F, -10));
    check_narrow<std::float16_t>("1.ffcp+15", 65504.0F);
    check_narrow<std::float16_t>("1.ffep+15", 0.0F, true);
    check_narrow<std::float16_t>("1p-24", std::ldexp(1.0F, -24));
    check_narrow<std::float16_t>("1p-25", 0.0F, true);
    check_narrow<std::float16_t>("1.0000001p-25", std::ldexp(1.0F, -24));
}

#endif

#ifdef BOOST_CHARCONV_HAS_BRAINFLOAT16

void test_bfloat16()
{
    check_narrow<std::bfloat16_t>("1.8p+0", 1.5F);
    check_narrow<std::bfloat16_t>("1.01p+0", 1.0F);
    check_narrow<std::bfloat16_t>("1.0100001p+0", std::ldexp(129.0F, -7));
    check_narrow<std::bfloat16_t>("1.03p+0", std::ldexp(130.0F, -7));
    check_narrow<std::bfloat16_t>("1.fep+127", std::ldexp(255.0F, 120));
    check_narrow<std::bfloat16_t>("1.ffp+127", 0.0F, true);
}

#endif

} // namespace

int main()
{
    test_type<double>();
    test_type<float>();

    #ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE
    test_reversed_range<long double>();
    test_long_double();
    #endif

    #ifdef BOOST_CHARCONV_HAS_QUADMATH
    test_reversed_range<__float128>();
    test_float128();
    #endif

    #ifdef BOOST_CHARCONV_HAS_FLOAT16
    test_reversed_range<std::float16_t>();
    test_float16();
    #endif

    #ifdef BOOST_CHARCONV_HAS_BRAINFLOAT16
    test_reversed_range<std::bfloat16_t>();
    test_bfloat16();
    #endif

    return boost::report_errors();
}
