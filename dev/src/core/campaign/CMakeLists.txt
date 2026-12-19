find_package(Threads REQUIRED)

add_library(stfuzz_campaign STATIC
  ${STFUZZ_INC}/core/campaign/CampaignManager.hpp
  CampaignManager.cpp
)
target_include_directories(stfuzz_campaign PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_campaign PUBLIC
  stfuzz_adaptor
  stfuzz_feedback_manager
  Threads::Threads
)