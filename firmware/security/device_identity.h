#ifndef DEVICE_IDENTITY_H_
#define DEVICE_IDENTITY_H_

#include <stdint.h>
#include "mxc_sys.h"

/* Read the factory USN (MXC_SYS_USN_LEN bytes) into usn. Identifier only, not a secret. */
int device_identity_get_usn(uint8_t *usn);

#endif /* DEVICE_IDENTITY_H_ */
