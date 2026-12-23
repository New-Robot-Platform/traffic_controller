#ifndef UINT128_H
#define UINT128_H

/*
 * uint128.h | C99 / C++11
 *
 *   uint128_t x = u128_make(1, 0);       // 2^64, high word first
 *   char buf[U128_STR_SIZE];
 *   if (u128_parse("0xffff", 0, &x))
 *       u128_format(u128_add(x, U128_ONE), 10, buf, sizeof buf);
 *
 *   // C++11
 *   uint128 a = 42, b("0x10000000000000000");
 *   auto y = (a << 64) + b;
 *   uint128_t raw = y;  // use uint128_t in extern "C" declarations
 *
 * Arithmetic wraps modulo 2^128. Shifts >= 128 yield zero.
 * Division and remainder by zero yield zero. Use u128_divmod to detect it.
 * Define U128_PORTABLE before inclusion to disable compiler extensions.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C++" {
#include <ostream>

#if __cplusplus >= 201402L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201402L)
#include <atomic>
#endif  // __cplusplus >= 201402L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201402L)

#define U128_INLINE inline
#define U128_CONSTEXPR inline constexpr
#else
#define U128_INLINE static inline
#define U128_CONSTEXPR static inline
#endif

/* Keep this an aggregate so C and C++ can pass the same structure by value. */
typedef struct uint128_t {
    uint64_t hi, lo;
#ifdef __cplusplus
    explicit constexpr operator bool() const { return (hi | lo) != 0; }
    explicit constexpr operator uint64_t() const { return lo; }
#endif
} uint128_t;

#ifdef __cplusplus
#define U128_INIT(h, l) uint128_t{(uint64_t)(h), (uint64_t)(l)}
#else
#define U128_INIT(h, l) ((uint128_t){(uint64_t)(h), (uint64_t)(l)})
#endif

#define U128_ZERO U128_INIT(0, 0)
#define U128_ONE  U128_INIT(0, 1)
#define U128_MAX  U128_INIT(UINT64_MAX, UINT64_MAX)
#define U128_STR_SIZE 129  /* 128 binary digits and the terminating NUL */

U128_CONSTEXPR uint128_t u128_make(uint64_t hi, uint64_t lo) {
    return U128_INIT(hi, lo);
}
U128_CONSTEXPR uint128_t u128_from64(uint64_t x) { return u128_make(0, x); }
U128_CONSTEXPR int u128_is_zero(uint128_t x) { return (x.hi | x.lo) == 0; }
U128_CONSTEXPR int u128_cmp(uint128_t a, uint128_t b) {
    return a.hi != b.hi ? (a.hi > b.hi ? 1 : -1) : (a.lo > b.lo) - (a.lo < b.lo);
}

U128_CONSTEXPR uint128_t u128_add(uint128_t a, uint128_t b) {
    return u128_make(a.hi + b.hi + (a.lo + b.lo < a.lo), a.lo + b.lo);
}
U128_CONSTEXPR uint128_t u128_sub(uint128_t a, uint128_t b) {
    return u128_make(a.hi - b.hi - (a.lo < b.lo), a.lo - b.lo);
}
U128_CONSTEXPR uint128_t u128_neg(uint128_t x) { return u128_sub(U128_ZERO, x); }

/* Exact 64 x 64 -> 128 product, using four 32-bit products on portable C. */
U128_INLINE uint128_t u128_mul64(uint64_t a, uint64_t b) {
#if defined(__SIZEOF_INT128__) && !defined(U128_PORTABLE)
    __extension__ typedef unsigned __int128 u128_wide;
    const u128_wide p = (u128_wide)a * b;
    return u128_make((uint64_t)(p >> 64), (uint64_t)p);
#else
    const uint64_t al = (uint32_t)a, ah = a >> 32;
    const uint64_t bl = (uint32_t)b, bh = b >> 32;
    const uint64_t p = al * bl;
    const uint64_t t = ah * bl + (p >> 32);
    const uint64_t u = al * bh + (uint32_t)t;
    return u128_make(ah * bh + (t >> 32) + (u >> 32), (u << 32) | (uint32_t)p);
#endif
}

U128_INLINE uint128_t u128_mul(uint128_t a, uint128_t b) {
    uint128_t p = u128_mul64(a.lo, b.lo);
    p.hi += a.hi * b.lo + a.lo * b.hi;
    return p;
}

/* These always store the wrapped result in *out and return 1 on overflow. */
U128_INLINE int u128_add_overflow(uint128_t a, uint128_t b, uint128_t *out) {
    *out = u128_add(a, b);
    return u128_cmp(*out, a) < 0;
}
U128_INLINE int u128_sub_overflow(uint128_t a, uint128_t b, uint128_t *out) {
    *out = u128_sub(a, b);
    return u128_cmp(a, b) < 0;
}
U128_INLINE int u128_mul_overflow(uint128_t a, uint128_t b, uint128_t *out) {
    const uint128_t x = u128_mul64(a.hi, b.lo);
    const uint128_t y = u128_mul64(a.lo, b.hi);
    const uint64_t cross = x.lo + y.lo;
    *out = u128_mul64(a.lo, b.lo);
    out->hi += cross;
    return (a.hi && b.hi) || x.hi || y.hi || cross < x.lo || out->hi < cross;
}

U128_CONSTEXPR uint128_t u128_and(uint128_t a, uint128_t b) {
    return u128_make(a.hi & b.hi, a.lo & b.lo);
}
U128_CONSTEXPR uint128_t u128_or(uint128_t a, uint128_t b) {
    return u128_make(a.hi | b.hi, a.lo | b.lo);
}
U128_CONSTEXPR uint128_t u128_xor(uint128_t a, uint128_t b) {
    return u128_make(a.hi ^ b.hi, a.lo ^ b.lo);
}
U128_CONSTEXPR uint128_t u128_not(uint128_t x) { return u128_make(~x.hi, ~x.lo); }
U128_CONSTEXPR uint128_t u128_shl(uint128_t x, uint64_t n) {
    return n == 0 ? x : n >= 128 ? U128_ZERO :
           n >= 64 ? u128_make(x.lo << (n - 64), 0) :
           u128_make((x.hi << n) | (x.lo >> (64 - n)), x.lo << n);
}
U128_CONSTEXPR uint128_t u128_shr(uint128_t x, uint64_t n) {
    return n == 0 ? x : n >= 128 ? U128_ZERO :
           n >= 64 ? u128_from64(x.hi >> (n - 64)) :
           u128_make(x.hi >> n, (x.lo >> n) | (x.hi << (64 - n)));
}
U128_CONSTEXPR uint128_t u128_rotl(uint128_t x, uint64_t n) {
    return u128_or(u128_shl(x, n % 128), u128_shr(x, 128 - n % 128));
}
U128_CONSTEXPR uint128_t u128_rotr(uint128_t x, uint64_t n) {
    return u128_rotl(x, 128 - n % 128);
}

/* Both zero counts return 128 for zero. Never call a builtin with zero. */
U128_INLINE unsigned u128_clz(uint128_t x) {
    uint64_t v = x.hi ? x.hi : x.lo;
    unsigned n = x.hi ? 0u : 64u;
    if (!v) return 128;
#if (defined(__GNUC__) || defined(__clang__)) && !defined(U128_PORTABLE)
    return n + (unsigned)__builtin_clzll(v);
#else
    if (!(v >> 32)) { n += 32; v <<= 32; }
    if (!(v >> 48)) { n += 16; v <<= 16; }
    if (!(v >> 56)) { n += 8;  v <<= 8; }
    if (!(v >> 60)) { n += 4;  v <<= 4; }
    if (!(v >> 62)) { n += 2;  v <<= 2; }
    return n + (unsigned)!(v >> 63);
#endif
}

U128_INLINE unsigned u128_ctz(uint128_t x) {
    if (u128_is_zero(x)) return 128;
    return 127 - u128_clz(u128_and(x, u128_neg(x)));
}

U128_INLINE unsigned u128_popcount(uint128_t x) {
#if (defined(__GNUC__) || defined(__clang__)) && !defined(U128_PORTABLE)
    return (unsigned)(__builtin_popcountll(x.hi) + __builtin_popcountll(x.lo));
#else
    unsigned n = 0;
    while (x.lo) { x.lo &= x.lo - 1; ++n; }
    while (x.hi) { x.hi &= x.hi - 1; ++n; }
    return n;
#endif
}

/* Divide by a nonzero 32-bit word. Each partial dividend fits in 64 bits. */
U128_INLINE uint128_t u128_detail_div32(uint128_t x, uint32_t d, uint32_t *rem) {
    const uint64_t mid = ((x.hi % d) << 32) | (x.lo >> 32);
    const uint64_t low = ((mid % d) << 32) | (uint32_t)x.lo;
    *rem = (uint32_t)(low % d);
    return u128_make(x.hi / d, ((mid / d) << 32) | (low / d));
}

/* q and r are optional, distinct outputs. Zero divisor returns 0, no writes. */
U128_INLINE int u128_divmod(uint128_t a, uint128_t b, uint128_t *q, uint128_t *r) {
    uint128_t quotient = U128_ZERO;
    if (u128_is_zero(b)) return 0;
    if (!a.hi && !b.hi) {
        quotient.lo = a.lo / b.lo;
        a.lo %= b.lo;
    } else if (!b.hi && b.lo <= UINT32_MAX) {
        uint32_t rem;
        quotient = u128_detail_div32(a, (uint32_t)b.lo, &rem);
        a = u128_from64(rem);
    } else if (u128_cmp(a, b) >= 0) {
        /* Align the leading bits, then emit one quotient bit per step. */
        unsigned shift = u128_clz(b) - u128_clz(a);
        b = u128_shl(b, shift);
        for (;;) {
            if (u128_cmp(a, b) >= 0) {
                a = u128_sub(a, b);
                quotient = u128_or(quotient, u128_shl(U128_ONE, shift));
            }
            if (!shift) break;
            --shift;
            b = u128_shr(b, 1);
        }
    }
    if (q) *q = quotient;
    if (r) *r = a;
    return 1;
}

U128_INLINE uint128_t u128_div(uint128_t a, uint128_t b) {
    uint128_t q = U128_ZERO;
    u128_divmod(a, b, &q, NULL);
    return q;
}

U128_INLINE uint128_t u128_mod(uint128_t a, uint128_t b) {
    uint128_t r = U128_ZERO;
    u128_divmod(a, b, NULL, &r);
    return r;
}

/* Strict whole-string parse, base 2..36. Base 0 defaults to decimal.
 * Optional '+' and matching 0x, 0o, 0b prefixes. No whitespace or minus.
 * Invalid input or overflow returns 0 and leaves *out unchanged. */
U128_INLINE int u128_parse(const char *s, unsigned base, uint128_t *out) {
    uint128_t x = U128_ZERO;
    if (!s || !out || base == 1 || base > 36) return 0;
    if (*s == '+') ++s;
    if (*s == '0') {
        unsigned prefix = 0;
        if (s[1] == 'x' || s[1] == 'X') prefix = 16;
        if (s[1] == 'o' || s[1] == 'O') prefix = 8;
        if (s[1] == 'b' || s[1] == 'B') prefix = 2;
        if (prefix && (!base || base == prefix)) { base = prefix; s += 2; }
    }
    if (!base) base = 10;
    if (!*s) return 0;
    for (; *s; ++s) {
        unsigned d;
        if (*s >= '0' && *s <= '9') d = (unsigned)(*s - '0');
        else if (*s >= 'a' && *s <= 'z') d = (unsigned)(*s - 'a') + 10;
        else if (*s >= 'A' && *s <= 'Z') d = (unsigned)(*s - 'A') + 10;
        else return 0;
        if (d >= base || u128_mul_overflow(x, u128_from64(base), &x) ||
            u128_add_overflow(x, u128_from64(d), &x)) return 0;
    }
    *out = x;
    return 1;
}

/* Lowercase, no prefix. Returns length excluding NUL, or 0 on error.
 * A short buffer is left untouched. */
U128_INLINE size_t u128_format(uint128_t x, unsigned base, char *buf, size_t cap) {
    char tmp[128];
    size_t n = 0, i;
    if (!buf || base < 2 || base > 36) return 0;
    do {
        uint32_t d;
        x = u128_detail_div32(x, base, &d);
        tmp[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[d];
    } while (!u128_is_zero(x));
    if (cap <= n) return 0;
    for (i = 0; i < n; ++i) buf[i] = tmp[n - 1 - i];
    buf[n] = '\0';
    return n;
}

/* Exactly 16 bytes. No alignment or host byte order assumptions. */
U128_INLINE uint128_t u128_load_be(const uint8_t src[16]) {
    uint128_t x = U128_ZERO;
    unsigned i;
    for (i = 0; i < 8; ++i) {
        x.hi = (x.hi << 8) | src[i];
        x.lo = (x.lo << 8) | src[i + 8];
    }
    return x;
}

U128_INLINE uint128_t u128_load_le(const uint8_t src[16]) {
    uint128_t x = U128_ZERO;
    unsigned i;
    for (i = 0; i < 8; ++i) {
        x.lo |= (uint64_t)src[i] << (8 * i);
        x.hi |= (uint64_t)src[i + 8] << (8 * i);
    }
    return x;
}

U128_INLINE void u128_store_be(uint8_t dst[16], uint128_t x) {
    unsigned i;
    for (i = 0; i < 8; ++i) {
        dst[7 - i] = (uint8_t)(x.hi >> (8 * i));
        dst[15 - i] = (uint8_t)(x.lo >> (8 * i));
    }
}

U128_INLINE void u128_store_le(uint8_t dst[16], uint128_t x) {
    unsigned i;
    for (i = 0; i < 8; ++i) {
        dst[i] = (uint8_t)(x.lo >> (8 * i));
        dst[i + 8] = (uint8_t)(x.hi >> (8 * i));
    }
}

#ifdef __cplusplus
/* The C++ wrapper has no extra data. Public inheritance allows passing
 * values and output pointers directly to the C API. Scalar inputs use the
 * same uint64_t conversion and zero extension as the mixed operators. */
class uint128 : public uint128_t {
public:
    constexpr uint128() noexcept : uint128_t{0, 0} {}
    constexpr uint128(uint64_t value) noexcept : uint128_t{0, value} {}
    constexpr uint128(uint64_t high, uint64_t low) noexcept : uint128_t{high, low} {}
    constexpr uint128(uint128_t value) noexcept : uint128_t(value) {}

    /* Deduce the pointer so that uint128(0) and uint128(0, 1) are numeric.
     * Invalid or overflowing text yields zero. Use try_parse to check errors. */
    template<class Char>
    explicit uint128(const Char *text, unsigned base = 0) noexcept : uint128() {
        try_parse(text, base);
    }

    /* Parse into this object, preserving its value on failure. */
    bool try_parse(const char *text, unsigned base = 0) noexcept {
        return u128_parse(text, base, this) != 0;
    }
};
static_assert(sizeof(uint128) == sizeof(uint128_t), "unexpected uint128 padding");

inline std::ostream& operator<<(std::ostream& stream, uint128 value) {
    char text[U128_STR_SIZE];
    u128_format(value, 10, text, sizeof text);
    return stream << text;
}

/* Keep the wrapper type in expressions, including auto and compound assignments. */
#define U128_BINARY_FOR(T, op, fn, spec)                                     \
    inline spec T operator op(T a, T b) {                                    \
        return fn(a, b);                                                     \
    }                                                                        \
    inline spec T operator op(T a, uint64_t b) {                             \
        return fn(a, u128_from64(b));                                        \
    }                                                                        \
    inline spec T operator op(uint64_t a, T b) {                             \
        return fn(u128_from64(a), b);                                        \
    }                                                                        \
    inline T& operator op##=(T& a, uint128_t b) {                            \
        return a = fn(a, b);                                                 \
    }                                                                        \
    inline T& operator op##=(T& a, uint64_t b) {                             \
        return a = fn(a, u128_from64(b));                                    \
    }
#define U128_BINARY(op, fn, spec)                                            \
    U128_BINARY_FOR(uint128_t, op, fn, spec)                                 \
    U128_BINARY_FOR(uint128, op, fn, spec)                                   \
    inline spec uint128 operator op(uint128 a, uint128_t b) { return fn(a, b); } \
    inline spec uint128 operator op(uint128_t a, uint128 b) { return fn(a, b); }
U128_BINARY(+, u128_add, constexpr)
U128_BINARY(-, u128_sub, constexpr)
U128_BINARY(*, u128_mul, )
U128_BINARY(/, u128_div, )
U128_BINARY(%, u128_mod, )
U128_BINARY(&, u128_and, constexpr)
U128_BINARY(|, u128_or, constexpr)
U128_BINARY(^, u128_xor, constexpr)
#undef U128_BINARY
#undef U128_BINARY_FOR

#define U128_COMPARE(op)                                                     \
    inline constexpr bool operator op(uint128_t a, uint128_t b) {            \
        return u128_cmp(a, b) op 0;                                          \
    }                                                                        \
    inline constexpr bool operator op(uint128_t a, uint64_t b) {             \
        return u128_cmp(a, u128_from64(b)) op 0;                             \
    }                                                                        \
    inline constexpr bool operator op(uint64_t a, uint128_t b) {             \
        return u128_cmp(u128_from64(a), b) op 0;                             \
    }
U128_COMPARE(==)
U128_COMPARE(!=)
U128_COMPARE(<)
U128_COMPARE(<=)
U128_COMPARE(>)
U128_COMPARE(>=)
#undef U128_COMPARE

#define U128_UNARY_AND_SHIFT(T)                                              \
    inline constexpr T operator+(T x) { return x; }                          \
    inline constexpr T operator-(T x) { return u128_neg(x); }                \
    inline constexpr T operator~(T x) { return u128_not(x); }                \
    inline constexpr T operator<<(T x, uint64_t n) { return u128_shl(x, n); } \
    inline constexpr T operator>>(T x, uint64_t n) { return u128_shr(x, n); } \
    inline T& operator<<=(T& x, uint64_t n) { return x = x << n; }           \
    inline T& operator>>=(T& x, uint64_t n) { return x = x >> n; }           \
    inline T& operator++(T& x) { return x += 1; }                            \
    inline T& operator--(T& x) { return x -= 1; }                            \
    inline T operator++(T& x, int) { T old = x; ++x; return old; }           \
    inline T operator--(T& x, int) { T old = x; --x; return old; }
U128_UNARY_AND_SHIFT(uint128_t)
U128_UNARY_AND_SHIFT(uint128)
#undef U128_UNARY_AND_SHIFT

}  /* extern "C++" */

#if __cplusplus >= 201402L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201402L)
extern "C++" {
struct atomic_uint128_t {
    using value_type = uint128;
    static constexpr bool is_always_lock_free = false;

    constexpr atomic_uint128_t() noexcept : atomic_uint128_t(uint128{}) {}
    constexpr atomic_uint128_t(uint128 first) noexcept
        : narrow_(fits_narrow(first) ? first.lo : boundary_),
          wide_(first), phase_(fits_narrow(first) ? narrow_phase : wide_phase) {}

    bool is_lock_free() const noexcept { return is_always_lock_free; }

    uint128 load(std::memory_order order = std::memory_order_seq_cst) const noexcept {
        const auto low = narrow_.load(order);
        if (low != boundary_)
            return uint128{low};
        promote();
        return wide_.load(order);
    }

    void store(uint128 value, std::memory_order order = std::memory_order_seq_cst) noexcept {
        promote();
        wide_.store(value, order);
    }

    uint128 exchange(uint128 value, std::memory_order order = std::memory_order_seq_cst) noexcept {
        promote();
        return wide_.exchange(value, order);
    }

    bool compare_exchange_weak(uint128& expected, uint128 desired,
                               std::memory_order order = std::memory_order_seq_cst) noexcept {
        promote();
        return wide_.compare_exchange_weak(expected, desired, order);
    }

    bool compare_exchange_weak(uint128& expected, uint128 desired,
                               std::memory_order success, std::memory_order failure) noexcept {
        promote();
        return wide_.compare_exchange_weak(expected, desired, success, failure);
    }

    bool compare_exchange_strong(uint128& expected, uint128 desired,
                                 std::memory_order order = std::memory_order_seq_cst) noexcept {
        promote();
        return wide_.compare_exchange_strong(expected, desired, order);
    }

    bool compare_exchange_strong(uint128& expected, uint128 desired,
                                 std::memory_order success, std::memory_order failure) noexcept {
        promote();
        return wide_.compare_exchange_strong(expected, desired, success, failure);
    }

    operator uint128() const noexcept { return load(); }
    uint128 operator=(uint128 value) noexcept {
        store(value);
        return value;
    }

    uint128 fetch_add(uint128 amount, std::memory_order order = std::memory_order_seq_cst) noexcept {
        if (amount == 1) {
            auto low = narrow_.load(std::memory_order_relaxed);
            while (low != boundary_) {
                if (narrow_.compare_exchange_weak(low, low + 1, order, std::memory_order_relaxed))
                    return uint128{low};
            }
        }

        promote();
        auto current = wide_.load(std::memory_order_relaxed);
        while (!wide_.compare_exchange_weak(current, u128_add(current, amount),
                                           order, std::memory_order_relaxed)) {
        }
        return current;
    }

#if defined(__cpp_lib_atomic_wait)
    void wait(uint128 old, std::memory_order order = std::memory_order_seq_cst) const noexcept {
        promote();
        wide_.wait(old, order);
    }

    // Waiters always use wide_. Notifications need no state transition.
    void notify_one() noexcept {
        wide_.notify_one();
    }

    void notify_all() noexcept {
        wide_.notify_all();
    }
#endif

private:
    // Keep the handoff sequentially consistent even for relaxed operations.
    static constexpr uint64_t boundary_ = UINT64_MAX;
    enum Phase : unsigned { narrow_phase, promoting_phase, wide_phase };

    static constexpr bool fits_narrow(uint128 value) noexcept {
        return value.hi == 0 && value.lo != boundary_;
    }

    void promote() const noexcept {
        auto phase = phase_.load();
        if (phase == wide_phase)
            return;
        if (phase == narrow_phase && phase_.compare_exchange_strong(phase, promoting_phase)) {
            // The exchange either observes an increment or prevents it from committing.
            wide_.store(u128_from64(narrow_.exchange(boundary_)));
            phase_.store(wide_phase);
            return;
        }
        while (phase_.load() != wide_phase) {
        }
    }

    mutable std::atomic<uint64_t> narrow_;
    mutable std::atomic<uint128_t> wide_;
    mutable std::atomic<Phase> phase_;
};

namespace std {
template<> struct atomic<::uint128> : ::atomic_uint128_t {
    using ::atomic_uint128_t::atomic_uint128_t;
    using ::atomic_uint128_t::operator=;
};
}
}  // extern "C++"
#endif  // __cplusplus >= 201402L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201402L)

#endif  // __cplusplus
#undef U128_CONSTEXPR
#undef U128_INLINE
#endif  /* UINT128_H */
