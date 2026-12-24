// The Calculator's numbers. Decimal input and + - x / and whole powers are exact fractions (GMP), so 0.1 + 0.2 - 0.3 is 0
// and 1 / 3 x 3 is 1. Roots, logarithms and angles have no exact fraction: they are worked out with 256 bits (MPFR),
// kept to 60 digits, and count as the round number they miss only by that rounding (sin 30 degrees = 0.5, ln e = 1).
#pragma once

#include <QString>

#include <gmpxx.h>
#include <mpfr.h>

#include <functional>

class Num
{
public:
    Num() = default;
    Num(long v) : q(v) {}   // NOLINT: whole numbers read naturally in expressions
    static Num error();
    // [-]digits[.digits][e[-]digits]; anything else, and what is out of range, is an error
    static Num parse(const QString &plain);
    static Num fromDouble(double v);

    bool ok() const { return m_ok; }
    bool exact() const { return m_exact; }
    bool isZero() const { return m_ok && q == 0; }
    bool isInteger() const { return m_ok && q.get_den() == 1; }
    int sign() const { return sgn(q); }
    const mpq_class &value() const { return q; }

    // |x| rounded half away from zero to `decimals` places, as digits with that many after the point ("12.50")
    QString fixed(int decimals) const;
    int exponent10() const;   // 3 for 1234, -2 for 0.012; 0 for 0
    Num scaled10(int e) const;   // x * 10^e

    friend Num operator+(const Num &a, const Num &b);
    friend Num operator-(const Num &a, const Num &b);
    friend Num operator*(const Num &a, const Num &b);
    friend Num operator/(const Num &a, const Num &b);
    Num operator-() const;
    bool operator==(const Num &o) const { return m_ok && o.m_ok && q == o.q; }

    static Num pow(const Num &x, const Num &y);
    static Num root(const Num &x, const Num &y);   // the y-th root of x
    static Num logBase(const Num &x, const Num &base);
    static Num ln(const Num &x);
    static Num factorial(const Num &x);            // x!, the gamma function between the whole numbers
    static Num pi();
    static Num e();
    // "sin", "cos", "tan", "asin", "acos", "atan" (degrees or radians), "sinh", "cosh", "tanh", "asinh", "acosh", "atanh"
    static Num trig(const QString &fn, const Num &x, bool degrees);

private:
    static Num make(mpq_class v, bool exact);
    static Num settle(const mpq_class &v);         // an inexact result: 60 digits, or the round number it stands for
    static Num viaFloat(const std::function<int(mpfr_t, const mpfr_t)> &f, const Num &x);
    mpq_class q;
    bool m_exact = true;
    bool m_ok = true;
};
