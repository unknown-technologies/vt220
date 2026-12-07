#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "types.h"
#include "vt.h"
#include "spf.h"
#include "cm.h"

typedef struct {
	SPFWidget*	widgets[10];
} CMKeyManagementMenu;

void CMKeyManagementMenuCreate(SPFPanel* self)
{
	CMKeyManagementMenu* this = (CMKeyManagementMenu*) malloc(sizeof(CMKeyManagementMenu));
	if(!this) {
		SPFDestroyPanel(self);
		SPFShowError(SPFGet(self), "Cannot allocate memory for key management menu");
		return;
	}

	memset(this, 0, sizeof(CMKeyManagementMenu));
	SPFSetPanelUserData(self, (void*) this);

	SPFSetPanelTitle(self, "Key Management Menu");

	SPFHideCursor(self);
}

void CMKeyManagementMenuDestroy(SPFPanel* self)
{
	CMKeyManagementMenu* this = (CMKeyManagementMenu*) SPFGetPanelUserData(self);

	free(this);
}

void CMKeyManagementMenuDraw(SPFPanel* self)
{
	CM* cm = (CM*) SPFGetUserData(SPFGet(self));

	SPFPrintAt(self, 2, 2, "SSH Key Type:", 0);
	switch(cm->ssh_key.type) {
		case CM_KEY_NONE:
			SPFPrintAt(self, 2, 16, "None", 0);
			break;
		case CM_KEY_RSA:
			SPFPrintAt(self, 2, 16, "RSA", 0);
			break;
		case CM_KEY_ED25519:
			SPFPrintAt(self, 2, 16, "ED25519", 0);
			break;
	}

	int pos_y = 4;
	if(cm->ssh_key.type != CM_KEY_NONE) {
		SPFPrintAt(self, pos_y, 2, "Public Key:", 0);

		int x = 16;
		int width = SPFGetWidth(self);
		int height = SPFGetHeight(self);
		SPFGoto(self, pos_y, x);
		for(char* c = cm->ssh_key.public_key; *c; c++) {
			if(x >= width) {
				x = 16;
				pos_y++;
				if(pos_y >= height) {
					break;
				}
				SPFGoto(self, pos_y, x);
			}
			SPFPutc(self, *c, 0);
			x++;
		}
		pos_y += 2;
	}

	SPFPrintAt(self, 21, 2, "F4=End", 0);
	if(cm->mode == CM_MODE_SSH) {
		SPFPrintAt(self, 21, (SPFGetWidth(self) - 19) / 2, "F11=Send Public Key", 0);
	} else if(cm->mode != CM_MODE_NONE) {
		int cols = SPFGetWidth(self) / 3;
		SPFPrintAt(self, 21, cols - 16 / 2, "F10=Generate Key", 0);
		SPFPrintAt(self, 21, 2 * cols - 19 / 2, "F11=Send Public Key", 0);
	} else {
		SPFPrintAt(self, 21, (SPFGetWidth(self) - 16) / 2, "F10=Generate Key", 0);
	}
	SPFPrintAt(self, 21, SPFGetWidth(self) - 8, "F12=Back", 0);
}

static void CMiKeyManagementMenuGenerateKey(SPFPanel* self)
{
	CM* cm = (CM*) SPFGetUserData(SPFGet(self));
	CMiCreateKeyGenerationMenu(cm, &cm->ssh_key);
}

static void CMiKeyManagementMenuRegenerateKey(void* ptr, bool confirm)
{
	if(!confirm) {
		return;
	}

	CMiKeyManagementMenuGenerateKey((SPFPanel*) ptr);
}

static void CMiKeyManagementMenuSendHash(void* ptr, bool confirm)
{
	if(!confirm) {
		return;
	}

	CM* cm = (CM*) ptr;
	for(const char* c = cm->ssh_key.public_key; *c; c++) {
		CMSend(cm, (unsigned char) *c);
	}
}

void CMKeyManagementMenuProcess(SPFPanel* self, u16 key)
{
	CM* cm = (CM*) SPFGetUserData(SPFGet(self));

	switch(key) {
		case VT220_KEY_F10:
			if(cm->mode != CM_MODE_SSH) {
				if(cm->ssh_key.type == CM_KEY_NONE) {
					CMiKeyManagementMenuGenerateKey(self);
				} else {
					CMiCreateMessageBox(cm, "Confirm", "Do you really want to regenerate the key (Y/N)?",
							CMiKeyManagementMenuRegenerateKey, self);
				}
			}
			break;
		case VT220_KEY_F11:
			if(cm->ssh_key.type != CM_KEY_NONE && cm->mode != CM_MODE_NONE) {
				CMiCreateMessageBox(cm, "Confirm", "Send public key hash into the current session (Y/N)?",
						CMiKeyManagementMenuSendHash, cm);
			}
			break;
		case VT220_KEY_F12:
			SPFDestroyPanel(self);
			break;
		default:
			break;
	}
}

static SPFPanelDefinition key_management_menu = {
	.init = CMKeyManagementMenuCreate,
	.draw = CMKeyManagementMenuDraw,
	.resize = NULL,
	.process = CMKeyManagementMenuProcess,
	.destroy = CMKeyManagementMenuDestroy
};

void CMiCreateKeyManagementMenu(CM* self)
{
	SPFCreatePanel(&self->spf, &key_management_menu);
}
