#include "number.h"

#include <QHash>
#include <QLocale>
#include <QRegularExpression>

#include <cmath>
#include <cstdlib>

namespace
{
constexpr mpfr_prec_t Bits = 256;
constexpr int Kept = 60;        // significant digits an inexact value keeps
constexpr int Trusted = 45;     // ... and how many of them the rounding can't have touched
constexpr int Round = 34;       // a value that needs no more than these within the trusted ones was meant to be round
constexpr int MaxExponent = 308;    // beyond 10^309 is an overflow, like in the number type every other calculator uses
constexpr int MinExponent = -9999;  // below it is 0
constexpr size_t MaxBits = 8192;    // fractions that grew longer than this go on as inexact values

struct Real {
    mpfr_t v;
    Real() { mpfr_init2(v, Bits); }
    ~Real() { mpfr_clear(v); }
    Real(const Real &) = delete;
    Real &operator=(const Real &) = delete;
};

mpz_class pow10(unsigned long e)
{
    mpz_class r;
    mpz_ui_pow_ui(r.get_mpz_t(), 10, e);
    return r;
}

mpq_class times10(const mpq_class &v, long e)
{
    mpq_class r = v;
    if (e >= 0)
        r *= pow10(static_cast<unsigned long>(e));
    else
        r /= pow10(static_cast<unsigned long>(-e));
    return r;
}

// round(v) to the nearest whole number, halves away from zero
mpz_class nearest(const mpq_class &v)
{
    const mpz_class n = abs(v.get_num()) * 2 + v.get_den(), d = v.get_den() * 2;
    mpz_class r = n / d;
    return sgn(v) < 0 ? mpz_class(-r) : r;
}

int exponentOf(const mpq_class &v)   // floor(log10(|v|)), v != 0
{
    long bits = long(mpz_sizeinbase(v.get_num().get_mpz_t(), 2)) - long(mpz_sizeinbase(v.get_den().get_mpz_t(), 2));
    int e = int(std::floor(double(bits) * 0.30102999566398120));
    const mpq_class a = abs(v);
    while (times10(1, e) > a)
        --e;
    while (times10(1, e + 1) <= a)
        ++e;
    return e;
}

mpq_class significant(const mpq_class &v, int digits)
{
    if (v == 0)
        return v;
    const int shift = digits - 1 - exponentOf(v);
    return times10(mpq_class(nearest(times10(v, shift))), -shift);
}

mpq_class toRational(const mpfr_t v)
{
    mpz_class m;
    const mpfr_exp_t e = mpfr_get_z_2exp(m.get_mpz_t(), v);
    mpq_class r(m);
    if (e >= 0)
        mpq_mul_2exp(r.get_mpq_t(), r.get_mpq_t(), static_cast<mp_bitcnt_t>(e));
    else
        mpq_div_2exp(r.get_mpq_t(), r.get_mpq_t(), static_cast<mp_bitcnt_t>(-e));
    return r;
}
} // namespace

Num Num::error()
{
    Num n;
    n.m_ok = false;
    return n;
}

Num Num::make(mpq_class v, bool exact)
{
    if (!exact)
        return settle(v);
    Num n;
    if (v != 0) {
        if (mpz_sizeinbase(v.get_num().get_mpz_t(), 2) + mpz_sizeinbase(v.get_den().get_mpz_t(), 2) > MaxBits)
            return settle(v);
        const int e = exponentOf(v);
        if (e > MaxExponent)
            return error();
    }
    n.q = std::move(v);
    return n;
}

Num Num::settle(const mpq_class &v)
{
    Num n;
    n.m_exact = false;
    if (v == 0) {
        n.m_exact = true;
        return n;
    }
    const int e = exponentOf(v);
    if (e > MaxExponent)
        return error();
    if (e < MinExponent)
        return Num();
    // round to the trusted digits: when only a few are left, those are the value
    const mpq_class trusted = significant(v, Trusted);
    if (significant(trusted, Round) == trusted) {
        n.q = trusted;
        n.m_exact = true;
        return n;
    }
    n.q = significant(v, Kept);
    return n;
}

Num Num::parse(const QString &plain)
{
    static const QRegularExpression re(QStringLiteral("^([+-]?)(\\d*)(?:\\.(\\d*))?(?:[eE]([+-]?\\d{1,5}))?$"));
    const auto m = re.match(plain);
    if (!m.hasMatch() || m.captured(2).size() + m.captured(3).size() == 0 || plain.size() > 2000)
        return error();
    const QString digits = m.captured(2) + m.captured(3);
    for (const QChar c : digits)
        if (c.unicode() < '0' || c.unicode() > '9')   // \d knows other scripts' digits, GMP doesn't
            return error();
    mpz_class z;
    if (z.set_str(digits.toStdString(), 10) != 0)
        return error();
    if (z == 0)
        return Num();
    const long e = m.captured(4).toLong() - m.captured(3).size();
    if (e > MaxExponent || e < 2 * MinExponent)
        return e > 0 ? error() : Num();
    mpq_class v = times10(mpq_class(z), e);
    return make(m.captured(1) == u"-" ? mpq_class(-v) : v, true);
}

Num Num::fromDouble(double v)
{
    return std::isfinite(v) ? parse(QString::number(v, 'g', QLocale::FloatingPointShortest)) : error();
}

QString Num::fixed(int decimals) const
{
    decimals = std::max(0, decimals);
    QString s = QString::fromStdString(mpz_class(abs(nearest(times10(q, decimals)))).get_str());
    if (decimals == 0)
        return s;
    if (s.size() <= decimals)
        s.prepend(QString(decimals + 1 - s.size(), u'0'));
    return s.insert(s.size() - decimals, u'.');
}

int Num::exponent10() const
{
    return q == 0 ? 0 : exponentOf(q);
}

Num Num::scaled10(int e) const
{
    if (!m_ok)
        return error();
    Num n = make(times10(q, e), true);
    n.m_exact = n.m_exact && m_exact;
    return n;
}

Num Num::operator-() const
{
    Num n = *this;
    n.q = -n.q;
    return n;
}

Num operator+(const Num &a, const Num &b)
{
    if (!a.m_ok || !b.m_ok)
        return Num::error();
    const mpq_class r = a.q + b.q;
    const bool exact = a.m_exact && b.m_exact;
    // what is left of two equal inexact values is their rounding
    if (!exact && r != 0 && a.q != 0 && exponentOf(r) < exponentOf(a.q) - Trusted)
        return Num();
    return Num::make(r, exact);
}

Num operator-(const Num &a, const Num &b)
{
    return a + (-b);
}

Num operator*(const Num &a, const Num &b)
{
    if (!a.m_ok || !b.m_ok)
        return Num::error();
    return Num::make(a.q * b.q, a.m_exact && b.m_exact);
}

Num operator/(const Num &a, const Num &b)
{
    if (!a.m_ok || !b.m_ok || b.q == 0)
        return Num::error();
    return Num::make(a.q / b.q, a.m_exact && b.m_exact);
}

Num Num::viaFloat(const std::function<int(mpfr_t, const mpfr_t)> &f, const Num &x)
{
    if (!x.m_ok)
        return error();
    Real in, out;
    mpfr_set_q(in.v, x.q.get_mpq_t(), MPFR_RNDN);
    f(out.v, in.v);
    if (!mpfr_number_p(out.v))
        return error();
    if (mpfr_zero_p(out.v))
        return Num();
    if (mpfr_get_exp(out.v) > 4 * MaxExponent)
        return error();
    if (mpfr_get_exp(out.v) < 4 * MinExponent)
        return Num();
    return settle(toRational(out.v));
}

Num Num::pow(const Num &x, const Num &y)
{
    if (!x.m_ok || !y.m_ok)
        return error();
    if (y.q == 0)
        return Num(1);
    if (x.q == 0)
        return y.sign() < 0 ? error() : Num();
    if (x.q == 1)
        return x;
    if (y.isInteger()) {
        const mpz_class n = abs(y.q.get_num());
        const size_t bits = std::max(mpz_sizeinbase(x.q.get_num().get_mpz_t(), 2), mpz_sizeinbase(x.q.get_den().get_mpz_t(), 2));
        if (n.fits_ulong_p() && n.get_ui() <= MaxBits && n.get_ui() * bits <= MaxBits) {
            mpq_class r;
            mpz_pow_ui(r.get_num().get_mpz_t(), x.q.get_num().get_mpz_t(), n.get_ui());
            mpz_pow_ui(r.get_den().get_mpz_t(), x.q.get_den().get_mpz_t(), n.get_ui());
            if (y.sign() < 0)
                r = 1 / r;
            r.canonicalize();
            return make(r, x.m_exact && y.m_exact);
        }
    }
    bool negative = false;
    if (x.sign() < 0) {   // only where a real answer exists: whole powers and odd roots
        if (!y.m_exact || mpz_even_p(y.q.get_den().get_mpz_t()))
            return error();
        negative = mpz_odd_p(y.q.get_num().get_mpz_t());
    }
    // an exact root: 8^(1/3), (4/9)^(3/2)
    if (x.m_exact && y.m_exact && y.q.get_den().fits_ulong_p() && y.q.get_den().get_ui() > 1 && y.q.get_den().get_ui() < 1000) {
        const unsigned long d = y.q.get_den().get_ui();
        mpz_class a, b;
        if (mpz_root(a.get_mpz_t(), mpz_class(abs(x.q.get_num())).get_mpz_t(), d) && mpz_root(b.get_mpz_t(), x.q.get_den().get_mpz_t(), d)) {
            mpq_class base(a, b);
            base.canonicalize();
            if (sgn(x.q) < 0)
                base = -base;
            Num n;
            n.q = base;
            return pow(n, make(mpq_class(y.q.get_num()), true));
        }
    }
    const Num ax = x.sign() < 0 ? -x : x;
    Num r = viaFloat([&y](mpfr_t out, const mpfr_t in) {
        Real e;
        mpfr_set_q(e.v, y.q.get_mpq_t(), MPFR_RNDN);
        return mpfr_pow(out, in, e.v, MPFR_RNDN);
    }, ax);
    return negative ? -r : r;
}

Num Num::root(const Num &x, const Num &y)
{
    return pow(x, Num(1) / y);
}

Num Num::ln(const Num &x)
{
    return x.m_ok && x.sign() > 0 ? viaFloat([](mpfr_t o, const mpfr_t i) { return mpfr_log(o, i, MPFR_RNDN); }, x) : error();
}

Num Num::logBase(const Num &x, const Num &base)
{
    if (!x.m_ok || !base.m_ok || x.sign() <= 0 || base.sign() <= 0 || base.q == 1)
        return error();
    return viaFloat([&base](mpfr_t out, const mpfr_t in) {
        Real b;
        mpfr_set_q(b.v, base.q.get_mpq_t(), MPFR_RNDN);
        mpfr_log(b.v, b.v, MPFR_RNDN);
        mpfr_log(out, in, MPFR_RNDN);
        return mpfr_div(out, out, b.v, MPFR_RNDN);
    }, x);
}

Num Num::factorial(const Num &x)
{
    if (!x.m_ok || x.q > 1000 || (x.isInteger() && x.sign() < 0))
        return error();
    if (x.isInteger()) {
        mpz_class r;
        mpz_fac_ui(r.get_mpz_t(), x.q.get_num().get_ui());
        return make(mpq_class(r), x.m_exact);
    }
    return viaFloat([](mpfr_t out, const mpfr_t in) {
        Real y;
        mpfr_add_ui(y.v, in, 1, MPFR_RNDN);
        return mpfr_gamma(out, y.v, MPFR_RNDN);
    }, x);
}

Num Num::pi()
{
    return viaFloat([](mpfr_t o, const mpfr_t) { return mpfr_const_pi(o, MPFR_RNDN); }, Num());
}

Num Num::e()
{
    return viaFloat([](mpfr_t o, const mpfr_t i) { return mpfr_exp(o, i, MPFR_RNDN); }, Num(1));
}

Num Num::trig(const QString &fn, const Num &x, bool degrees)
{
    if (!x.m_ok)
        return error();
    using F = int (*)(mpfr_ptr, mpfr_srcptr, mpfr_rnd_t);
    static const QHash<QString, F> fns{
        {QStringLiteral("sin"), mpfr_sin},     {QStringLiteral("cos"), mpfr_cos},     {QStringLiteral("tan"), mpfr_tan},
        {QStringLiteral("asin"), mpfr_asin},   {QStringLiteral("acos"), mpfr_acos},   {QStringLiteral("atan"), mpfr_atan},
        {QStringLiteral("sinh"), mpfr_sinh},   {QStringLiteral("cosh"), mpfr_cosh},   {QStringLiteral("tanh"), mpfr_tanh},
        {QStringLiteral("asinh"), mpfr_asinh}, {QStringLiteral("acosh"), mpfr_acosh}, {QStringLiteral("atanh"), mpfr_atanh}};
    const F f = fns.value(fn);
    if (!f)
        return error();
    const bool circular = fn == u"sin" || fn == u"cos" || fn == u"tan", inverse = fn == u"asin" || fn == u"acos" || fn == u"atan";
    if (circular && degrees) {
        // whole turns off first, exactly; then the angles where a rounded pi would leave a crumb or a huge number
        mpq_class turns = x.q / 180;
        mpz_class half;
        mpz_fdiv_q(half.get_mpz_t(), turns.get_num().get_mpz_t(), turns.get_den().get_mpz_t());
        const mpq_class rest = x.q - mpq_class(half) * 180;   // 0 <= rest < 180
        const bool odd = mpz_odd_p(half.get_mpz_t());
        if (rest == 0)
            return fn == u"cos" ? Num(odd ? -1 : 1) : Num();
        if (rest == 90)
            return fn == u"sin" ? Num(odd ? -1 : 1) : fn == u"cos" ? Num() : error();
        Num r;
        r.q = rest;
        const Num v = viaFloat([f](mpfr_t out, const mpfr_t in) {
            Real a;
            mpfr_const_pi(a.v, MPFR_RNDN);
            mpfr_mul(a.v, a.v, in, MPFR_RNDN);
            mpfr_div_ui(a.v, a.v, 180, MPFR_RNDN);
            return f(out, a.v, MPFR_RNDN);
        }, r);
        return odd && fn != u"tan" ? -v : v;
    }
    if (circular && x.q != 0 && exponentOf(x.q) > 30)
        return error();   // more digits before the point than are left to say where on the circle it is
    const Num v = viaFloat([f, inverse, degrees](mpfr_t out, const mpfr_t in) {
        const int r = f(out, in, MPFR_RNDN);
        if (inverse && degrees) {
            Real p;
            mpfr_const_pi(p.v, MPFR_RNDN);
            mpfr_mul_ui(out, out, 180, MPFR_RNDN);
            mpfr_div(out, out, p.v, MPFR_RNDN);
        }
        return r;
    }, x);
    if (circular && v.m_ok && v.q != 0 && !x.m_exact) {   // sin(pi), tan(pi / 2)
        if (exponentOf(v.q) < exponentOf(x.q) - Trusted)
            return Num();
        if (exponentOf(v.q) > Trusted)
            return error();
    }
    return v;
}
