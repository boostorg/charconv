// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars with a precision near INT_MAX must succeed, and write the exact text, when the buffer
// holds it. The text is 2 GiB or more, so this test allocates 2 GiB and writes about 8 GiB in
// total. It is opt-in: the Jamfile declares it explicit, so it is built only when named:
//
//   b2 libs/charconv/test//to_chars_float_huge_precision
//
// The default overflow checks are in to_chars_float_precision_overflow.cpp.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#if defined(BOOST_CHARCONV_HUGE_BUFFER_TEST) && SIZE_MAX > UINT64_C(0xFFFFFFFF)

using boost::charconv::chars_format;

static constexpr int int_max = std::numeric_limits<int>::max();

// The text must be prefix, then zeros_count zeros, then suffix, and nothing else
static bool text_is(const char* buffer, const std::ptrdiff_t length, const char* prefix, const std::size_t zeros_count, const char* suffix)
{
    const std::size_t prefix_length {std::strlen(prefix)};
    const std::size_t suffix_length {std::strlen(suffix)};

    if (static_cast<std::size_t>(length) != prefix_length + zeros_count + suffix_length ||
        std::memcmp(buffer, prefix, prefix_length) != 0 ||
        std::memcmp(buffer + prefix_length + zeros_count, suffix, suffix_length) != 0)
    {
        return false;
    }

    for (std::size_t i {prefix_length}; i < prefix_length + zeros_count; ++i)
    {
        if (buffer[i] != '0')
        {
            return false;
        }
    }

    return true;
}

int main()
{
    // Long enough for every text below (the longest has 2147483653 characters)
    const std::size_t capacity {2147487744U};
    char* const buffer {static_cast<char*>(std::malloc(capacity))};

    if (buffer == nullptr)
    {
        std::fprintf(stderr, "skipped: cannot allocate a 2 GiB buffer\n");
        return 0;
    }

    // Scientific, precision INT_MAX - 6 is the last one whose size sum fits an int
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + capacity, 1.5, chars_format::scientific, int_max - 6);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "1.5", static_cast<std::size_t>(int_max - 6 - 1), "e+00"));
    }

    // Scientific, precision INT_MAX - 5: 2147483648 characters
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + capacity, 1.5, chars_format::scientific, int_max - 5);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "1.5", static_cast<std::size_t>(int_max - 5 - 1), "e+00"));
    }

    // Scientific, precision INT_MAX: 2147483653 characters
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + capacity, 1.5, chars_format::scientific, int_max);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "1.5", static_cast<std::size_t>(int_max - 1), "e+00"));
    }

    // Fixed with a non-negative exponent, precision INT_MAX: 2147483649 characters
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + capacity, 1.5, chars_format::fixed, int_max);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "1.5", static_cast<std::size_t>(int_max - 1), ""));
    }

    // Fixed with a negative exponent, precision INT_MAX: 2147483649 characters
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + capacity, 0.5, chars_format::fixed, int_max);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "0.5", static_cast<std::size_t>(int_max - 1), ""));
    }

    // Hex with precision INT_MAX and a buffer of exactly INT_MAX bytes: the text needs INT_MAX + 5
    // characters, so the call must fail and must not write past last. The bytes after last are
    // filled with '#' and have to stay that way.
    {
        constexpr std::size_t guard_length {4096U};
        const std::size_t length {static_cast<std::size_t>(int_max)};
        char* const last {buffer + length};

        for (int i {0}; i < 2; ++i)
        {
            // Precision INT_MAX, then INT_MAX - 3 which needs INT_MAX + 1 characters
            const int precision {i == 0 ? int_max : int_max - 3};
            std::memset(last, '#', guard_length);

            const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, last, 1.5, chars_format::hex, precision);
            BOOST_TEST(r.ec == std::errc::value_too_large);
            BOOST_TEST(r.ptr == last);

            bool guard_intact {true};
            for (std::size_t j {0}; j < guard_length; ++j)
            {
                guard_intact = guard_intact && last[j] == '#';
            }
            BOOST_TEST(guard_intact);
        }
    }

    // Hex, precision INT_MAX, a buffer of INT_MAX + 5 bytes: "1.8", INT_MAX - 1 zeros, "p+0"
    {
        const boost::charconv::to_chars_result r = boost::charconv::to_chars(buffer, buffer + static_cast<std::size_t>(int_max) + 5U, 1.5, chars_format::hex, int_max);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST(text_is(buffer, r.ptr - buffer, "1.8", static_cast<std::size_t>(int_max - 1), "p+0"));
    }

    std::free(buffer);

    return boost::report_errors();
}

#else

int main()
{
    std::fprintf(stderr, "skipped: needs BOOST_CHARCONV_HUGE_BUFFER_TEST and a 64 bit size_t\n");
    return 0;
}

#endif
