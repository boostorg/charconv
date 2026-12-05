// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// The extremes of the builtin 128-bit types, and one past them, in every base.
// Outside GNU mode the signed overflow bound used to be doubled for bases other
// than 10, so 2^127 parsed as INT128_MIN and -(2^127 + 1) as INT128_MAX.
// The texts are built in a char buffer: "-" + std::string trips GCC 12 -Wrestrict at -O3.

#include <boost/charconv.hpp>

#ifdef BOOST_CHARCONV_HAS_INT128

#include <boost/core/lightweight_test.hpp>
#include <system_error>
#include <string>

namespace
{

using boost::int128_type;
using boost::uint128_type;

constexpr uint128_type uint128_max {~static_cast<uint128_type>(0)};
constexpr uint128_type int128_max_magnitude {uint128_max >> 1};

// Digits of v in the given base from the unsigned to_chars overload, with an optional
// leading '-' and trailing '0'
std::string to_text(const uint128_type v, const int base, const bool negative = false, const bool append_zero = false)
{
    char buffer[132] {};
    char* first {buffer};
    if (negative)
    {
        *first++ = '-';
    }

    auto r = boost::charconv::to_chars(first, buffer + sizeof(buffer) - 1, v, base);
    BOOST_TEST(r.ec == std::errc());
    if (append_zero)
    {
        *r.ptr++ = '0';
    }

    return std::string {buffer, r.ptr};
}

// Parses text and checks the result code, that every character was consumed,
// and on success the value; on failure the value must be left untouched.
template <typename T>
void check(const std::string& text, const int base, const std::errc expected_ec, const T expected_value)
{
    const T sentinel {static_cast<T>(42)};
    T value {sentinel};
    const auto r = boost::charconv::from_chars(text.data(), text.data() + text.size(), value, base);

    BOOST_TEST(r.ec == expected_ec);
    BOOST_TEST(r.ptr == text.data() + text.size());

    if (expected_ec == std::errc())
    {
        BOOST_TEST(value == expected_value);
    }
    else
    {
        BOOST_TEST(value == sentinel);
    }
}

void test_unsigned(const int base)
{
    check<uint128_type>(to_text(uint128_max, base), base, std::errc(), uint128_max);

    // One digit too many, and the smallest multiple of base above max
    check<uint128_type>(to_text(uint128_max, base, false, true), base, std::errc::result_out_of_range, 0);

    const std::string past_max_text {to_text(uint128_max / static_cast<uint128_type>(base) + 1, base, false, true)};
    check<uint128_type>(past_max_text, base, std::errc::result_out_of_range, 0);
}

void test_signed(const int base)
{
    const int128_type int128_max {static_cast<int128_type>(int128_max_magnitude)};
    const int128_type int128_min {-int128_max - 1};

    check<int128_type>(to_text(int128_max_magnitude, base), base, std::errc(), int128_max);
    check<int128_type>(to_text(int128_max_magnitude + 1, base, true), base, std::errc(), int128_min);

    check<int128_type>(to_text(int128_max_magnitude + 1, base), base, std::errc::result_out_of_range, 0);
    check<int128_type>(to_text(int128_max_magnitude + 2, base, true), base, std::errc::result_out_of_range, 0);
    check<int128_type>(to_text(uint128_max, base), base, std::errc::result_out_of_range, 0);
    check<int128_type>(to_text(uint128_max, base, true), base, std::errc::result_out_of_range, 0);
}

} // namespace

int main()
{
    for (int base {2}; base <= 36; ++base)
    {
        test_unsigned(base);
        test_signed(base);
    }

    return boost::report_errors();
}

#else

int main()
{
    return 0;
}

#endif
