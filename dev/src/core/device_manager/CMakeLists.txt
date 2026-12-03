add_library(stfuzz_device_manager STATIC
  DeviceManager.cpp
  InjectorStm32WbSerialLink.cpp
  ${STFUZZ_INC}/core/device_manager/DeviceManager.hpp
  ${STFUZZ_INC}/core/device_manager/DeviceSubscriber.hpp
  ${STFUZZ_INC}/core/device_manager/DeviceTypes.hpp
  ${STFUZZ_INC}/core/device_manager/SerialLinkInterface.hpp
  ${STFUZZ_INC}/core/device_manager/InjectorStm32WbSerialLink.hpp
)
target_include_directories(stfuzz_device_manager PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_device_manager PUBLIC stfuzz_utils)
if(WIN32)
  target_link_libraries(stfuzz_device_manager PRIVATE setupapi advapi32)
endif()
