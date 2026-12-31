#include "device_identity.h"
#include <stddef.h>

int device_identity_get_usn(uint8_t *usn)
{
    if (usn == NULL) {
        return E_NULL_PTR;
    }
    return MXC_SYS_GetUSN(usn, NULL);
}
