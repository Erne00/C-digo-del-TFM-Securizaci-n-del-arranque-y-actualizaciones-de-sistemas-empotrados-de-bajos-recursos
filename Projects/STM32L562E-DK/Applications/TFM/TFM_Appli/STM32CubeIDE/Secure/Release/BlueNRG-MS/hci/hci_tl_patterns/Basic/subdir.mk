################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (10.3-2021.10)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.c 

OBJS += \
./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.o 

C_DEPS += \
./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.d 


# Each subdirectory must supply rules for building sources it contributes
BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.o: C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.c BlueNRG-MS/hci/hci_tl_patterns/Basic/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m33 -g3 -DNDEBUG -DSTM32L562xx -DBL2 -DUSE_HAL_DRIVER -DSST_ENCRYPTION -DTFM_PSA_API=1 -DTFM_LVL=1 -DTFM_LEGACY_API -DSST_CREATE_FLASH_LAYOUT -DMULADDC_CANNOT_USE_R7 '-DMBEDTLS_CONFIG_FILE=<tfm_mbedcrypto_config.h>' -DITS_CREATE_FLASH_LAYOUT -c -I../../../../Linker -I../../../Secure/Inc -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/includes" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/controller" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/utils" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Basic" -I"C:/STM32CubeL5_package/STM32Cube_FW_L5_V1.5.0/Middlewares/ST/BlueNRG-MS/hci/hci_tl_patterns/Template" -I../../../../../../../../Drivers/CMSIS/Include -I../../../../../../../../Drivers/CMSIS/Device/ST/STM32L5xx/Include -I../../../../../../../../Drivers/STM32L5xx_HAL_Driver/Inc -I../../../../../../../../Drivers/BSP/STM32L562E-DK -I../../../../../../../../Middlewares/Third_Party -I../../../../../../../../Middlewares/Third_Party/mbed-crypto/include -I../../../../../../../../Middlewares/Third_Party/mbed-crypto/include/mbedtls -I../../../../../../../../Middlewares/Third_Party/mbed-crypto/include/psa -I../../../../../../../../Middlewares/Third_Party/trustedfirmware -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/spm -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core/arch/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core/ipc -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/core/ipc/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/platform -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/crypto -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/audit_logging -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/secure_storage -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/initial_attestation -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/secure_fw/services/initial_attestation/psa_manifest -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/interface/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/interface/include/psa_manifest -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/ext/common -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/platform/ext/driver -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/lib/ext/qcbor/inc -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/lib/ext/qcbor/util -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/lib/t_cose/inc -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/lib/t_cose/src -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/bl2/include -I../../../../../../../../Middlewares/Third_Party/trustedfirmware/test/suites/attestation -Os -ffunction-sections -fdata-sections -Wall -fshort-enums -fshort-wchar -funsigned-char -msoft-float -Wall -Wno-format -Wno-return-type -fstack-usage -fcyclomatic-complexity -mcmse -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfloat-abi=soft -mthumb -o "$@"

clean: clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Basic

clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Basic:
	-$(RM) ./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.cyclo ./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.d ./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.o ./BlueNRG-MS/hci/hci_tl_patterns/Basic/hci_tl.su

.PHONY: clean-BlueNRG-2d-MS-2f-hci-2f-hci_tl_patterns-2f-Basic

