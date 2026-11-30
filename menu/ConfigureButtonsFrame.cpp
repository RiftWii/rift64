/**
 * Wii64 - ConfigureButtonsFrame.cpp
 * Copyright (C) 2010 sepp256
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: sepp256@gmail.com
 *
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
**/


#include "MenuContext.h"
#include "ConfigureButtonsFrame.h"
#include "../libgui/GuiTypes.h"
#include "N64ControllerPhoto.h"
#include "../libgui/IPLFont.h"
#include "../libgui/Button.h"
#include "../libgui/TextBox.h"
#include "../libgui/FocusManager.h"
#include "../libgui/CursorManager.h"
#include "../libgui/MessageBox.h"
#include "../libgui/DropDown.h"
//#include "../main/timers.h"
#include "../main/wii64config.h"

extern "C" {
#include "../gc_input/controller.h"
}

void Func_NextPad();
void Func_DefaultConfig();
void Func_ToggleConfigSlot();
void Func_LoadConfig();
void Func_SaveConfig();

void Func_ToggleButtonL();
void Func_ToggleButtonR();
void Func_ToggleButtonStart();
void Func_ToggleButtonDup();
void Func_ToggleButtonDleft();
void Func_ToggleButtonDright();
void Func_ToggleButtonDdown();
void Func_ToggleButtonCup();
void Func_ToggleButtonCleft();
void Func_ToggleButtonCright();
void Func_ToggleButtonCdown();
void Func_ToggleButtonZ();
void Func_ToggleButtonB();
void Func_ToggleButtonA();
void Func_ToggleAnalogStick();
void Func_ToggleButtonExit();
void Func_ToggleInverted();

void Func_ReturnFromConfigureButtonsFrame();


#define NUM_FRAME_BUTTONS 22
#define FRAME_BUTTONS configureButtonsFrameButtons
#define FRAME_STRINGS configureButtonsFrameStrings
#define NUM_FRAME_TEXTBOXES 2
#define FRAME_TEXTBOXES configureButtonsFrameTextBoxes
#define TITLE_STRING configureButtonsTitleString

static char FRAME_STRINGS[26][20] =
	{ "Next Pad",
	  "Load Default",
	  "Slot 1",
	  "Load",
	  "Save",
	  "Btn L",
	  "Btn R",
	  "Btn Z",
	  "Btn Dup",
	  "Btn Dleft",
	  "Btn Dright",
	  "Btn Ddown",
	  "Btn Cup",
	  "Btn Cleft",
	  "Btn Cright",
	  "Btn Cdown",
	  "Btn Start",
	  "Btn B",
	  "Btn A",
	  "Analog Stick",
	  "X+Y",
	  "Menu Combo:",
	  "Normal",
	  "Inverted Y",
	  "Inverted X",
	  "Inverted X&Y"};

static char TITLE_STRING[50] = "Gamecube Pad 1 to N64 Pad 1 Mapping";

struct ButtonInfo
{
	menu::Button	*button;
	int				buttonStyle;
	char*			buttonString;
	float			x;
	float			y;
	float			width;
	float			height;
	int				focusUp;
	int				focusDown;
	int				focusLeft;
	int				focusRight;
	ButtonFunc		clickedFunc;
	ButtonFunc		returnFunc;
} FRAME_BUTTONS[NUM_FRAME_BUTTONS] =
{ //	button	buttonStyle buttonString		x		y		width	height	Up	Dwn	Lft	Rt	clickFunc				returnFunc
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[0],	 48.0,	 91.0,	100.0,	 32.0,	21,	 5,	 4,	 1,	Func_NextPad,			Func_ReturnFromConfigureButtonsFrame }, // Next Pad
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[1],	160.0,	 91.0,	120.0,	 32.0,	21,	 5,	 0,	 2,	Func_DefaultConfig,		Func_ReturnFromConfigureButtonsFrame }, // Restore Default Config
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[2],	292.0,	 91.0,	 92.0,	 32.0,	19,	 7,	 1,	 3,	Func_ToggleConfigSlot,	Func_ReturnFromConfigureButtonsFrame }, // Cycle Through Config Slots
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[3],	396.0,	 91.0,	 92.0,	 32.0,	18,	 6,	 2,	 4,	Func_LoadConfig,		Func_ReturnFromConfigureButtonsFrame }, // Load Config
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[4],	500.0,	 91.0,	 92.0,	 32.0,	20,	 6,	 3,	 0,	Func_SaveConfig,		Func_ReturnFromConfigureButtonsFrame }, // Save Config

	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[5],	 48.0,	143.0,	128.0,	 28.0,	 0,	 8,	 6,	 7,	Func_ToggleButtonL,		Func_ReturnFromConfigureButtonsFrame }, // Toggle Button L
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[6],	480.0,	143.0,	112.0,	 28.0,	 3,	12,	 7,	 5,	Func_ToggleButtonR,		Func_ReturnFromConfigureButtonsFrame }, // Toggle Button R
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[7],	224.0,	143.0,	 96.0,	 28.0,	 2,	16,	 5,	 6,	Func_ToggleButtonStart,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Start

	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[8],	 48.0,	189.0,	128.0,	 28.0,	 5,	 9,	12,	12,	Func_ToggleButtonDup,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button D-up
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[9],	 48.0,	235.0,	128.0,	 28.0,	 8,	11,	14,	10,	Func_ToggleButtonDleft,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button D-left
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[10],	 48.0,	327.0,	128.0,	 28.0,	 8,	11,	 9,	13,	Func_ToggleButtonDright,Func_ReturnFromConfigureButtonsFrame }, // Toggle Button D-right
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[11],	 48.0,	281.0,	128.0,	 28.0,	 9,	16,	15,	16,	Func_ToggleButtonDdown,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button D-down

	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[12],	480.0,	189.0,	112.0,	 28.0,	 6,	13,	 8,	 8,	Func_ToggleButtonCup,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button C-up
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[13],	332.0,	143.0,	100.0,	 28.0,	12,	15,	10,	14,	Func_ToggleButtonCleft,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button C-left
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[14],	480.0,	235.0,	112.0,	 28.0,	12,	15,	13,	 9,	Func_ToggleButtonCright,Func_ReturnFromConfigureButtonsFrame }, // Toggle Button C-right
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[15],	480.0,	281.0,	112.0,	 28.0,	13,	17,	17,	11,	Func_ToggleButtonCdown,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button C-down

	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[16],	278.0,	392.0,	 92.0,	 28.0,	11,	19,	11,	17,	Func_ToggleButtonZ,		Func_ReturnFromConfigureButtonsFrame }, // Toggle Z
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[17],	382.0,	392.0,	 86.0,	 28.0,	15,	18,	16,	15,	Func_ToggleButtonB,		Func_ReturnFromConfigureButtonsFrame }, // Toggle Button B
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[18],	480.0,	327.0,	112.0,	 28.0,	17,	 3,	19,	20,	Func_ToggleButtonA,		Func_ReturnFromConfigureButtonsFrame }, // Toggle Button A
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[19],	160.0,	392.0,	106.0,	 28.0,	16,	 2,	21,	18,	Func_ToggleAnalogStick,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Analog Stick
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[20],	480.0,	392.0,	112.0,	 28.0,	17,	 4,	18,	21,	Func_ToggleButtonExit,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Button Exit
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[22],	 48.0,	392.0,	100.0,	 28.0,	16,	 0,	20,	19,	Func_ToggleInverted,	Func_ReturnFromConfigureButtonsFrame }, // Toggle Inverted
};

struct TextBoxInfo
{
	menu::TextBox	*textBox;
	char*			textBoxString;
	float			x;
	float			y;
	float			scale;
	bool			centered;
} FRAME_TEXTBOXES[NUM_FRAME_TEXTBOXES] =
{ //	textBox	textBoxString		x		y		scale	centered
	{	NULL,	TITLE_STRING,		320.0,	 79.0,	 0.73,	true }, // ______ Pad X to N64 Pad Y Mapping
	{	NULL,	FRAME_STRINGS[21],	536.0,	381.0,	 0.65,	true }, // Menu Combo
};

ConfigureButtonsFrame::ConfigureButtonsFrame()
{
	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
		FRAME_BUTTONS[i].button = new menu::Button(FRAME_BUTTONS[i].buttonStyle, &FRAME_BUTTONS[i].buttonString, 
										FRAME_BUTTONS[i].x, FRAME_BUTTONS[i].y, 
										FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].height);

	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		if (FRAME_BUTTONS[i].focusUp != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_UP, FRAME_BUTTONS[FRAME_BUTTONS[i].focusUp].button);
		if (FRAME_BUTTONS[i].focusDown != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_DOWN, FRAME_BUTTONS[FRAME_BUTTONS[i].focusDown].button);
		if (FRAME_BUTTONS[i].focusLeft != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_LEFT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusLeft].button);
		if (FRAME_BUTTONS[i].focusRight != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_RIGHT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusRight].button);
		FRAME_BUTTONS[i].button->setActive(true);
		if (FRAME_BUTTONS[i].clickedFunc) FRAME_BUTTONS[i].button->setClicked(FRAME_BUTTONS[i].clickedFunc);
		if (FRAME_BUTTONS[i].returnFunc) FRAME_BUTTONS[i].button->setReturn(FRAME_BUTTONS[i].returnFunc);
		add(FRAME_BUTTONS[i].button);
		menu::Cursor::getInstance().addComponent(this, FRAME_BUTTONS[i].button, FRAME_BUTTONS[i].x, 
												FRAME_BUTTONS[i].x+FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].y, 
												FRAME_BUTTONS[i].y+FRAME_BUTTONS[i].height);
	}
	for (int i = 0; i < 5; i++)
		FRAME_BUTTONS[i].button->setFontSize(0.8);
	for (int i = 5; i < NUM_FRAME_BUTTONS; i++)
		FRAME_BUTTONS[i].button->setFontSize(0.7);

	for (int i = 0; i < NUM_FRAME_TEXTBOXES; i++)
	{
		FRAME_TEXTBOXES[i].textBox = new menu::TextBox(&FRAME_TEXTBOXES[i].textBoxString, 
										FRAME_TEXTBOXES[i].x, FRAME_TEXTBOXES[i].y, 
										FRAME_TEXTBOXES[i].scale, FRAME_TEXTBOXES[i].centered);
		add(FRAME_TEXTBOXES[i].textBox);
	}

	setDefaultFocus(FRAME_BUTTONS[0].button);
	setBackFunc(Func_ReturnFromConfigureButtonsFrame);
	setEnabled(true);
	activateSubmenu(SUBMENU_N64_PADNONE);
}

ConfigureButtonsFrame::~ConfigureButtonsFrame()
{
	for (int i = 0; i < NUM_FRAME_TEXTBOXES; i++)
		delete FRAME_TEXTBOXES[i].textBox;
	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		menu::Cursor::getInstance().removeComponent(this, FRAME_BUTTONS[i].button);
		delete FRAME_BUTTONS[i].button;
	}

}

static char controllerTypeStrings[10][16] =
	{ "GameCube",
	  "Extenmote GC",
	  "Extenmote N64",
	  "Extenmote SNES",
	  "Extenmote NES",
	  "WiiU Pro",
	  "Classic",
	  "Wiimote+Nunchuk",
	  "Wiimote",
	  "NULL"};

enum ActivePadType
{
	ACTIVEPADTYPE_GAMECUBE=0,
	ACTIVEPADTYPE_EXTENMOTEGC,
	ACTIVEPADTYPE_EXTENMOTEN64,
	ACTIVEPADTYPE_EXTENMOTESNES,
	ACTIVEPADTYPE_EXTENMOTENES,
	ACTIVEPADTYPE_WIIUPRO,
	ACTIVEPADTYPE_CLASSIC,
	ACTIVEPADTYPE_WIIMOTENUNCHUCK,
	ACTIVEPADTYPE_WIIMOTE,
	ACTIVEPADTYPE_NONE,
};

enum ActivePadAssigned
{
	ACTIVEPADASSIGNED_FALSE=0,
	ACTIVEPADASSIGNED_TRUE,
};

int activePad=ConfigureButtonsFrame::SUBMENU_N64_PAD0;
int activePadType=ACTIVEPADTYPE_NONE;
int activePadAssigned=ACTIVEPADASSIGNED_TRUE;

void ConfigureButtonsFrame::activateSubmenu(int submenu)
{
	controller_config_t* currentConfig;

	if (submenu != SUBMENU_N64_PADNONE)
	{
		activePad = submenu;
	}

	//Fill out title text
	if (virtualControllers[activePad].control == &controller_GC)
		activePadType = ACTIVEPADTYPE_GAMECUBE;
#ifdef HW_RVL
	else if (virtualControllers[activePad].control == &controller_ExtenmoteGC)
		activePadType = ACTIVEPADTYPE_EXTENMOTEGC;
	else if (virtualControllers[activePad].control == &controller_ExtenmoteN64)
		activePadType = ACTIVEPADTYPE_EXTENMOTEN64;
	else if (virtualControllers[activePad].control == &controller_ExtenmoteSNES)
		activePadType = ACTIVEPADTYPE_EXTENMOTESNES;
	else if (virtualControllers[activePad].control == &controller_ExtenmoteNES)
		activePadType = ACTIVEPADTYPE_EXTENMOTENES;
	else if (virtualControllers[activePad].control == &controller_WiiUPro)
		activePadType = ACTIVEPADTYPE_WIIUPRO;
	else if (virtualControllers[activePad].control == &controller_Classic)
		activePadType = ACTIVEPADTYPE_CLASSIC;
	else if (virtualControllers[activePad].control == &controller_WiimoteNunchuk)
		activePadType = ACTIVEPADTYPE_WIIMOTENUNCHUCK;
	else if (virtualControllers[activePad].control == &controller_Wiimote)
		activePadType = ACTIVEPADTYPE_WIIMOTE;
#endif //HW_RVL
	else
		activePadType = ACTIVEPADTYPE_NONE;

	if (activePadType == ACTIVEPADTYPE_NONE)
	{
		sprintf(TITLE_STRING, "N64 Pad %d: No Physical Controller Assigned", activePad+1 );

		if (activePadAssigned == ACTIVEPADASSIGNED_TRUE) //Reset to "Next Pad" button
		{
			activePadAssigned = ACTIVEPADASSIGNED_FALSE;
			menu::Focus::getInstance().clearPrimaryFocus();
		}

		setDefaultFocus(FRAME_BUTTONS[0].button);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_UP, NULL);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_DOWN, NULL);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_LEFT, NULL);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_RIGHT, NULL);
		for (int i = 1; i < NUM_FRAME_BUTTONS; i++)
			FRAME_BUTTONS[i].button->setActive(false);
		for (int i = 5; i < 21; i++)
			strcpy(FRAME_STRINGS[i], "None");
		FRAME_BUTTONS[21].buttonString = FRAME_STRINGS[22];
	}
	else
	{
		sprintf(TITLE_STRING, "N64 Pad %d: %s Pad %d Mapping", activePad+1, controllerTypeStrings[activePadType], virtualControllers[activePad].number+1 );
	
		currentConfig = virtualControllers[activePad].config;

		if (activePadAssigned == ACTIVEPADASSIGNED_FALSE) //Reset to "Next Pad" button
		{
			activePadAssigned = ACTIVEPADASSIGNED_TRUE;
		}

		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_UP, FRAME_BUTTONS[FRAME_BUTTONS[0].focusUp].button);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_DOWN, FRAME_BUTTONS[FRAME_BUTTONS[0].focusDown].button);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_LEFT, FRAME_BUTTONS[FRAME_BUTTONS[0].focusLeft].button);
		FRAME_BUTTONS[0].button->setNextFocus(menu::Focus::DIRECTION_RIGHT, FRAME_BUTTONS[FRAME_BUTTONS[0].focusRight].button);
		for (int i = 1; i < NUM_FRAME_BUTTONS; i++)
			FRAME_BUTTONS[i].button->setActive(true);

		//Assign text to each button
		strcpy(FRAME_STRINGS[5], currentConfig->L->name);
		strcpy(FRAME_STRINGS[6], currentConfig->R->name);
		strcpy(FRAME_STRINGS[7], currentConfig->START->name);
		strcpy(FRAME_STRINGS[8], currentConfig->DU->name);
		strcpy(FRAME_STRINGS[9], currentConfig->DL->name);
		strcpy(FRAME_STRINGS[10], currentConfig->DR->name);
		strcpy(FRAME_STRINGS[11], currentConfig->DD->name);
		strcpy(FRAME_STRINGS[12], currentConfig->CU->name);
		strcpy(FRAME_STRINGS[13], currentConfig->CL->name);
		strcpy(FRAME_STRINGS[14], currentConfig->CR->name);
		strcpy(FRAME_STRINGS[15], currentConfig->CD->name);
		strcpy(FRAME_STRINGS[16], currentConfig->Z->name);
		strcpy(FRAME_STRINGS[17], currentConfig->B->name);
		strcpy(FRAME_STRINGS[18], currentConfig->A->name);
		strcpy(FRAME_STRINGS[19], currentConfig->analog->name);
		strcpy(FRAME_STRINGS[20], currentConfig->exit->name);
		FRAME_BUTTONS[21].buttonString = FRAME_STRINGS[currentConfig->inverted+22];
	}
}

void ConfigureButtonsFrame::updateFrame(float deltaTime)
{
	activateSubmenu(activePad);
}

namespace {

struct ControllerCallout
{
	int button;
	const char* label;
	int cardX, cardY;
	int elbowX, elbowY;
	int controlX, controlY;
};

// Coordinates follow the controls on the overhead photo. Z sits behind the center grip.
const ControllerCallout callouts[] = {
	{  5, "L",        176, 157, 212, 157, 251, 197 },
	{  6, "R",        480, 157, 432, 157, 391, 197 },
	{  7, "Start",    302, 171, 321, 205, 321, 238 },
	{  8, "D-Up",     176, 203, 240, 203, 263, 224 },
	{  9, "D-Left",   176, 249, 226, 249, 253, 233 },
	{ 10, "D-Right",  176, 341, 281, 290, 272, 233 },
	{ 11, "D-Down",   176, 295, 229, 295, 263, 243 },
	{ 12, "C-Up",     480, 203, 424, 203, 383, 215 },
	{ 13, "C-Left",   360, 171, 360, 210, 372, 226 },
	{ 14, "C-Right",  480, 249, 443, 249, 394, 226 },
	{ 15, "C-Down",   480, 295, 431, 275, 383, 237 },
	{ 16, "Z (rear)", 324, 382, 324, 357, 324, 300 },
	{ 17, "B",        425, 382, 350, 311, 356, 237 },
	{ 18, "A",        480, 341, 412, 304, 369, 250 },
	{ 19, "Stick",    213, 382, 294, 306, 321, 275 },
};

} // namespace

void ConfigureButtonsFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible())
		return;

	drawN64ControllerPhoto(gfx, 224, 174, 192, 188);

	gfx.setTEV(GX_PASSCLR);
	gfx.setColor(menu::skin::AccentInk);
	gfx.setLineWidth(2);
	for (const ControllerCallout& callout : callouts)
	{
		gfx.drawLine(callout.cardX, callout.cardY, callout.elbowX, callout.elbowY);
		gfx.drawLine(callout.elbowX, callout.elbowY, callout.controlX, callout.controlY);
		gfx.drawPoint(callout.controlX, callout.controlY, 5);
	}

	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::Ink);
	for (const ControllerCallout& callout : callouts)
	{
		const ButtonInfo& button = FRAME_BUTTONS[callout.button];
		font.drawString(button.x + button.width / 2, button.y - 11, callout.label, 0.66f, true);
	}
	font.drawString(98, 381, "Stick Axis", 0.66f, true);

	Frame::drawChildren(gfx);
}

extern MenuContext *pMenuContext;

void Func_NextPad()
{
	activePad = (activePad+1) %4;

	pMenuContext->getFrame(MenuContext::FRAME_CONFIGUREBUTTONS)->activateSubmenu(activePad);
}

void Func_DefaultConfig()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	memcpy(currentConfig, &virtualControllers[activePad].control->config_default, sizeof(controller_config_t));

	pMenuContext->getFrame(MenuContext::FRAME_CONFIGUREBUTTONS)->activateSubmenu(activePad);
}

static unsigned int which_slot = 0;

void Func_ToggleConfigSlot()
{
	which_slot = (which_slot+1) %4;
	FRAME_STRINGS[2][5] = which_slot + '1';
}

void Func_LoadConfig()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	memcpy(currentConfig, &virtualControllers[activePad].control->config_slot[which_slot], sizeof(controller_config_t));

	pMenuContext->getFrame(MenuContext::FRAME_CONFIGUREBUTTONS)->activateSubmenu(activePad);
}

void Func_SaveConfig()
{
	char buffer [50] = "";
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	memcpy(&virtualControllers[activePad].control->config_slot[which_slot], currentConfig, sizeof(controller_config_t));

	//todo: save button configuration to file here

	sprintf(buffer,"Saved current button mapping to slot %d.",which_slot+1);
	menu::MessageBox::getInstance().fadeMessage(buffer);
//	menu::MessageBox::getInstance().setMessage(buffer);
}

// Rift64: choose a mapping from a drop-down under the button instead of
// cycling one step per press, which made it easy to overshoot.
static button_t* pickMapping(int frameButton, button_t* choices, int count, button_t* current)
{
	const char* names[menu::DropDown::MAX_CHOICES];
	if (count > menu::DropDown::MAX_CHOICES)
		count = menu::DropDown::MAX_CHOICES;
	for (int i = 0; i < count; i++)
		names[i] = choices[i].name;
	const ButtonInfo& button = FRAME_BUTTONS[frameButton];
	const int choice = menu::DropDown::getInstance().choose(names, count, current->index,
		button.x, button.y, button.width, button.height);
	return choice >= 0 ? &choices[choice] : current;
}

void Func_ToggleButtonL()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->L = pickMapping(5, control->buttons, control->num_buttons, currentConfig->L);
	strcpy(FRAME_STRINGS[5], currentConfig->L->name);
}

void Func_ToggleButtonR()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->R = pickMapping(6, control->buttons, control->num_buttons, currentConfig->R);
	strcpy(FRAME_STRINGS[6], currentConfig->R->name);
}

void Func_ToggleButtonStart()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->START = pickMapping(7, control->buttons, control->num_buttons, currentConfig->START);
	strcpy(FRAME_STRINGS[7], currentConfig->START->name);
}

void Func_ToggleButtonDup()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->DU = pickMapping(8, control->buttons, control->num_buttons, currentConfig->DU);
	strcpy(FRAME_STRINGS[8], currentConfig->DU->name);
}

void Func_ToggleButtonDleft()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->DL = pickMapping(9, control->buttons, control->num_buttons, currentConfig->DL);
	strcpy(FRAME_STRINGS[9], currentConfig->DL->name);
}

void Func_ToggleButtonDright()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->DR = pickMapping(10, control->buttons, control->num_buttons, currentConfig->DR);
	strcpy(FRAME_STRINGS[10], currentConfig->DR->name);
}

void Func_ToggleButtonDdown()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->DD = pickMapping(11, control->buttons, control->num_buttons, currentConfig->DD);
	strcpy(FRAME_STRINGS[11], currentConfig->DD->name);
}

void Func_ToggleButtonCup()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->CU = pickMapping(12, control->buttons, control->num_buttons, currentConfig->CU);
	strcpy(FRAME_STRINGS[12], currentConfig->CU->name);
}

void Func_ToggleButtonCleft()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->CL = pickMapping(13, control->buttons, control->num_buttons, currentConfig->CL);
	strcpy(FRAME_STRINGS[13], currentConfig->CL->name);
}

void Func_ToggleButtonCright()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->CR = pickMapping(14, control->buttons, control->num_buttons, currentConfig->CR);
	strcpy(FRAME_STRINGS[14], currentConfig->CR->name);
}

void Func_ToggleButtonCdown()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->CD = pickMapping(15, control->buttons, control->num_buttons, currentConfig->CD);
	strcpy(FRAME_STRINGS[15], currentConfig->CD->name);
}

void Func_ToggleButtonZ()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->Z = pickMapping(16, control->buttons, control->num_buttons, currentConfig->Z);
	strcpy(FRAME_STRINGS[16], currentConfig->Z->name);
}

void Func_ToggleButtonB()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->B = pickMapping(17, control->buttons, control->num_buttons, currentConfig->B);
	strcpy(FRAME_STRINGS[17], currentConfig->B->name);
}

void Func_ToggleButtonA()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->A = pickMapping(18, control->buttons, control->num_buttons, currentConfig->A);
	strcpy(FRAME_STRINGS[18], currentConfig->A->name);
}

void Func_ToggleAnalogStick()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->analog = pickMapping(19, control->analog_sources, control->num_analog_sources, currentConfig->analog);
	strcpy(FRAME_STRINGS[19], currentConfig->analog->name);
}

void Func_ToggleButtonExit()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	controller_t* control = virtualControllers[activePad].control;
	currentConfig->exit = pickMapping(20, control->menu_combos, control->num_menu_combos, currentConfig->exit);
	strcpy(FRAME_STRINGS[20], currentConfig->exit->name);
}

void Func_ToggleInverted()
{
	controller_config_t* currentConfig = virtualControllers[activePad].config;
	const char* names[4] = { FRAME_STRINGS[22], FRAME_STRINGS[23], FRAME_STRINGS[24], FRAME_STRINGS[25] };
	const ButtonInfo& button = FRAME_BUTTONS[21];
	const int choice = menu::DropDown::getInstance().choose(names, 4, currentConfig->inverted,
		button.x, button.y, button.width, button.height);
	if (choice >= 0)
		currentConfig->inverted = choice;
	FRAME_BUTTONS[21].buttonString = FRAME_STRINGS[currentConfig->inverted+22];
}

void Func_ReturnFromConfigureButtonsFrame()
{
	menu::Gui::getInstance().menuLogo->setVisible(true);
	pMenuContext->setActiveFrame(MenuContext::FRAME_SETTINGS,SettingsFrame::SUBMENU_INPUT);
}
