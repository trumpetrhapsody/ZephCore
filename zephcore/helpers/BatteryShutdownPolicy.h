/*
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

class BatteryShutdownPolicy {
public:
	static constexpr uint32_t SAMPLE_MS = 30000;
	static constexpr uint8_t CONFIRM_COUNT = 3;
	static constexpr uint16_t NO_CELL_MV = 2000;
	static constexpr uint32_t SLEEP_SAMPLE_MS = 60000;
	static constexpr uint16_t MIN_CUTOFF_MV = 2900;
	static constexpr uint16_t MAX_CUTOFF_MV = 4200;
	static constexpr uint16_t MAX_CELL_MV = 4300;

	static bool validSettings(long cutoff, long hysteresis)
	{
		return (cutoff == 0 || (cutoff >= MIN_CUTOFF_MV && cutoff <= MAX_CUTOFF_MV)) &&
		       hysteresis > 0 && hysteresis <= MAX_CELL_MV - cutoff;
	}

	bool shouldShutDown(uint16_t mv, uint16_t cutoff, bool externalPower)
	{
		if (cutoff != _cutoff) {
			_cutoff = cutoff;
			_samples = 0;
		}
		if (externalPower || mv < NO_CELL_MV || mv >= cutoff) {
			_samples = 0;
			return false;
		}
		return ++_samples >= CONFIRM_COUNT;
	}

	static bool bootNeedsSleep(uint16_t mv, uint16_t cutoff, uint16_t hysteresis,
				   bool recoveryBoot, bool externalPower)
	{
		if (!cutoff || externalPower) {
			return false;
		}
		return recoveryBoot ? !canRecover(mv, cutoff + hysteresis) :
			(mv >= NO_CELL_MV && mv < cutoff);
	}

	bool recovered(uint16_t mv, uint16_t target)
	{
		if (!canRecover(mv, target)) {
			_samples = 0;
			return false;
		}
		return ++_samples >= CONFIRM_COUNT;
	}

private:
	static bool canRecover(uint16_t mv, uint16_t target)
	{
		return mv >= target && mv <= MAX_CELL_MV;
	}

	uint16_t _cutoff = 0;
	uint8_t _samples = 0;
};
