// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars of negative builtin 128-bit values in every base. Older libstdc++ in strict
// mode does not specialize numeric_limits for __int128, and the any-base path then wrote
// a negative value as its two's complement bit pattern with no sign.

#include <boost/charconv.hpp>

#ifdef BOOST_CHARCONV_HAS_INT128

#include <boost/core/lightweight_test.hpp>
#include <system_error>

namespace {

using boost::int128_type;
using boost::uint128_type;

constexpr uint128_type int128_max_magnitude {~static_cast<uint128_type>(0) >> 1};

// Formats value into buffer and null terminates it
void format(char (&buffer)[132], const int128_type value, const int base)
{
    const auto r = boost::charconv::to_chars(buffer, buffer + sizeof(buffer) - 1, value, base);
    BOOST_TEST(r.ec == std::errc());
    *r.ptr = '\0';
}

// The expected spelling of -magnitude: a '-' and then the unsigned digits
void check(const int128_type value, const uint128_type magnitude, const int base)
{
    char expected[132] {};
    expected[0] = '-';
    const auto r = boost::charconv::to_chars(expected + 1, expected + sizeof(expected) - 1, magnitude, base);
    BOOST_TEST(r.ec == std::errc());
    *r.ptr = '\0';

    char actual[132] {};
    format(actual, value, base);

    BOOST_TEST_CSTR_EQ(actual, expected);
}

} // namespace

int main()
{
    const int128_type int128_max {static_cast<int128_type>(int128_max_magnitude)};
    const int128_type int128_min {static_cast<int128_type>(-int128_max - 1)};

    // Literal spellings that do not depend on the unsigned path
    {
        char buffer[132] {};

        format(buffer, static_cast<int128_type>(-1), 16);
        BOOST_TEST_CSTR_EQ(buffer, "-1");

        format(buffer, static_cast<int128_type>(-255), 16);
        BOOST_TEST_CSTR_EQ(buffer, "-ff");

        format(buffer, static_cast<int128_type>(-8), 8);
        BOOST_TEST_CSTR_EQ(buffer, "-10");

        format(buffer, int128_min, 16);
        BOOST_TEST_CSTR_EQ(buffer, "-80000000000000000000000000000000");

        format(buffer, int128_min, 2);
        BOOST_TEST_CSTR_EQ(buffer, "-1"
            "0000000000000000000000000000000000000000000000000000000000000000"
            "000000000000000000000000000000000000000000000000000000000000000");
    }

    for (int base {2}; base <= 36; ++base)
    {
        check(static_cast<int128_type>(-1), 1U, base);
        check(static_cast<int128_type>(-12345), 12345U, base);
        check(static_cast<int128_type>(-int128_max), int128_max_magnitude, base);
        check(int128_min, int128_max_magnitude + 1U, base);
    }

    return boost::report_errors();
}

#else

int main()
{
    return 0;
}

#endif
