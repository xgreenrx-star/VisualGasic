#ifndef VG_MATH_CONTRACTS_H
#define VG_MATH_CONTRACTS_H

#include <cmath>
#include <utility>

namespace VGMathContracts {

inline double round_half_even(double p_value) {
	if (!std::isfinite(p_value) || p_value == 0.0) {
		return p_value;
	}
	double magnitude = std::fabs(p_value);
	double whole = std::floor(magnitude);
	double fraction = magnitude - whole;
	if (fraction > 0.5 || (fraction == 0.5 && std::fmod(whole, 2.0) != 0.0)) {
		whole += 1.0;
	}
	return std::copysign(whole, p_value);
}

inline double round(double p_value, int p_decimals = 0) {
	if (!std::isfinite(p_value) || p_value == 0.0) {
		return p_value;
	}
	// No finite double changes at decimal places beyond these limits.
	if (p_decimals > 323) {
		return p_value;
	}
	if (p_decimals < -308) {
		return std::copysign(0.0, p_value);
	}
	if (p_decimals >= 0) {
		int first_digits = p_decimals > 308 ? 308 : p_decimals;
		double first_scale = std::pow(10.0, first_digits);
		double second_scale = std::pow(10.0, p_decimals - first_digits);
		double scaled = (p_value * first_scale) * second_scale;
		if (!std::isfinite(scaled) || std::fabs(scaled) >= 4503599627370496.0) {
			return p_value;
		}
		return (round_half_even(scaled) / second_scale) / first_scale;
	}
	double scale = std::pow(10.0, -p_decimals);
	double scaled = p_value / scale;
	if (std::fabs(scaled) >= 4503599627370496.0) {
		return p_value;
	}
	return round_half_even(scaled) * scale;
}

template <typename NextRandom>
inline double rnd(NextRandom &&p_next_random) {
	const double draw = std::forward<NextRandom>(p_next_random)();
	return draw < 1.0 ? draw : std::nextafter(1.0, 0.0);
}

template <typename NextRandom>
inline double rnd(double p_upper_bound, NextRandom &&p_next_random) {
	if (p_upper_bound <= 0.0) {
		return 0.0;
	}
	const double scaled = rnd(std::forward<NextRandom>(p_next_random)) * p_upper_bound;
	return scaled < p_upper_bound ? scaled : std::nextafter(p_upper_bound, 0.0);
}

} // namespace VGMathContracts

#endif
