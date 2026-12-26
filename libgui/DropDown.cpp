// SPDX-License-Identifier: GPL-2.0-or-later
// Rift64: a drop-down panel of choices. See DropDown.h.

#include "DropDown.h"
#include "Button.h"
#include "CursorManager.h"
#include "FocusManager.h"
#include "GraphicsGX.h"
#include "MenuSkin.h"

namespace menu {

namespace {

// Item size and spacing in menu pixels (the 640x480 view).
const float ITEM_WIDTH = 100.0f;
const float ITEM_HEIGHT = 24.0f;
const float ITEM_GAP = 4.0f;
const float PADDING = 8.0f;
// Keep the panel inside a TV's overscan margin.
const float SAFE_LEFT = 32.0f, SAFE_RIGHT = 608.0f;
const float SAFE_TOP = 24.0f, SAFE_BOTTOM = 456.0f;

void Func_DropDownPick()
{
	DropDown::getInstance().pickFocused();
}

void Func_DropDownClose()
{
	DropDown::getInstance().close();
}

} // namespace

DropDown::DropDown()
		: itemCount(0),
		  chosen(-1),
		  active(false),
		  panelX(0), panelY(0), panelWidth(0), panelHeight(0),
		  previousCursorFrame(0),
		  previousFocusFrame(0)
{
	for (int i = 0; i < MAX_CHOICES; i++)
	{
		labels[i] = 0;
		items[i] = new Button(BTN_A_NRM, &labels[i], 0, 0, ITEM_WIDTH, ITEM_HEIGHT);
		items[i]->setFontSize(0.7f);
		items[i]->setClicked(Func_DropDownPick);
		items[i]->setReturn(Func_DropDownClose);
		items[i]->setVisible(false);
		items[i]->setActive(false);
		add(items[i]);
	}
	setBackFunc(Func_DropDownClose);
	setEnabled(true);
	showFrame();
}

DropDown::~DropDown()
{
	for (int i = 0; i < MAX_CHOICES; i++)
	{
		Cursor::getInstance().removeComponent(this, items[i]);
		delete items[i];
	}
}

void DropDown::layout(int count, float anchorX, float anchorY, float anchorWidth, float anchorHeight)
{
	const float itemWidth = count <= COLUMN_ROWS && anchorWidth > 250 ? anchorWidth : ITEM_WIDTH;
	const int rows = count < COLUMN_ROWS ? count : COLUMN_ROWS;
	const int columns = (count + COLUMN_ROWS - 1) / COLUMN_ROWS;
	panelWidth = columns * itemWidth + (columns - 1) * ITEM_GAP + 2 * PADDING;
	panelHeight = rows * ITEM_HEIGHT + (rows - 1) * ITEM_GAP + 2 * PADDING;

	// Line the panel up with the button, moved inward if it would leave
	// the safe area; open upward when there is no room below.
	panelX = anchorX;
	if (panelX + panelWidth > SAFE_RIGHT) panelX = SAFE_RIGHT - panelWidth;
	if (panelX < SAFE_LEFT) panelX = SAFE_LEFT;
	panelY = anchorY + anchorHeight + ITEM_GAP;
	if (panelY + panelHeight > SAFE_BOTTOM || itemWidth > ITEM_WIDTH)
		panelY = anchorY - ITEM_GAP - panelHeight;
	if (panelY < SAFE_TOP) panelY = SAFE_TOP;

	Cursor& cursor = Cursor::getInstance();
	for (int i = 0; i < MAX_CHOICES; i++)
	{
		cursor.removeComponent(this, items[i]);
		const bool used = i < count;
		items[i]->setVisible(used);
		items[i]->setActive(used);
		for (int direction = Focus::DIRECTION_LEFT; direction <= Focus::DIRECTION_UP; direction++)
			items[i]->setNextFocus(direction, NULL);
		if (!used)
			continue;

		const int column = i / COLUMN_ROWS;
		const int row = i % COLUMN_ROWS;
		const float x = panelX + PADDING + column * (itemWidth + ITEM_GAP);
		const float y = panelY + PADDING + row * (ITEM_HEIGHT + ITEM_GAP);
		items[i]->setWidth(itemWidth);
		items[i]->setPosition(x, y);
		cursor.addComponent(this, items[i], x, x + itemWidth, y, y + ITEM_HEIGHT);

		// Move through the grid with the D-pad; stop at its edges.
		if (row > 0)
			items[i]->setNextFocus(Focus::DIRECTION_UP, items[i - 1]);
		if (row < COLUMN_ROWS - 1 && i + 1 < count)
			items[i]->setNextFocus(Focus::DIRECTION_DOWN, items[i + 1]);
		if (column > 0)
			items[i]->setNextFocus(Focus::DIRECTION_LEFT, items[i - COLUMN_ROWS]);
		if (column < columns - 1)
		{
			// The last column can be shorter: land on its last item.
			const int right = i + COLUMN_ROWS < count ? i + COLUMN_ROWS : count - 1;
			items[i]->setNextFocus(Focus::DIRECTION_RIGHT, items[right]);
		}
	}
}

int DropDown::choose(const char* const* names, int count, int selected,
                     float anchorX, float anchorY, float anchorWidth, float anchorHeight)
{
	if (count <= 0)
		return -1;
	if (count > MAX_CHOICES)
		count = MAX_CHOICES;
	if (selected < 0 || selected >= count)
		selected = 0;

	itemCount = count;
	for (int i = 0; i < count; i++)
	{
		labels[i] = const_cast<char*>(names[i]);
		items[i]->setSelected(i == selected);
	}
	layout(count, anchorX, anchorY, anchorWidth, anchorHeight);

	chosen = -1;
	active = true;
	setDefaultFocus(items[selected]);
	previousCursorFrame = Cursor::getInstance().getCurrentFrame();
	Cursor::getInstance().setCurrentFrame(this);
	previousFocusFrame = Focus::getInstance().getCurrentFrame();
	Focus::getInstance().setCurrentFrame(this);

	while (active)
		Gui::getInstance().draw();
	return chosen;
}

void DropDown::pickFocused()
{
	for (int i = 0; i < itemCount; i++)
	{
		if (items[i]->getFocus())
		{
			chosen = i;
			break;
		}
	}
	close();
}

void DropDown::close()
{
	if (!active)
		return;
	active = false;
	if (previousCursorFrame) Cursor::getInstance().setCurrentFrame(previousCursorFrame);
	previousCursorFrame = NULL;
	Focus::getInstance().clearPrimaryFocus();
	if (previousFocusFrame) Focus::getInstance().setCurrentFrame(previousFocusFrame);
	previousFocusFrame = NULL;
}

bool DropDown::getActive()
{
	return active;
}

void DropDown::drawDropDown(Graphics& gfx)
{
	gfx.enableBlending(true);
	gfx.setTEV(GX_PASSCLR);
	gfx.setDepth(-10.0f);
	gfx.newModelView();
	gfx.loadModelView();
	gfx.loadOrthographic();
	skin::panel(gfx, panelX, panelY, panelWidth, panelHeight);
	drawChildren(gfx);
}

} //namespace menu
