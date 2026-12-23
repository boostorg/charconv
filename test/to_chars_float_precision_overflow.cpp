// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars of a floating point value with a precision near INT_MAX computes the length of the
// text from the precision. That arithmetic must not overflow int. The text is longer than any
// buffer used here, so every call must fail with value_too_large and leave ptr at last. The
// overflow is only visible with a sanitizer (-fsanitize=undefined) unless the buffer holds 2 GiB,
// which to_chars_float_huge_precision.cpp checks.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

using boost::charconv::chars_format;

static constexpr int int_max = std::numeric_limits<int>::max();

template <typename T>
static void expect_value_too_large(const T value, const chars_format fmt, const int precision)
{
    char buffer[64] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, fmt, precision);

    if (!(r.ec == std::errc::value_too_large && r.ptr == buffer + sizeof(buffer)))
    {
        std::fprintf(stderr, "value %g format %d precision %d: ec %d\n", static_cast<double>(value),
                     static_cast<int>(fmt), precision, static_cast<int>(r.ec));
    }

    BOOST_TEST(r.ec == std::errc::value_too_large);
    BOOST_TEST(r.ptr == buffer + sizeof(buffer));
}

// Precisions from INT_MAX downwards, over the range where precision + k overflows for small k
template <typename T>
static void expect_value_too_large_near_int_max(const T value, const chars_format fmt)
{
    for (int i {0}; i < 330; ++i)
    {
        expect_value_too_large(value, fmt, int_max - i);
    }
}

template <typename T>
static void test_scientific()
{
    // Two and three digit exponents
    expect_value_too_large_near_int_max(static_cast<T>(1.5), chars_format::scientific);
    expect_value_too_large_near_int_max(static_cast<T>(-1.5), chars_format::scientific);
    expect_value_too_large_near_int_max(static_cast<T>(1.5e30), chars_format::scientific);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::max(), chars_format::scientific);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::min(), chars_format::scientific);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::denorm_min(), chars_format::scientific);
}

template <typename T>
static void test_fixed()
{
    // Non-negative decimal exponent: precision + exponent + 1 digits
    expect_value_too_large_near_int_max(static_cast<T>(1.5), chars_format::fixed);
    expect_value_too_large_near_int_max(static_cast<T>(-1.5), chars_format::fixed);
    expect_value_too_large_near_int_max(static_cast<T>(1.5e30), chars_format::fixed);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::max(), chars_format::fixed);

    // Negative decimal exponent: leading zeros, then precision + 2 characters
    expect_value_too_large_near_int_max(static_cast<T>(0.5), chars_format::fixed);
    expect_value_too_large_near_int_max(static_cast<T>(0.001), chars_format::fixed);
    expect_value_too_large_near_int_max(static_cast<T>(1.5e-30), chars_format::fixed);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::min(), chars_format::fixed);
    expect_value_too_large_near_int_max(std::numeric_limits<T>::denorm_min(), chars_format::fixed);
}

// Hex checks buffer_size < precision first, so with a small buffer the length sum is never reached.
// The case that overflows it (a buffer of INT_MAX bytes) is in to_chars_float_huge_precision.cpp.
template <typename T>
static void test_hex()
{
    for (int i {0}; i < 8; ++i)
    {
        expect_value_too_large(static_cast<T>(1.5), chars_format::hex, int_max - i);
        expect_value_too_large(static_cast<T>(-1.5), chars_format::hex, int_max - i);
    }
}

// The general format drops trailing zeros, so a huge precision is the same as the shortest exact text
template <typename T>
static void test_general()
{
    char buffer[64] {};

    boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), static_cast<T>(1.5), chars_format::general, int_max);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, r.ptr), std::string("1.5"));

    r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), static_cast<T>(0.25), chars_format::general, int_max - 1);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, r.ptr), std::string("0.25"));

    // 2^100 is exact in float and double and its text is fixed notation without a fraction
    r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), static_cast<T>(std::ldexp(1.0, 100)), chars_format::general, int_max);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, r.ptr), std::string("1267650600228229401496703205376"));
}

// A large precision that does fit gives the exact text, and one byte less gives value_too_large
static void test_large_precision_that_fits()
{
    constexpr int precision {100000};

    {
        // 1.5 -> "1." then 100000 digits then "e+00"
        const std::size_t length {2U + static_cast<std::size_t>(precision) + 4U};
        std::vector<char> buffer(length);
        boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size(), 1.5, chars_format::scientific, precision);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST_EQ(static_cast<std::size_t>(r.ptr - buffer.data()), length);
        BOOST_TEST(std::string(buffer.data(), 4) == "1.50");
        BOOST_TEST(std::string(buffer.data() + length - 5, 5) == "0e+00");

        r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size() - 1, 1.5, chars_format::scientific, precision);
        BOOST_TEST(r.ec == std::errc::value_too_large);
    }

    {
        // 1.5 -> "1." then 100000 digits
        const std::size_t length {2U + static_cast<std::size_t>(precision)};
        std::vector<char> buffer(length);
        boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size(), 1.5, chars_format::fixed, precision);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST_EQ(static_cast<std::size_t>(r.ptr - buffer.data()), length);
        BOOST_TEST(std::string(buffer.data(), 4) == "1.50");
        BOOST_TEST(std::string(buffer.data() + length - 1, 1) == "0");

        r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size() - 1, 1.5, chars_format::fixed, precision);
        BOOST_TEST(r.ec == std::errc::value_too_large);
    }

    {
        // 0.5 -> "0." then 100000 digits
        const std::size_t length {2U + static_cast<std::size_t>(precision)};
        std::vector<char> buffer(length);
        boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size(), 0.5, chars_format::fixed, precision);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST_EQ(static_cast<std::size_t>(r.ptr - buffer.data()), length);
        BOOST_TEST(std::string(buffer.data(), 4) == "0.50");

        r = boost::charconv::to_chars(buffer.data(), buffer.data() + buffer.size() - 1, 0.5, chars_format::fixed, precision);
        BOOST_TEST(r.ec == std::errc::value_too_large);
    }
}

int main()
{
    test_scientific<double>();
    test_fixed<double>();
    test_general<double>();
    test_hex<double>();

    test_scientific<float>();
    test_fixed<float>();
    test_general<float>();
    test_hex<float>();

    test_large_precision_that_fits();

    return boost::report_errors();
}
