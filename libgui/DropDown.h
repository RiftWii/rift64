// SPDX-License-Identifier: GPL-2.0-or-later
// A centered grid of choices. Both the pointer and the D-pad use the
// visible cells. The title remains visible even on a ten-row page.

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
	// Returns the chosen index, or -1 on Back.
	int choose(const char* const* names, int count, int selected, const char* title,
	           float singleWidth = 288);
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
	void layout(int count, float singleWidth);
	const char* heading;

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
