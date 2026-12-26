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
    shortest(1.25L, "1.25");
    shortest(-1.25L, "-1.25");
    shortest(1.5L, "1.5");
    shortest(123.0625L, "123.0625");
    shortest(-99.75L, "-99.75");
    shortest(0.5L, "0.5");
    shortest(0.0078125L, "0.0078125");
}

#endif

int main()
{
    #ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE
    test_shortest();
    #endif

    return boost::report_errors();
}
