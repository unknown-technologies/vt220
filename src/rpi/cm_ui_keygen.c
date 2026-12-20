#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>

#include "spf.h"
#include "cm.h"

#define	FIELD_PWD_1	0
#define	FIELD_PWD_2	1

typedef struct {
	CMKEY*		key;
	SPFLabel	message;
	SPFLabel	passphrase_1_lbl;
	SPFLabel	passphrase_2_lbl;
	SPFInputPwd	passphrase_1_in;
	SPFInputPwd	passphrase_2_in;
	SPFWidget*	widgets[6];
	char		passphrase_1[64];
	char		passphrase_2[64];
} CMKeyGenerationMenu;

static void CMiKeyGenerationMenuGenerateKey(SPFInputPwd* field)
{
	SPFPanel* self = SPFGetWidgetPanel(&field->widget);
	CMKeyGenerationMenu* this = (CMKeyGenerationMenu*) SPFGetPanelUserData(self);
	CM* cm = (CM*) SPFGetUserData(SPFGet(self));

	if(strncmp(this->passphrase_1, this->passphrase_2, sizeof(this->passphrase_1))) {
		SPFShowError(SPFGet(self), "Passphrases do not match!");
		return;
	}

	if(!*this->passphrase_1) {
		SPFShowError(SPFGet(self), "Passphrase cannot be empty!");
		return;
	}

	char* private_key;
	char* public_key;

	if(SSHGenerateKey(this->passphrase_1, &private_key, &public_key)) {
		size_t pubkey_len = strlen(public_key);
		size_t privkey_len = strlen(private_key);

		if(pubkey_len >= sizeof(cm->ssh_key.public_key)) {
			SPFShowError(SPFGet(self), "Public key too long");
			free(private_key);
			free(public_key);
			goto end;
		}

		if(privkey_len >= sizeof(cm->ssh_key.private_key)) {
			SPFShowError(SPFGet(self), "Private key too long");
			free(private_key);
			free(public_key);
			goto end;
		}

		cm->ssh_key.type = CM_KEY_ED25519;
		strncpy(cm->ssh_key.public_key, public_key, sizeof(cm->ssh_key.public_key) - 1);
		strncpy(cm->ssh_key.private_key, private_key, sizeof(cm->ssh_key.private_key) - 1);

		free(private_key);
		free(public_key);
	}

end:
	SPFDestroyPanel(self);
}

void CMKeyGenerationMenuCreate(SPFPanel* self)
{
	size_t size = sizeof(CMKeyGenerationMenu);
	int pagesize = sysconf(_SC_PAGESIZE);
	if(size % pagesize) {
		size += pagesize - (size % pagesize);
	}

	CMKeyGenerationMenu* this = (CMKeyGenerationMenu*) aligned_alloc(pagesize, size);
	if(!this) {
		SPFDestroyPanel(self);
		SPFShowError(SPFGet(self), "Cannot allocate memory for key generation panel");
		return;
	}

	/* lock page in memory to avoid swapping the passphrase to disk */
	if(mlock(this, size) == -1) {
		SPFShowError(SPFGet(self), "WARNING: Passphrase memory not locked!");
	}

	memset(this, 0, sizeof(CMKeyGenerationMenu));
	SPFSetPanelUserData(self, (void*) this);

	SPFSetDialog(self);

	size_t lines = 8;
	size_t columns = 74;
	SPFSetSize(self, lines, columns);

	SPFCreateLabel(&this->message, 3, 3, "Enter passphrase to protect private key. Finish with ENTER.", 0);
	SPFCreateLabel(&this->passphrase_1_lbl, 5, 3, "Passphrase:", 0);
	SPFCreateLabel(&this->passphrase_2_lbl, 6, 3, "Repeat:", 0);
	SPFCreateInputPwd(&this->passphrase_1_in, FIELD_PWD_1, 5, 16, this->passphrase_1, 56, CMiKeyGenerationMenuGenerateKey);
	SPFCreateInputPwd(&this->passphrase_2_in, FIELD_PWD_2, 6, 16, this->passphrase_2, 56, CMiKeyGenerationMenuGenerateKey);

	this->widgets[0] = &this->message.widget;
	this->widgets[1] = &this->passphrase_1_lbl.widget;
	this->widgets[2] = &this->passphrase_1_in.widget;
	this->widgets[3] = &this->passphrase_2_lbl.widget;
	this->widgets[4] = &this->passphrase_2_in.widget;
	this->widgets[5] = NULL;

	SPFShowCursor(self);

	SPFSetWidgets(self, this->widgets);

	SPFSetPanelTitle(self, "SSH Keypair Generation");
}

void CMKeyGenerationMenuDestroy(SPFPanel* self)
{
	CMKeyGenerationMenu* this = (CMKeyGenerationMenu*) SPFGetPanelUserData(self);

	if(this) {
		/* first clear the passphrase from memory */
		explicit_bzero(this->passphrase_1, sizeof(this->passphrase_1));
		explicit_bzero(this->passphrase_2, sizeof(this->passphrase_2));

		/* only then unlock the range */
		size_t size = sizeof(CMKeyGenerationMenu);
		int pagesize = sysconf(_SC_PAGESIZE);
		if(size % pagesize) {
			size += pagesize - (size % pagesize);
		}
		munlock(this, size);
	}

	free(this);
}

void CMKeyGenerationMenuProcess(SPFPanel* self, u16 key)
{
	switch(key) {
		case VT220_KEY_F12:
			SPFDestroyPanel(self);
			break;
	}
}

static SPFPanelDefinition message_box = {
	.init = CMKeyGenerationMenuCreate,
	.draw = NULL,
	.resize = NULL,
	.process = CMKeyGenerationMenuProcess,
	.destroy = CMKeyGenerationMenuDestroy
};

void CMiCreateKeyGenerationMenu(CM* self, CMKEY* key)
{
	ASSERT(key);

	SPFPanel* panel = SPFCreatePanel(&self->spf, &message_box);
	if(!panel) {
		return;
	}

	CMKeyGenerationMenu* this = (CMKeyGenerationMenu*) SPFGetPanelUserData(panel);
	if(!this) {
		return;
	}
	this->key = key;
}
