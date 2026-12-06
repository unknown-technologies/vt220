#ifndef __AI_H__
#define __AI_H__

#include "types.h"

bool	AIInit(void (*render_callback)(s16* buffer, unsigned int samples));
void	AIDestroy(void);

#endif
