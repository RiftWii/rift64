// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The rows are in screen order. Use the same indices for drawing,
// editing and focus so a layout change cannot leave stale neighbors.
namespace mapping {
enum Cell {
	NextPad, Defaults, Slot, Load, Save,
	DUp, CUp,
	DLeft, CLeft,
	DDown, CDown,
	DRight, CRight,
	L, R,
	Z, Start,
	B, A,
	Stick, Axis,
	MenuCombo,
	Count
};

struct Neighbors {
	int up, down, left, right;
};

constexpr Neighbors neighbors(int cell)
{
	if (cell < DUp)
		return {-1, cell <= Slot ? DUp : CUp,
		        cell == NextPad ? -1 : cell - 1, cell == Save ? -1 : cell + 1};
	if (cell == MenuCombo)
		return {Stick, -1, -1, -1};
	const bool left = (cell - DUp) % 2 == 0;
	return {cell == DUp ? NextPad : cell == CUp ? Save : cell - 2,
	        cell >= Stick ? MenuCombo : cell + 2,
	        left ? -1 : cell - 1, left ? cell + 1 : -1};
}
} // namespace mapping
