// Copyright 2027 Vibhor Aggarwal
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars(chars_format::hex) of zero must write "0p+0" with the sign of the value, and a precision
// must add that many zeros after the point as it does for other values ("0.000p+0" for 3).

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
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

template <typename T>
static void test_zero(const T zero)
{
    const T negative_zero {-zero};

    BOOST_TEST_EQ(hex_text(zero), "0p+0");
    BOOST_TEST_EQ(hex_text(negative_zero), "-0p+0");

    BOOST_TEST_EQ(hex_text(zero, 0), "0p+0");
    BOOST_TEST_EQ(hex_text(negative_zero, 0), "-0p+0");
    BOOST_TEST_EQ(hex_text(zero, 1), "0.0p+0");
    BOOST_TEST_EQ(hex_text(negative_zero, 1), "-0.0p+0");
    BOOST_TEST_EQ(hex_text(zero, 3), "0.000p+0");
    BOOST_TEST_EQ(hex_text(negative_zero, 3), "-0.000p+0");
    BOOST_TEST_EQ(hex_text(zero, 20), "0.00000000000000000000p+0");
}

// Controls: non-zero values with the same precisions
template <typename T>
static void test_one()
{
    BOOST_TEST_EQ(hex_text(static_cast<T>(1), 3), "1.000p+0");
    BOOST_TEST_EQ(hex_text(static_cast<T>(-1), 0), "-1p+0");
}

// A buffer that is one character short of the text is rejected
static void test_short_buffer()
{
    char buffer[8] {};

    auto r = boost::charconv::to_chars(buffer, buffer + 7, -0.0, chars_format::hex, 2);
    BOOST_TEST(r.ec == std::errc::value_too_large);

    r = boost::charconv::to_chars(buffer, buffer + 8, -0.0, chars_format::hex, 2);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, r.ptr), "-0.00p+0");
}

int main()
{
    test_zero(0.0F);
    test_zero(0.0);

    #ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE
    test_zero(0.0L);
    #endif

    #ifdef BOOST_CHARCONV_HAS_QUADMATH
    test_zero(static_cast<__float128>(0));
    #endif

    #ifdef BOOST_CHARCONV_HAS_FLOAT16
    test_zero(static_cast<std::float16_t>(0));
    #endif

    #ifdef BOOST_CHARCONV_HAS_BRAINFLOAT16
    test_zero(static_cast<std::bfloat16_t>(0));
    #endif

    test_one<float>();
    test_one<double>();

    test_short_buffer();

    return boost::report_errors();
}
