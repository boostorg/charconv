// Copyright 2026 Matt Borland
// Distributed under the Boost Software License, Version 1.0.
// https://www.boost.org/LICENSE_1_0.txt
//
// to_chars without a precision gives the shortest text, so it must succeed whenever the buffer holds
// that text, in every format, as std::to_chars does. A buffer one byte shorter must give
// errc::value_too_large with ptr == last. Nothing may be written at or past last in either case.

#include <boost/charconv.hpp>
#include <boost/core/lightweight_test.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>

#ifdef BOOST_CHARCONV_HAS_QUADMATH
#include <quadmath.h>
#endif
#include <system_error>

using boost::charconv::chars_format;

constexpr std::size_t array_size = 1024;
constexpr std::size_t max_size = 400;

// Formats value into the first size bytes of a '#' filled array and checks the result against the
// text that a large buffer gives: success with that text when it fits, value_too_large otherwise
template <typename T>
bool check_size(const std::size_t size, const T value, const chars_format fmt, const std::string& text)
{
    static char buf[array_size];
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

    if (size >= text.size())
    {
        return r.ec == std::errc() && r.ptr == buf + text.size() && std::string(buf, r.ptr) == text && untouched;
    }

    return r.ec == std::errc::value_too_large && r.ptr == last && untouched;
}

// Every buffer size from empty to max_size, so the sizes around the text length and around any
// internal threshold are all covered
template <typename T>
void sweep(const T value, const chars_format fmt)
{
    static char big[array_size];
    const boost::charconv::to_chars_result ref = boost::charconv::to_chars(big, big + array_size, value, fmt);
    BOOST_TEST(ref.ec == std::errc());
    const std::string text(big, ref.ptr);

    for (std::size_t size {0}; size <= max_size; ++size)
    {
        const bool ok {check_size(size, value, fmt, text)};
        BOOST_TEST(ok);
        if (!ok)
        {
            std::fprintf(stderr, "  text \"%s\" buffer %u\n", text.c_str(), static_cast<unsigned>(size));
        }
    }
}

template <typename T>
void sweep_shortest_formats(const T value)
{
    sweep(value, chars_format::general);
    sweep(value, chars_format::scientific);
    sweep(value, chars_format::hex);
}

// Checks one exact fit buffer against a literal
template <typename T>
void exact_fit(const T value, const chars_format fmt, const char* expected)
{
    char buf[array_size];
    std::memset(buf, '#', sizeof(buf));
    const std::size_t len {std::strlen(expected)};

    const boost::charconv::to_chars_result r = boost::charconv::to_chars(buf, buf + len, value, fmt);
    BOOST_TEST(r.ec == std::errc());
    BOOST_TEST(r.ptr == buf + len);
    BOOST_TEST_EQ(std::string(buf, r.ptr), std::string(expected));
}

// Literal exact fit checks for the types whose shortest text is exact in every format
template <typename T>
void test_literals(const T zero, const T one, const T one_and_a_half)
{
    exact_fit(one, chars_format::general, "1");
    exact_fit(one, chars_format::scientific, "1e+00");
    exact_fit(one_and_a_half, chars_format::general, "1.5");
    exact_fit(one_and_a_half, chars_format::scientific, "1.5e+00");
    exact_fit(zero, chars_format::general, "0");
    exact_fit(zero, chars_format::scientific, "0e+00");
    exact_fit(static_cast<T>(-one), chars_format::general, "-1");
}

// The sign bit of a value
template <typename T>
bool sign_of(const T value)
{
    return std::signbit(value);
}

// The text of a non-finite value must be one of the known spellings and start with '-' exactly when
// the sign bit is set. When required is not null the text must be exactly that. The sweep then checks
// every buffer size.
template <typename T>
void test_non_finite(const T value, const bool negative, const char* required)
{
    static char big[array_size];
    const chars_format formats[] = {chars_format::general, chars_format::scientific, chars_format::hex};
    for (const chars_format fmt : formats)
    {
        const boost::charconv::to_chars_result ref = boost::charconv::to_chars(big, big + array_size, value, fmt);
        BOOST_TEST(ref.ec == std::errc());
        const std::string text(big, ref.ptr);
        const bool known {text == "nan" || text == "nan(ind)" || text == "-nan(ind)" || text == "nan(snan)" || text == "-nan(snan)" ||
                          text == "inf" || text == "-inf"};
        const bool sign_matches {!text.empty() && (text[0] == '-') == negative};
        const bool exact {required == nullptr || text == required};
        BOOST_TEST(known);
        BOOST_TEST(sign_matches);
        BOOST_TEST(exact);
        if (!known || !sign_matches || !exact)
        {
            std::fprintf(stderr, "  unexpected text \"%s\"\n", text.c_str());
        }

        sweep(value, fmt);
    }
}

// The text of a signaling NaN that is kept exactly when passed by value: binary128 only,
// since an x87 load can quiet a signaling NaN of the other formats
template <typename T>
const char* signaling_text(const bool negative)
{
    return std::numeric_limits<T>::digits == 113 ? (negative ? "-nan(snan)" : "nan(snan)") : nullptr;
}

template <typename T>
void test_quiet_nan(std::true_type)
{
    const T value {std::numeric_limits<T>::quiet_NaN()};
    test_non_finite(value, sign_of(value), nullptr);
    const T negated {static_cast<T>(-value)};
    test_non_finite(negated, sign_of(negated), nullptr);
}

template <typename T>
void test_quiet_nan(std::false_type) {}

template <typename T>
void test_signaling_nan(std::true_type)
{
    const T value {std::numeric_limits<T>::signaling_NaN()};
    test_non_finite(value, sign_of(value), signaling_text<T>(sign_of(value)));
    const T negated {static_cast<T>(-value)};
    test_non_finite(negated, sign_of(negated), signaling_text<T>(sign_of(negated)));
}

template <typename T>
void test_signaling_nan(std::false_type) {}

template <typename T>
void test_infinity(std::true_type)
{
    const T value {std::numeric_limits<T>::infinity()};
    test_non_finite(value, sign_of(value), nullptr);
    const T negated {static_cast<T>(-value)};
    test_non_finite(negated, sign_of(negated), nullptr);
}

template <typename T>
void test_infinity(std::false_type) {}

// Quiet and signaling NaN and infinity with both signs, for the types that have them
// (some standard libraries do not specialize numeric_limits for __float128)
template <typename T>
void test_non_finite_values()
{
    test_infinity<T>(std::integral_constant<bool, std::numeric_limits<T>::has_infinity>());
    test_quiet_nan<T>(std::integral_constant<bool, std::numeric_limits<T>::has_quiet_NaN>());
    test_signaling_nan<T>(std::integral_constant<bool, std::numeric_limits<T>::has_signaling_NaN>());
}

#ifdef BOOST_CHARCONV_HAS_QUADMATH

// Builds a __float128 from its high and low 64 bit words
__float128 make_float128(const std::uint64_t high, const std::uint64_t low)
{
    static_assert(sizeof(__float128) == 2 * sizeof(std::uint64_t), "__float128 must be 128 bits");

    std::uint64_t words[2];
    #if BOOST_CHARCONV_ENDIAN_LITTLE_BYTE
    words[0] = low;
    words[1] = high;
    #else
    words[0] = high;
    words[1] = low;
    #endif

    __float128 value;
    std::memcpy(&value, words, sizeof(value));
    return value;
}

template <>
bool sign_of<__float128>(const __float128 value)
{
    return signbitq(value) != 0;
}

// Not through numeric_limits, which is not specialized for __float128 before GCC 14
template <>
void test_non_finite_values<__float128>()
{
    const __float128 infinity {HUGE_VALQ};
    test_non_finite(infinity, false, nullptr);
    test_non_finite(static_cast<__float128>(-infinity), true, nullptr);

    const __float128 quiet_nan {nanq("")};
    test_non_finite(quiet_nan, false, nullptr);
    test_non_finite(static_cast<__float128>(-quiet_nan), true, nullptr);

    // Quiet bit clear and another mantissa bit set
    const __float128 signaling_nan {make_float128(UINT64_C(0x7FFF400000000000), 0)};
    const __float128 negative_signaling_nan {make_float128(UINT64_C(0xFFFF400000000000), 0)};
    BOOST_TEST(sign_of(signaling_nan) == false);
    BOOST_TEST(sign_of(negative_signaling_nan) == true);
    test_non_finite(signaling_nan, false, "nan(snan)");
    test_non_finite(negative_signaling_nan, true, "-nan(snan)");
}

#endif

template <typename T>
void test_type(const T zero, const T one, const T one_and_a_half, const T tenth)
{
    sweep_shortest_formats(zero);
    sweep_shortest_formats(static_cast<T>(-zero));
    sweep_shortest_formats(one);
    sweep_shortest_formats(static_cast<T>(-one));
    sweep_shortest_formats(one_and_a_half);
    sweep_shortest_formats(tenth);
    sweep_shortest_formats(static_cast<T>(-tenth));

    test_non_finite_values<T>();

    sweep(zero, chars_format::fixed);
    sweep(static_cast<T>(-zero), chars_format::fixed);
    sweep(one, chars_format::fixed);
    sweep(static_cast<T>(-one), chars_format::fixed);
    sweep(one_and_a_half, chars_format::fixed);
    sweep(tenth, chars_format::fixed);
    sweep(static_cast<T>(-tenth), chars_format::fixed);
}

int main()
{
    // The review cases: the buffer is larger than the text but smaller than the worst case
    exact_fit(1.0, chars_format::general, "1");
    exact_fit(1.0F, chars_format::general, "1");
    exact_fit(1.5, chars_format::fixed, "1.5");
    exact_fit(1.0, chars_format::scientific, "1e+00");
    exact_fit(1.0, chars_format::hex, "1p+0");
    exact_fit(1.0, chars_format::fixed, "1");
    exact_fit(1.5F, chars_format::hex, "1.8p+0");
    exact_fit(1.0F, chars_format::hex, "1p+0");
    exact_fit(0.0, chars_format::hex, "0p+0");
    exact_fit(-1.0, chars_format::hex, "-1p+0");
    exact_fit(0.0, chars_format::fixed, "0");

    {
        char buf[16];
        const auto r = boost::charconv::to_chars(buf, buf + sizeof(buf), 1.0);
        BOOST_TEST(r.ec == std::errc());
        BOOST_TEST_EQ(std::string(buf, r.ptr), std::string("1"));
    }

    test_literals<double>(0.0, 1.0, 1.5);
    test_literals<float>(0.0F, 1.0F, 1.5F);

    test_type<double>(0.0, 1.0, 1.5, 0.1);
    test_type<float>(0.0F, 1.0F, 1.5F, 0.1F);
    #ifndef BOOST_CHARCONV_UNSUPPORTED_LONG_DOUBLE
    test_type<long double>(0.0L, 1.0L, 1.5L, 0.1L);
    #endif

    #ifdef BOOST_CHARCONV_HAS_QUADMATH
    test_type<__float128>(static_cast<__float128>(0), static_cast<__float128>(1), static_cast<__float128>(1.5),
                          static_cast<__float128>(0.1));
    #endif

    // The 16 bit types are left out of test_type because their printf fallback passes a 16 bit float
    // through varargs, which gives text that changes from call to call. Restore them once that is fixed.
    // Non-finite values do not use the fallback, so they are still covered.
    #ifdef BOOST_CHARCONV_HAS_FLOAT16
    test_non_finite_values<std::float16_t>();
    #endif

    #ifdef BOOST_CHARCONV_HAS_BRAINFLOAT16
    test_non_finite_values<std::bfloat16_t>();
    #endif

    // Values with long shortest texts, long exponents and the extremes of the range
    const double doubles[] = {0.1 + 0.2, -(0.1 + 0.2), 3.14, 1e22, 1e23, 1.5e-5, 1.2345678901234567e-7, 4.5308530756116623e+105,
                              -4.5308530756116623e+105, 1e-300, 5e-324, 1.7976931348623157e+308, 123456789.0, 1e15, 1e16, 1.2345678901234567e+16,
                              12345678901234567.0, 1.8446744073709552e+19, 2.5e+100, 8.5e-100, 0.001, 1e-5, 0.00012345678901234567};
    for (const double value : doubles)
    {
        sweep_shortest_formats(value);
    }

    const double fixed_doubles[] = {0.1 + 0.2, -(0.1 + 0.2), 3.14, 1e22, 1.5e-5, 1.2345678901234567e-7, 123456789.0, 1e15, 1e16,
                                    12345678901234567.0, 0.001, 0.00012345678901234567, -2.5e+15, 1.0000000000000002, 9007199254740993.0};
    for (const double value : fixed_doubles)
    {
        sweep(value, chars_format::fixed);
    }

    const float floats[] = {0.1F, -2.7638008e+07F, -1.40534165e+17F, 1e-5F, 1.00000012F, 1e-45F, (std::numeric_limits<float>::max)(), 16777216.0F, 1e+10F,
                            1e7F, 9999999.0F, 123456.789F, 1.17549435e-38F};
    for (const float value : floats)
    {
        sweep_shortest_formats(value);
    }

    const float fixed_floats[] = {0.1F, -2.7638008e+07F, 1e-5F, 1.00000012F, 16777216.0F, 123456.789F, 1.2345678e-3F, 1e-45F, (std::numeric_limits<float>::max)()};
    for (const float value : fixed_floats)
    {
        sweep(value, chars_format::fixed);
    }

    // Non-finite values in the formats that print them as words
    const double non_finite[] = {std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::quiet_NaN(), -std::numeric_limits<double>::quiet_NaN()};
    for (const double value : non_finite)
    {
        sweep_shortest_formats(value);
    }

    return boost::report_errors();
}
