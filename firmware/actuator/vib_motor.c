#include "vib_motor.h"
#include "gpio.h"
#include "mxc_device.h"

void vib_motor_init(void)
{
    /* VDDIOH: 3.3 V drive, so the module's transistor turns on fully. */
    const mxc_gpio_cfg_t g = { MXC_GPIO1,          MXC_GPIO_PIN_6,        MXC_GPIO_FUNC_OUT,
                               MXC_GPIO_PAD_NONE,  MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0 };

    MXC_GPIO1->out_clr = MXC_GPIO_PIN_6;
    MXC_GPIO_Config(&g);
}

void vib_motor_set(bool on)
{
    if (on) {
        MXC_GPIO_OutSet(MXC_GPIO1, MXC_GPIO_PIN_6);
    } else {
        MXC_GPIO_OutClr(MXC_GPIO1, MXC_GPIO_PIN_6);
    }
}
