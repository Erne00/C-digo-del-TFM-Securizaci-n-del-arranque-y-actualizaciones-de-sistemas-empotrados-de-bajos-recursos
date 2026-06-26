################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (10.3-2021.10)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
S_UPPER_SRCS += \
../Application/Startup/startup_stm32l5xx_ns.S 

OBJS += \
./Application/Startup/startup_stm32l5xx_ns.o 

S_UPPER_DEPS += \
./Application/Startup/startup_stm32l5xx_ns.d 


# Each subdirectory must supply rules for building sources it contributes
Application/Startup/%.o: ../Application/Startup/%.S Application/Startup/subdir.mk
	arm-none-eabi-gcc -mcpu=cortex-m33 -g3 -c -I../../ -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/includes" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/controller" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/utils" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Template" -x assembler-with-cpp -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv5-sp-d16 -mfloat-abi=softfp -mthumb -o "$@" "$<"

clean: clean-Application-2f-Startup

clean-Application-2f-Startup:
	-$(RM) ./Application/Startup/startup_stm32l5xx_ns.d ./Application/Startup/startup_stm32l5xx_ns.o

.PHONY: clean-Application-2f-Startup

