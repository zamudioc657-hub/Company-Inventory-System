#pragma once

#include <cstdint>
#include <optional>
#include <string>

// Money as an integer number of cents. Avoids floating-point rounding and
// equality problems; matches the DECIMAL(12,2) database columns.
class Money
{
public:
    constexpr Money() = default;

    static constexpr Money fromCents(std::int64_t cents)
    {
        Money m;
        m.m_cents = cents;
        return m;
    }

    // Parses "12", "12.5" or "12.50" (optional leading '-'), at most two
    // decimal places. Returns nullopt for anything else (including values
    // such as "1e3", "1.234", " 5" or "").
    static std::optional<Money> parse(const std::string& text)
    {
        size_t i = 0;
        bool negative = false;
        if (i < text.size() && text[i] == '-') { negative = true; ++i; }

        size_t intStart = i;
        std::int64_t whole = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9')
        {
            if (whole > (INT64_MAX / 100 - 9) / 10)
                return std::nullopt; // would overflow
            whole = whole * 10 + (text[i] - '0');
            ++i;
        }
        if (i == intStart)
            return std::nullopt;

        std::int64_t frac = 0;
        if (i < text.size() && text[i] == '.')
        {
            ++i;
            size_t fracStart = i;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9')
            {
                frac = frac * 10 + (text[i] - '0');
                ++i;
                if (i - fracStart > 2)
                    return std::nullopt;
            }
            size_t digits = i - fracStart;
            if (digits == 0)
                return std::nullopt;
            if (digits == 1)
                frac *= 10;
        }
        if (i != text.size())
            return std::nullopt;

        std::int64_t cents = whole * 100 + frac;
        return fromCents(negative ? -cents : cents);
    }

    constexpr std::int64_t cents() const { return m_cents; }

    // "1234.50"
    std::string toString() const
    {
        std::int64_t abs = m_cents < 0 ? -m_cents : m_cents;
        std::string frac = std::to_string(abs % 100);
        if (frac.size() < 2)
            frac.insert(0, "0");
        return std::string(m_cents < 0 ? "-" : "") +
               std::to_string(abs / 100) + "." + frac;
    }

    constexpr Money operator+(Money o) const { return fromCents(m_cents + o.m_cents); }
    constexpr Money operator-(Money o) const { return fromCents(m_cents - o.m_cents); }
    constexpr Money operator*(std::int64_t n) const { return fromCents(m_cents * n); }
    constexpr bool operator==(const Money&) const = default;
    constexpr auto operator<=>(const Money&) const = default;

private:
    std::int64_t m_cents = 0;
};
