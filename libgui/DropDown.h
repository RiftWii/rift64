// SPDX-License-Identifier: GPL-2.0-or-later
// Rift64: a drop-down panel of choices that opens under the button that
// asked for it, so a setting can be picked directly instead of cycled.

#ifndef DROPDOWN_H
#define DROPDOWN_H

#include "Frame.h"
#include "Gui.h"
#include "GuiTypes.h"

namespace menu {

class Button;

class DropDown : public Frame
{
public:
	// Shows `names` in columns under the rectangle (or above it near the
	// bottom of the screen) and waits for a pick. Returns the chosen index,
	// or -1 when the player backs out.
	int choose(const char* const* names, int count, int selected,
	           float anchorX, float anchorY, float anchorWidth, float anchorHeight);
	bool getActive();
	void drawDropDown(Graphics& gfx);

	static DropDown& getInstance()
	{
		static DropDown obj;
		return obj;
	}

	enum { MAX_CHOICES = 40, COLUMN_ROWS = 10 };

	// Button callbacks; they find the chosen item themselves.
	void pickFocused();
	void close();

private:
	DropDown();
	~DropDown();
	void layout(int count, float anchorX, float anchorY, float anchorWidth, float anchorHeight);

	Button* items[MAX_CHOICES];
	char* labels[MAX_CHOICES];
	int itemCount;
	int chosen;
	bool active;
	float panelX, panelY, panelWidth, panelHeight;
	Frame* previousCursorFrame;
	Frame* previousFocusFrame;
};

} //namespace menu

#endif
