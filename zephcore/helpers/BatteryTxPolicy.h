/*
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

class BatteryTxPolicy {
public:
	static constexpr uint32_t SAMPLE_MS = 30000;
	static constexpr uint8_t CONFIRM_COUNT = 3;
	static constexpr uint16_t NO_CELL_MV = 2000;

	static bool validSettings(long entry, long hysteresis, long cap)
	{
		return (entry == 0 || (entry >= NO_CELL_MV && entry <= 5000)) &&
		       hysteresis > 0 && hysteresis <= 5000 - entry &&
		       cap >= -9 && cap <= 30;
	}

	void sample(uint16_t mv, uint16_t entry, uint16_t hysteresis)
	{
		if (!entry) {
			_derated = false;
			_initialized = false;
			_confirmed = 0;
			return;
		}
		if (!_initialized) {
			_initialized = true;
			_derated = mv < entry + hysteresis;
			return;
		}
		if (mv < NO_CELL_MV) {
			_confirmed = 0;
			return;
		}
		const bool crossing = _derated ? mv >= entry + hysteresis : mv <= entry;
		if (!crossing) {
			_confirmed = 0;
		} else if (++_confirmed == CONFIRM_COUNT) {
			_derated = !_derated;
			_confirmed = 0;
		}
	}

	bool derated() const { return _derated; }

	static int8_t limit(int8_t requested, int8_t ceiling)
	{
		return requested < ceiling ? requested : ceiling;
	}

private:
	bool _initialized = false;
	bool _derated = false;
	uint8_t _confirmed = 0;
};
