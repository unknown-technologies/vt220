#include <string.h>

#include "vt.h"
#include "spf.h"

void SPFCreateInputPwd(SPFInputPwd* self, unsigned int id, unsigned int line, unsigned int col, char* string, int len,
		void (*callback)(SPFInputPwd*))
{
	ASSERT(self);
	ASSERT(string);

	SPFCreateWidget(&self->widget, SPF_WIDGET_INPUT_PWD, id);
	self->widget.pos_x = col;
	self->widget.pos_y = line;
	self->string = string;
	self->max_len = len;
	self->len = strnlen(string, len);
	ASSERT(self->len <= self->max_len);
	self->cursor = self->len; /* cursor is at the end of the field by default */
	self->callback = callback;
}

void SPFDrawInputPwd(SPFInputPwd* self)
{
	ASSERT(self);
	ASSERT(self->widget.type == SPF_WIDGET_INPUT_PWD);

	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	SPFGoto(panel, self->widget.pos_y, self->widget.pos_x);
	for(int i = 0; i < self->max_len; i++) {
		char c = self->string[i] ? '*' : ' ';
		SPFPutc(panel, c, SGR_BOLD | SGR_UNDERSCORE);
	}
}

void SPFFocusInputPwd(SPFInputPwd* self)
{
	ASSERT(self);
	ASSERT(self->widget.type == SPF_WIDGET_INPUT_PWD);

	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	SPFSetCursor(panel, self->widget.pos_y, self->widget.pos_x + self->cursor);
}

static void SPFInputPwdEnter(SPFInputPwd* self)
{
	ASSERT(self);
	ASSERT(self->widget.type == SPF_WIDGET_INPUT_PWD);

	if(self->callback) {
		self->callback(self);
	}
}

bool SPFProcessInputPwd(SPFInputPwd* self, u16 key)
{
	ASSERT(self);
	ASSERT(self->widget.type == SPF_WIDGET_INPUT_PWD);

	SPFPanel* panel = SPFGetWidgetPanel(&self->widget);
	SPF* spf = SPFGet(panel);

	switch(key) {
		case CR:
		case VT220_KEY_KP_ENTER:
			SPFInputPwdEnter(self);
			return true;
		case BS:
		case DEL:
			if(self->cursor > 0) {
				for(int i = self->cursor - 1; i < self->len; i++) {
					if(i + 1 == self->len) {
						self->string[i] = 0;
					} else {
						self->string[i] = self->string[i + 1];
					}
				}
				self->len--;
				self->cursor--;
				SPFRepaint(spf);
				VT220ResetCursorTime(SPFGetVT(spf));
			}
			return true;
		case VT220_KEY_REMOVE:
			if(self->cursor < self->len) {
				for(int i = self->cursor; i < self->len; i++) {
					if(i + 1 == self->len) {
						self->string[i] = 0;
					} else {
						self->string[i] = self->string[i + 1];
					}
				}
				self->len--;
				SPFRepaint(spf);
				VT220ResetCursorTime(SPFGetVT(spf));
			}
			return true;
		case VT220_KEY_LEFT:
			if(self->cursor > 0) {
				self->cursor--;
				SPFFocusInputPwd(self);
				VT220ResetCursorTime(SPFGetVT(spf));
				return true;
			} else {
				return false;
			}
		case VT220_KEY_RIGHT:
			if(self->cursor < self->len) {
				self->cursor++;
				SPFFocusInputPwd(self);
				VT220ResetCursorTime(SPFGetVT(spf));
				return true;
			} else {
				return false;
			}
		case VTCTRL('A'):
			self->cursor = 0;
			SPFFocusInputPwd(self);
			VT220ResetCursorTime(SPFGetVT(spf));
			return true;
		case VTCTRL('E'):
			self->cursor = self->len;
			SPFFocusInputPwd(self);
			VT220ResetCursorTime(SPFGetVT(spf));
			return true;
		case VTCTRL('U'):
			self->cursor = 0;
			self->len = 0;
			memset(self->string, 0, self->max_len);
			SPFRepaint(spf);
			return true;
		case VT220_KEY_KP_0:
		case VT220_KEY_KP_1:
		case VT220_KEY_KP_2:
		case VT220_KEY_KP_3:
		case VT220_KEY_KP_4:
		case VT220_KEY_KP_5:
		case VT220_KEY_KP_6:
		case VT220_KEY_KP_7:
		case VT220_KEY_KP_8:
		case VT220_KEY_KP_9:
			key = key - VT220_KEY_KP_0 + '0';
			/* fallthrough */
		default:
			if(((key >= 0x20 && key < 0x7F) || (key >= 0x9F && key < 0xFF)) && self->cursor < self->max_len) {
				/* insert mode */
				int end = self->len - 1;
				if(end + 1 >= self->max_len - 2) {
					end = self->max_len - 2;
				}
				for(int i = end; i >= self->cursor; i--) {
					self->string[i + 1] = self->string[i];
				}
				self->string[self->cursor++] = (char) key;
				if(self->len < self->max_len) {
					self->len++;
				}
				SPFRepaint(spf);
				VT220ResetCursorTime(SPFGetVT(spf));
			}
			return (key >= 0x20 && key < 0x7F) || (key >= 0x9F && key < 0xFF);
	}
}
