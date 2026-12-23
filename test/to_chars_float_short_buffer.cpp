// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// A buffer that is too small for the text must give errc::value_too_large with ptr == last and
// must not be written past last. The short buffer is the front of a larger array filled with '#',
// so a write past last stays inside the array and the test has no undefined behavior.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <system_error>

using boost::charconv::chars_format;

constexpr std::size_t array_size = 128;

// True when the call reported value_too_large, returned ptr == last and left every byte past last untouched
template <typename T>
bool rejected_in_bounds(const std::size_t size, const T value, const chars_format fmt)
{
    char buf[array_size];
    std::memset(buf, '#', sizeof(buf));
    char* const last {buf + size};

    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buf, last, value, fmt);

    bool untouched {true};
    for (std::size_t i {size}; i < array_size; ++i)
    {
        if (buf[i] != '#')
        {
            untouched = false;
        }
    }

    return r.ec == std::errc::value_too_large && r.ptr == last && untouched;
}

template <typename T>
bool rejected_in_bounds(const std::size_t size, const T value, const chars_format fmt, const int precision)
{
    char buf[array_size];
    std::memset(buf, '#', sizeof(buf));
    char* const last {buf + size};

    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buf, last, value, fmt, precision);

    bool untouched {true};
    for (std::size_t i {size}; i < array_size; ++i)
    {
        if (buf[i] != '#')
        {
            untouched = false;
        }
    }

    return r.ec == std::errc::value_too_large && r.ptr == last && untouched;
}

// Formats value with a large buffer; returns the text
template <typename T>
std::string reference_text(const T value, const chars_format fmt)
{
    char buf[array_size];
    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buf, buf + array_size, value, fmt);
    BOOST_TEST(r.ec == std::errc());
    return std::string(buf, r.ptr);
}

// Every buffer one byte shorter than the text, down to an empty one, must be rejected in bounds
template <typename T>
void sweep(const T value, const chars_format fmt)
{
    const std::string text {reference_text(value, fmt)};
    for (std::size_t size {0}; size < text.size(); ++size)
    {
        const bool ok {rejected_in_bounds(size, value, fmt)};
        BOOST_TEST(ok);
        if (!ok)
        {
            std::fprintf(stderr, "  text \"%s\" buffer %u\n", text.c_str(), static_cast<unsigned>(size));
        }
    }
}

template <typename T>
void sweep_all_formats(const T value)
{
    sweep(value, chars_format::general);
    sweep(value, chars_format::scientific);
    sweep(value, chars_format::hex);
}

int main()
{
    // Control: fixed with a precision is checked correctly ("3.14" needs 4 bytes)
    BOOST_TEST(rejected_in_bounds(3, 3.14, chars_format::fixed, 2));

    // Hex zero: "0p+0" needs 4 bytes, "-0p+0" needs 5
    BOOST_TEST(rejected_in_bounds(1, 0.0, chars_format::hex));
    BOOST_TEST(rejected_in_bounds(3, 0.0, chars_format::hex));
    BOOST_TEST(rejected_in_bounds(3, 0.0F, chars_format::hex));
    BOOST_TEST(rejected_in_bounds(4, -0.0, chars_format::hex));
    BOOST_TEST(rejected_in_bounds(1, -0.0F, chars_format::hex));
    BOOST_TEST(rejected_in_bounds(2, 0.0, chars_format::hex, 3));
    BOOST_TEST(rejected_in_bounds(3, 0.0F, chars_format::hex, 3));

    // Shortest scientific with 17 digits: "3.0000000000000004e-01" needs 22 bytes
    BOOST_TEST(rejected_in_bounds(21, 0.1 + 0.2, chars_format::scientific));
    BOOST_TEST(rejected_in_bounds(20, 0.1 + 0.2, chars_format::scientific));

    // Shortest general with a three digit exponent: "4.5308530756116623e+105" needs 23 bytes
    BOOST_TEST(rejected_in_bounds(22, 4.5308530756116623e+105, chars_format::general));
    BOOST_TEST(rejected_in_bounds(22, 4.5308530756116623e+105, chars_format::scientific));
    BOOST_TEST(rejected_in_bounds(23, -4.5308530756116623e+105, chars_format::general));

    // Shortest scientific, float: "-2.7638008e+07" needs 14 bytes
    BOOST_TEST(rejected_in_bounds(13, -2.7638008e+07F, chars_format::scientific));
    BOOST_TEST(rejected_in_bounds(12, -2.7638008e+07F, chars_format::scientific));

    // Shortest general, float, outside the fixed range: "-1.40534165e+17" needs 15 bytes
    BOOST_TEST(rejected_in_bounds(14, -1.40534165e+17F, chars_format::general));

    // Whole sweeps over values that reach the sibling branches (float and double, short and long
    // significands, negative and positive exponents with two and three digits, zero)
    const double doubles[] = {0.0, -0.0, 0.1 + 0.2, -(0.1 + 0.2), 1.0, 1e22, 1e23, 1.5e-5, 1.2345678901234567e-7,
                              4.5308530756116623e+105, -4.5308530756116623e+105, 1e-300, 5e-324, 1.7976931348623157e+308,
                              123456789.0, 1.25, 2.5e+100, 8.5e-100};
    for (const double value : doubles)
    {
        sweep_all_formats(value);
    }

    const double fixed_doubles[] = {0.0, -0.0, 1.0, 0.1 + 0.2, 123456789.0, 1.2345678901234567e-3, -2.5e+15};
    for (const double value : fixed_doubles)
    {
        sweep(value, chars_format::fixed);
    }

    const float floats[] = {0.0F, -0.0F, 1.0F, 0.1F, -2.7638008e+07F, -1.40534165e+17F, 1e-5F, 1.00000012F, 1e-45F,
                            (std::numeric_limits<float>::max)(), 16777216.0F, 1.5F, 1e+10F};
    for (const float value : floats)
    {
        sweep_all_formats(value);
    }

    const float fixed_floats[] = {0.0F, -0.0F, 1.0F, 0.1F, 123456.0F, 1.2345678e-3F};
    for (const float value : fixed_floats)
    {
        sweep(value, chars_format::fixed);
    }

    return boost::report_errors();
}
