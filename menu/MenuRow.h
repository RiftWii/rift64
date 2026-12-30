// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../libgui/Button.h"
#include "../libgui/CursorManager.h"
#include "../libgui/FocusManager.h"
#include "../libgui/Frame.h"

// Keep a button and its hit box together. A row's text can change while
// the frame is visible, including when a controller is unplugged.
struct MenuRow
{
	menu::Button* button = nullptr;
	char value[64] = {};
	char* text = value;

	void init(menu::Frame* frame, int x, int y, int width, int height,
	          ButtonFunc select, ButtonFunc back, float scale)
	{
		button = new menu::Button(BTN_A_NRM, &text, x, y, width, height);
		button->setClicked(select);
		button->setReturn(back);
		button->setFontSize(scale);
		button->setActive(true);
		frame->add(button);
		menu::Cursor::getInstance().addComponent(frame, button, x, x + width, y, y + height);
	}

	void destroy(menu::Frame* frame)
	{
		menu::Cursor::getInstance().removeComponent(frame, button);
		delete button;
	}

	void set(const char* label, const char* caption = nullptr)
	{
		snprintf(value, sizeof(value), "%s", label);
		button->setCaption(caption);
	}

	void show(bool visible)
	{
		button->setVisible(visible);
		button->setActive(visible);
	}

	void link(menu::Button* up, menu::Button* down, menu::Button* left, menu::Button* right)
	{
		button->setNextFocus(menu::Focus::DIRECTION_UP, up);
		button->setNextFocus(menu::Focus::DIRECTION_DOWN, down);
		button->setNextFocus(menu::Focus::DIRECTION_LEFT, left);
		button->setNextFocus(menu::Focus::DIRECTION_RIGHT, right);
	}
};
