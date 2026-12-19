add_library(stfuzz_feedback_manager STATIC
  ${STFUZZ_INC}/core/feedback_manager/FeedbackManagerInterface.hpp
  ${STFUZZ_INC}/core/feedback_manager/injector/InjectorFeedbackManager.hpp
  injector/InjectorFeedbackManager.cpp
)
target_include_directories(stfuzz_feedback_manager PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_feedback_manager PUBLIC stfuzz_adaptor stfuzz_utils)