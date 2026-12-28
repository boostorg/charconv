// Copyright 2025 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// See: https://github.com/boostorg/charconv/issues/282

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cstring>
#include <initializer_list>

template <std::size_t size>
void test_no_format()
{
    char buffer[size];
    const auto r = boost::charconv::to_chars(buffer, buffer + size, 0.1);
    if (BOOST_TEST(r))
    {
        *r.ptr = '\0';
        BOOST_TEST_CSTR_EQ(buffer, "0.1");
    }
}

template <std::size_t size>
void test_with_format()
{
    char buffer[size];
    const auto r = boost::charconv::to_chars(buffer, buffer + size, 0.1, boost::charconv::chars_format::general);
    if (BOOST_TEST(r))
    {
        *r.ptr = '\0';
        BOOST_TEST_CSTR_EQ(buffer, "0.1");
    }
}

template <std::size_t size, typename T>
void test_smaller(const T value, const char* res)
{
    char buffer[size];
    const auto r = boost::charconv::to_chars(buffer, buffer + size, value, boost::charconv::chars_format::general);
    if (BOOST_TEST(r))
    {
        *r.ptr = '\0';
        BOOST_TEST_CSTR_EQ(buffer, res);
    }
}

template <typename T, std::size_t N>
void test_short_field(T value, const char (&expected)[N])
{
    char buffer[10];
    const auto fmt = boost::charconv::chars_format::general;
    for (const auto size : {sizeof(buffer), N - 1})
    {
        const auto r = boost::charconv::to_chars(buffer, buffer + size, value, fmt);
        if (BOOST_TEST(r))
        {
            BOOST_TEST(r.ptr == buffer + N - 1);
            BOOST_TEST(std::memcmp(buffer, expected, N - 1) == 0);
        }
    }
    const auto r = boost::charconv::to_chars(buffer, buffer + N - 2, value, fmt);
    BOOST_TEST(r.ec == std::errc::value_too_large);
    BOOST_TEST(r.ptr == buffer + N - 2);
}

int main()
{
    test_no_format<20>();
    test_no_format<100>();
    test_no_format<boost::charconv::limits<double>::max_chars10>();

    test_with_format<20>();
    test_with_format<100>();
    test_with_format<boost::charconv::limits<double>::max_chars10>();

    // The following match the behavior of GCC 15.2

    // 0.01 vs 1e-02
    test_smaller<20>(0.01, "0.01");
    test_smaller<100>(0.01, "0.01");
    test_smaller<boost::charconv::limits<double>::max_chars10>(0.01, "0.01");

    // 0.001 vs 1e-03
    test_smaller<20>(0.001, "0.001");
    test_smaller<100>(0.001, "0.001");
    test_smaller<boost::charconv::limits<double>::max_chars10>(0.001, "0.001");

    // 0.0001 vs 1e-04
    test_smaller<20>(0.0001, "0.0001");
    test_smaller<100>(0.0001, "0.0001");
    test_smaller<boost::charconv::limits<double>::max_chars10>(0.0001, "0.0001");

    // 0.00001 vs 1e-05
    test_smaller<20>(0.00001, "1e-05");
    test_smaller<100>(0.00001, "1e-05");
    test_smaller<boost::charconv::limits<double>::max_chars10>(0.00001, "1e-05");

    // General format switches to scientific notation below 1e-4.
    test_smaller<20>(0.0001f, "0.0001");
    test_smaller<20>(0.00002f, "2e-05");
    test_smaller<20>(0.00002, "2e-05");
    test_smaller<20>(-0.000099, "-9.9e-05");
    test_short_field(0.00002f, "2e-05");
    test_short_field(-0.000099f, "-9.9e-05");
    test_short_field(0.00002, "2e-05");
    test_short_field(-0.000099, "-9.9e-05");

    return boost::report_errors();
}
