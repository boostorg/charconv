// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars(chars_format::hex) of a negative subnormal must write "-" followed by the text of the
// positive value. The sign bit must not leak into the exponent field.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

using boost::charconv::chars_format;

// Hex text of value, or "error" on failure
template <typename T>
static std::string hex_text(const T value)
{
    char buffer[256] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, chars_format::hex);
    return r.ec == std::errc() ? std::string(buffer, r.ptr) : std::string("error");
}

template <typename T>
static std::string hex_text(const T value, const int precision)
{
    char buffer[256] {};
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, chars_format::hex, precision);
    return r.ec == std::errc() ? std::string(buffer, r.ptr) : std::string("error");
}

// The text of -x is "-" followed by the text of x
template <typename T>
static void check_symmetric(const T positive)
{
    const std::string positive_text {hex_text(positive)};
    const std::string negative_text {hex_text(-positive)};

    BOOST_TEST(positive_text != "error");
    BOOST_TEST_EQ(negative_text, "-" + positive_text);

    // The sign must not change any digit of the exponent either
    BOOST_TEST(negative_text.find("p") != std::string::npos);
    BOOST_TEST_EQ(negative_text.substr(negative_text.find("p")), positive_text.substr(positive_text.find("p")));

    // Same with explicit precisions
    for (int precision {0}; precision < 4; ++precision)
    {
        const std::string positive_precision_text {hex_text(positive, precision)};
        BOOST_TEST(positive_precision_text != "error");
        BOOST_TEST_EQ(hex_text(-positive, precision), "-" + positive_precision_text);
    }
}

// C strtod reads hex text, so the result checks the value without trusting the spelling
static void check_double_value(const double positive)
{
    const std::string text {hex_text(-positive)};
    const std::string c_text {"-0x" + text.substr(1)};
    const double back {std::strtod(c_text.c_str(), nullptr)};
    BOOST_TEST(back == -positive);
}

static void check_float_value(const float positive)
{
    const std::string text {hex_text(-positive)};
    const std::string c_text {"-0x" + text.substr(1)};
    const float back {std::strtof(c_text.c_str(), nullptr)};
    BOOST_TEST(back == -positive);
}

static void test_double()
{
    // Exact spellings
    BOOST_TEST_EQ(hex_text(-std::numeric_limits<double>::denorm_min()), "-0.0000000000001p-1022");
    BOOST_TEST_EQ(hex_text(-std::ldexp(1.0, -1023)), "-0.8p-1022");
    BOOST_TEST_EQ(hex_text(-std::ldexp(1.0, -1023), 3), "-0.800p-1022");

    // Controls: the neighbors that were already right
    BOOST_TEST_EQ(hex_text(std::numeric_limits<double>::denorm_min()), "0.0000000000001p-1022");
    BOOST_TEST_EQ(hex_text(-std::numeric_limits<double>::min()), "-1p-1022");
    BOOST_TEST_EQ(hex_text(-1.5), "-1.8p+0");
    BOOST_TEST_EQ(hex_text(-0.0), "-0p+0");

    // Smallest, a few in between, and the largest subnormal
    const double smallest {std::numeric_limits<double>::denorm_min()};
    const double largest {std::nextafter(std::numeric_limits<double>::min(), 0.0)};
    BOOST_TEST(largest > 0.0 && largest < std::numeric_limits<double>::min());

    check_symmetric(smallest);
    check_symmetric(smallest * 2.0);
    check_symmetric(smallest * 3.0);
    check_symmetric(smallest * 255.0);
    check_symmetric(std::ldexp(1.0, -1030));
    check_symmetric(std::ldexp(1.0, -1023));
    check_symmetric(std::ldexp(3.0, -1024));
    check_symmetric(std::numeric_limits<double>::min() / 3.0);
    check_symmetric(largest);

    check_double_value(smallest);
    check_double_value(smallest * 3.0);
    check_double_value(std::ldexp(1.0, -1023));
    check_double_value(largest);

    // Bit patterns across the subnormal range
    for (int shift {0}; shift < 52; ++shift)
    {
        const std::uint64_t bits {(UINT64_C(1) << shift) | UINT64_C(1)};
        double value {};
        std::memcpy(&value, &bits, sizeof(value));
        check_symmetric(value);
        check_double_value(value);
    }
}

static void test_float()
{
    BOOST_TEST_EQ(hex_text(-std::numeric_limits<float>::denorm_min()), "-0.000002p-126");
    BOOST_TEST_EQ(hex_text(std::numeric_limits<float>::denorm_min()), "0.000002p-126");
    BOOST_TEST_EQ(hex_text(-std::numeric_limits<float>::min()), "-1p-126");
    BOOST_TEST_EQ(hex_text(-1.5F), "-1.8p+0");

    const float smallest {std::numeric_limits<float>::denorm_min()};
    const float largest {std::nextafter(std::numeric_limits<float>::min(), 0.0F)};
    BOOST_TEST(largest > 0.0F && largest < std::numeric_limits<float>::min());

    check_symmetric(smallest);
    check_symmetric(smallest * 2.0F);
    check_symmetric(smallest * 3.0F);
    check_symmetric(smallest * 255.0F);
    check_symmetric(std::ldexp(1.0F, -127));
    check_symmetric(std::numeric_limits<float>::min() / 3.0F);
    check_symmetric(largest);

    check_float_value(smallest);
    check_float_value(smallest * 3.0F);
    check_float_value(std::ldexp(1.0F, -127));
    check_float_value(largest);

    for (int shift {0}; shift < 23; ++shift)
    {
        const std::uint32_t bits {(UINT32_C(1) << shift) | UINT32_C(1)};
        float value {};
        std::memcpy(&value, &bits, sizeof(value));
        check_symmetric(value);
        check_float_value(value);
    }
}

// Checks the sign handling of long double (64 bit aliases double, 80 bit and 128 bit): the text of
// -x is "-" followed by the text of x. It does not check the digits of a binary128 subnormal.
static void test_long_double()
{
    const long double smallest {std::numeric_limits<long double>::denorm_min()};
    const long double largest {std::nextafter(std::numeric_limits<long double>::min(), 0.0L)};
    BOOST_TEST(largest > 0.0L && largest < std::numeric_limits<long double>::min());

    check_symmetric(smallest);
    check_symmetric(smallest * 2.0L);
    check_symmetric(smallest * 3.0L);
    check_symmetric(std::numeric_limits<long double>::min() / 2.0L);
    check_symmetric(std::numeric_limits<long double>::min() / 3.0L);
    check_symmetric(largest);

    // Controls
    check_symmetric(std::numeric_limits<long double>::min());
    check_symmetric(1.5L);
}

#ifdef BOOST_CHARCONV_HAS_FLOAT16

static void test_float16()
{
    const std::float16_t smallest {std::numeric_limits<std::float16_t>::denorm_min()};
    // Not std::nextafter: libstdc++ can call nextafterf16 for it, which glibc 2.39 does not have
    const std::float16_t largest {static_cast<std::float16_t>(std::numeric_limits<std::float16_t>::min() - smallest)};
    BOOST_TEST(largest > smallest && largest < std::numeric_limits<std::float16_t>::min());

    check_symmetric(smallest);
    check_symmetric(smallest * static_cast<std::float16_t>(3));
    check_symmetric(largest);
}

#endif

int main()
{
    test_double();
    test_float();
    test_long_double();

    #ifdef BOOST_CHARCONV_HAS_FLOAT16
    test_float16();
    #endif

    return boost::report_errors();
}
