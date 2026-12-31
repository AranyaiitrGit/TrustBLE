###############################################################################
 #
 # Copyright (C) 2024 Analog Devices, Inc.
 #
 # Licensed under the Apache License, Version 2.0 (the "License");
 # you may not use this file except in compliance with the License.
 # You may obtain a copy of the License at
 #
 #     http://www.apache.org/licenses/LICENSE-2.0
 #
 # Unless required by applicable law or agreed to in writing, software
 # distributed under the License is distributed on an "AS IS" BASIS,
 # WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 # See the License for the specific language governing permissions and
 # limitations under the License.
 #
 ##############################################################################
# This file can be used to set build configuration
# variables.  These variables are defined in a file called 
# "Makefile" that is located next to this one.

# For instructions on how to use this system, see
# https://analogdevicesinc.github.io/msdk/USERGUIDE/#build-system

# **********************************************************

# Add your config here!
VPATH += security
IPATH += security
SRCS += security/aes_auth.c
SRCS += security/device_identity.c
VPATH += sensor
IPATH += sensor
SRCS += sensor/real_sensor.c
SRCS += sensor/spi1_safe.c
SRCS += sensor/mpu6500.c
SRCS += sensor/aht21b.c
VPATH += system
IPATH += system
SRCS += system/tb_time.c
SRCS += system/tb_watchdog.c
SRCS += system/counter_store.c
SRCS += system/counter_flash.c
# Reserves the flash pages that hold the message counter.
LINKERFILE = $(CURDIR)/max32655_trustble.ld
VPATH += dsp
IPATH += dsp
SRCS += dsp/fft_features.c
VPATH += communication
IPATH += communication
VPATH += actuator
IPATH += actuator
SRCS += actuator/vib_motor.c
SRCS += communication/ble_service.c
SRCS += communication/periph_main.c
SRCS += communication/stack_periph.c

# Cordio BLE (peripheral only, as in the BLE_periph example)
LIB_CORDIO = 1
INIT_PERIPHERAL = 1
INIT_CENTRAL = 0
TRACE = 0
