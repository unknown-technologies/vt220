#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "types.h"
#include "vt.h"
#include "spf.h"
#include "cm.h"

#define	FIELD_CLOSE	0
#define	FIELD_ROTATE	1
#define	FIELD_PHOSPHOR	2
#define	FIELD_RAW	3

typedef struct {
	SPFLabel	lbl_close;
	SPFCheckbox	sys_close;
	SPFLabel	lbl_rotate;
	SPFLabel	lbl_rotate_info;
	SPFInputChar	sys_rotate;
	SPFLabel	lbl_phosphor;
	SPFLabel	lbl_phosphor_info;
	SPFInputChar	sys_phosphor;
	SPFLabel	lbl_raw;
	SPFCheckbox	sys_raw;

	SPFWidget*	widgets[11];
} CMSystemConfigMenu;

static void CMiSystemConfigMenuInitWidgets(SPFPanel* self);

void CMSystemConfigMenuCreate(SPFPanel* self)
{
	CMSystemConfigMenu* this = (CMSystemConfigMenu*) malloc(sizeof(CMSystemConfigMenu));
	if(!this) {
		SPFDestroyPanel(self);
		SPFShowError(SPFGet(self), "Cannot allocate memory for system menu");
		return;
	}

	memset(this, 0, sizeof(CMSystemConfigMenu));
	SPFSetPanelUserData(self, (void*) this);

	SPFSetPanelTitle(self, "System Configuration");

	SPFShowCursor(self);

	CMiSystemConfigMenuInitWidgets(self);
}

void CMSystemConfigMenuCloseChange(SPFCheckbox* self)
{
	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	CM* cm = (CM*) SPFGetUserData(SPFGet(panel));
	bool state = SPFGetCheckboxState(self);

	if(state) {
		cm->flags |= CM_FLAG_CLOSE;
	} else {
		cm->flags &= ~CM_FLAG_CLOSE;
	}
}

void CMSystemConfigMenuRotationChange(SPFInputChar* self)
{
	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	CM* cm = (CM*) SPFGetUserData(SPFGet(panel));
	char value = SPFGetInputCharValue(self);

	int rot;
	switch(value) {
		default:
		case '0':
			rot = CM_ROTATION_0;
			break;
		case '1':
			rot = CM_ROTATION_90;
			break;
		case '2':
			rot = CM_ROTATION_180;
			break;
		case '3':
			rot = CM_ROTATION_270;
			break;
	}

	CMSetScreenRotation(cm, rot);
}

void CMSystemConfigMenuPhosphorChange(SPFInputChar* self)
{
	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	CM* cm = (CM*) SPFGetUserData(SPFGet(panel));
	char value = SPFGetInputCharValue(self);

	int color;
	switch(value) {
		default:
		case 'A':
			color = CM_FLAG_CAMBER;
			break;
		case 'G':
			color = CM_FLAG_CGREEN;
			break;
		case 'W':
			color = CM_FLAG_CWHITE;
			break;
	}

	CMSetPhosphorColor(cm, color);
}

void CMSystemConfigMenuRawChange(SPFCheckbox* self)
{
	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	CM* cm = (CM*) SPFGetUserData(SPFGet(panel));
	bool state = SPFGetCheckboxState(self);

	CMSetRawScreen(cm, state);
}

static void CMiSystemConfigMenuInitWidgets(SPFPanel* self)
{
	CM* cm = (CM*) SPFGetUserData(SPFGet(self));
	CMSystemConfigMenu* this = (CMSystemConfigMenu*) SPFGetPanelUserData(self);

	SPFCreateLabel(&this->lbl_close, 2, 2, "Show menu on disconnect:", 0);
	SPFCreateCheckbox(&this->sys_close, FIELD_CLOSE, 2, 30, CMSystemConfigMenuCloseChange);
	SPFCreateLabel(&this->lbl_rotate, 3, 2, "Screen rotation:", 0);
	SPFCreateLabel(&this->lbl_rotate_info, 3, 35, "(0=0\xB0, 1=90\xB0, 2=180\xB0, 3=270\xB0)", 0);
	SPFCreateInputChar(&this->sys_rotate, FIELD_ROTATE, 3, 30, "0123", true, CMSystemConfigMenuRotationChange);
	SPFCreateLabel(&this->lbl_phosphor, 4, 2, "Phosphor color:", 0);
	SPFCreateLabel(&this->lbl_phosphor_info, 4, 35, "(A=Amber, G=Green, W=White)", 0);
	SPFCreateInputChar(&this->sys_phosphor, FIELD_PHOSPHOR, 4, 30, "AWG", true, CMSystemConfigMenuPhosphorChange);
	SPFCreateLabel(&this->lbl_raw, 5, 2, "Raw screen:", 0);
	SPFCreateCheckbox(&this->sys_raw, FIELD_RAW, 5, 30, CMSystemConfigMenuRawChange);

	SPFSetCheckboxState(&this->sys_close, !!(cm->flags & CM_FLAG_CLOSE));
	SPFSetCheckboxState(&this->sys_raw, !!(cm->flags & CM_FLAG_RAW));

	char rot;
	switch(cm->flags & CM_FLAG_ROTMASK) {
		default:
		case CM_FLAG_ROT_0:
			rot = '0';
			break;
		case CM_FLAG_ROT_90:
			rot = '1';
			break;
		case CM_FLAG_ROT_180:
			rot = '2';
			break;
		case CM_FLAG_ROT_270:
			rot = '3';
			break;
	}

	SPFSetInputCharValue(&this->sys_rotate, rot);

	char color;
	switch(cm->flags & CM_FLAG_CMASK) {
		default:
		case CM_FLAG_CAMBER:
			color = 'A';
			break;
		case CM_FLAG_CGREEN:
			color = 'G';
			break;
		case CM_FLAG_CWHITE:
			color = 'W';
			break;
	}

	SPFSetInputCharValue(&this->sys_phosphor, color);

	int id = 0;
	this->widgets[id++] = (SPFWidget*) &this->lbl_close;
	this->widgets[id++] = (SPFWidget*) &this->sys_close;
	this->widgets[id++] = (SPFWidget*) &this->lbl_rotate;
	this->widgets[id++] = (SPFWidget*) &this->sys_rotate;
	this->widgets[id++] = (SPFWidget*) &this->lbl_rotate_info;
	this->widgets[id++] = (SPFWidget*) &this->lbl_phosphor;
	this->widgets[id++] = (SPFWidget*) &this->sys_phosphor;
	this->widgets[id++] = (SPFWidget*) &this->lbl_phosphor_info;
	this->widgets[id++] = (SPFWidget*) &this->lbl_raw;
	this->widgets[id++] = (SPFWidget*) &this->sys_raw;
	this->widgets[id++] = NULL;

	SPFSetWidgets(self, this->widgets);
}

void CMSystemConfigMenuDestroy(SPFPanel* self)
{
	CMSystemConfigMenu* this = (CMSystemConfigMenu*) SPFGetPanelUserData(self);

	free(this);
}

void CMSystemConfigMenuDraw(SPFPanel* self)
{
	SPFPrintAt(self, 21, 2, "F4=End", 0);
	SPFPrintAt(self, 21, SPFGetWidth(self) - 8, "F12=Back", 0);
}

void CMSystemConfigMenuProcess(SPFPanel* self, u16 key)
{
	switch(key) {
		case VT220_KEY_F12:
			SPFDestroyPanel(self);
			break;
		default:
			break;
	}
}

static SPFPanelDefinition system_config_menu = {
	.init = CMSystemConfigMenuCreate,
	.draw = CMSystemConfigMenuDraw,
	.resize = NULL,
	.process = CMSystemConfigMenuProcess,
	.destroy = CMSystemConfigMenuDestroy
};

void CMiCreateSystemConfigMenu(CM* self)
{
	SPFCreatePanel(&self->spf, &system_config_menu);
}
