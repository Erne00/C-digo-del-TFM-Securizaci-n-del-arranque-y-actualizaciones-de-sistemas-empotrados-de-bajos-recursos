################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (10.3-2021.10)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.c 

OBJS += \
./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.o 

C_DEPS += \
./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.d 


# Each subdirectory must supply rules for building sources it contributes
BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.o: C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.c BlueNRG-MS/hci/hci_tl_patterns/Template/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m33 -g3 -DSTM32L562xx -DUSE_HAL_DRIVER -DSST_ENCRYPTION -DTFM_PSA_API -DTFM_LVL=2 -DTFM_LEGACY_API -DBL2 -c -I../../../../../../../../Drivers/CMSIS/Include -I../../../../../../../../Drivers/CMSIS/Device/ST/STM32L5xx/Include -I../../../../../../../../Drivers/STM32L5xx_HAL_Driver/Inc -I../../../../../../../../Drivers/BSP/STM32L562E-DK -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/spm -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/interface/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware -I../../../NonSecure/Inc -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/ext/common -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/ext/driver -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/bl2/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/test/suites/crypto -I../../../../Linker -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/lib/ext/qcbor/inc -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core/include -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/includes" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/controller" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/utils" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Template" -Os -ffunction-sections -fdata-sections -Wall -fshort-enums  -funsigned-char   -msoft-float -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv5-sp-d16 -mfloat-abi=softfp -mthumb -o "$@"

clean: clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Template

clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Template:
	-$(RM) ./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.cyclo ./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.d ./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.o ./BlueNRG-MS/hci/hci_tl_patterns/Template/hci_tl_interface.su

.PHONY: clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Template

