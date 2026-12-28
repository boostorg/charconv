// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars of a long double with a fraction. The expected text is written out, because printf on
// some platforms does not support long double. Every value is exact in binary.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cstddef>
#include <cstring>
#include <string>

using boost::charconv::chars_format;

#ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE

static void shortest(const long double value, const char* expected)
{
    char buffer[6000];

    const auto general = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value);
    BOOST_TEST(general.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, general.ptr), std::string(expected));

    const auto fixed = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, chars_format::fixed);
    BOOST_TEST(fixed.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, fixed.ptr), std::string(expected));

    // The text is formatted in a local buffer first when the buffer is small
    const auto small = boost::charconv::to_chars(buffer, buffer + std::strlen(expected), value, chars_format::fixed);
    BOOST_TEST(small.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, small.ptr), std::string(expected));
}

static void test_shortest()
{
    // binary128 has no explicit leading bit
    shortest(1.0L, "1");
    shortest(123.0L, "123");
    shortest(100.5L, "100.5");
    shortest(1.25L, "1.25");
    shortest(-1.25L, "-1.25");
    shortest(1.5L, "1.5");
    shortest(123.0625L, "123.0625");
    shortest(-99.75L, "-99.75");
    shortest(0.5L, "0.5");
    shortest(0.0078125L, "0.0078125");
}

// A buffer below this size may be rejected even if the text fits, see get_real_precision
static constexpr std::size_t always_accepted = 33;

// Formats into every buffer size up to one more than the text and checks the bytes after the buffer
static void padded(const long double value, const int precision, const char* expected)
{
    const std::size_t length = std::strlen(expected);

    char buffer[128];
    const auto r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer), value, chars_format::fixed, precision);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST_EQ(std::string(buffer, r.ptr), std::string(expected));

    for (std::size_t size = 1; size <= length + 1; ++size)
    {
        std::memset(buffer, '#', sizeof(buffer));
        const auto short_r = boost::charconv::to_chars(buffer, buffer + size, value, chars_format::fixed, precision);

        if (short_r.ec == std::errc())
        {
            BOOST_TEST_EQ(std::string(buffer, short_r.ptr), std::string(expected));
        }
        else
        {
            BOOST_TEST(short_r.ec == std::errc::value_too_large);
            BOOST_TEST(size < length || size < always_accepted);
        }

        BOOST_TEST_EQ(std::string(buffer + size, buffer + sizeof(buffer)), std::string(sizeof(buffer) - size, '#'));
    }
}

static void test_padded()
{
    // The zeros go after the last digit
    padded(1.25L, 2, "1.25");
    padded(1.25L, 5, "1.25000");
    padded(-1.25L, 5, "-1.25000");
    padded(99.75L, 20, "99.75000000000000000000");
    padded(123.0625L, 8, "123.06250000");
    padded(-123.0625L, 20, "-123.06250000000000000000");

    // The sign and the decimal point count towards the size
    padded(-1.5L, 20, "-1.50000000000000000000");
    padded(-0.5L, 20, "-0.50000000000000000000");
    padded(-0.0078125L, 20, "-0.00781250000000000000");
    padded(100.0L, 20, "100.00000000000000000000");
    padded(-100.0L, 20, "-100.00000000000000000000");
    padded(-10000000000.0L, 8, "-10000000000.00000000");
    padded(-123.0L, 20, "-123.00000000000000000000");

    // Long enough that every size that holds the text is accepted
    padded(-1.25L, 40, "-1.2500000000000000000000000000000000000000");
    padded(123.0L, 40, "123.0000000000000000000000000000000000000000");
    padded(-100.0L, 40, "-100.0000000000000000000000000000000000000000");
    padded(-0.5L, 40, "-0.5000000000000000000000000000000000000000");
}

// A buffer that is too small gives value_too_large and never a pointer past the end of the buffer
static void scientific(const long double value, const int precision)
{
    char expected[128];
    const auto full = boost::charconv::to_chars(expected, expected + sizeof(expected), value, chars_format::scientific, precision);
    BOOST_TEST(full.ec == std::errc());
    const std::string expected_text(expected, full.ptr);

    for (std::size_t size = 1; size <= expected_text.size() + 2; ++size)
    {
        char buffer[128];
        std::memset(buffer, '#', sizeof(buffer));
        const auto r = boost::charconv::to_chars(buffer, buffer + size, value, chars_format::scientific, precision);
        BOOST_TEST_EQ(std::string(buffer + size, buffer + sizeof(buffer)), std::string(sizeof(buffer) - size, '#'));

        if (r.ec == std::errc() && BOOST_TEST(r.ptr <= buffer + size))
        {
            BOOST_TEST_EQ(std::string(buffer, r.ptr), expected_text);
        }
        else
        {
            BOOST_TEST(r.ec == std::errc::value_too_large);
            BOOST_TEST(r.ptr == buffer + size);
            // The printf fallback needs one more byte for the null terminator
            BOOST_TEST(size <= expected_text.size() || size < always_accepted);
        }
    }
}

static void test_scientific()
{
    scientific(1.5L, 17);
    scientific(-1.5L, 25);
    scientific(0.0078125L, 40);

    // As many digits as the type holds, so the exponent is what does not fit
    scientific(3.14159265358979323846L, 17);
    scientific(-2.71828182845904523536L, 17);
    scientific(-1.2345678901234567e-300L, 16);
    scientific(-1.2345678901234567e-30L, 17);
}

#endif

int main()
{
    #ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE
    test_shortest();
    test_padded();
    test_scientific();
    #endif

    return boost::report_errors();
}
