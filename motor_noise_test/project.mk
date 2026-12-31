BOARD = FTHR_Apps_P1

FW := ../firmware
VPATH += $(FW)/sensor $(FW)/actuator $(FW)/system
IPATH += $(FW)/sensor $(FW)/actuator $(FW)/system
SRCS += main.c spi1_safe.c mpu6500.c aht21b.c vib_motor.c tb_time.c tb_watchdog.c
AUTOSEARCH = 0
PROJ_CFLAGS += -Wall
PROJ_LIBS += m
