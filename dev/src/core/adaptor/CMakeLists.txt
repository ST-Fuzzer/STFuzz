add_library(stfuzz_adaptor STATIC
  ${STFUZZ_INC}/core/adaptor/AdaptorConfigInterface.hpp
  ${STFUZZ_INC}/core/adaptor/AdaptorInterface.hpp
  ${STFUZZ_INC}/core/adaptor/AdaptorSubscriber.hpp
  ${STFUZZ_INC}/core/adaptor/injector/InjectorConfig.hpp
  ${STFUZZ_INC}/core/adaptor/injector/InjectorController.hpp
  injector/InjectorConfig.cpp
  injector/InjectorController.cpp
)
target_include_directories(stfuzz_adaptor PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_adaptor PUBLIC stfuzz_utils)
