add_executable(volition_client_kind_test
  client_kind_test.cpp
)

target_link_libraries(volition_client_kind_test PRIVATE
  Qt6::Core
  Qt6::Test
)

target_include_directories(volition_client_kind_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../host"
)

add_test(NAME volition_client_kind_test COMMAND volition_client_kind_test)

# Phase 4 automated regression for the plugin startup gate: loader exit codes
# 3/4/5 and the V1 entry pass-through, exercised against three stub DLLs.
if(WIN32)
  add_library(volition_stub_none SHARED loader_gate_stubs/stub_none.cpp)
  set_target_properties(volition_stub_none PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

  add_library(volition_stub_legacy SHARED loader_gate_stubs/stub_legacy.cpp)
  set_target_properties(volition_stub_legacy PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

  add_library(volition_stub_v1 SHARED loader_gate_stubs/stub_v1.cpp)
  set_target_properties(volition_stub_v1 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

  add_executable(volition_loader_gate_test
    loader_gate_test.cpp
  )
  target_include_directories(volition_loader_gate_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../clients/common"
  )
  target_link_libraries(volition_loader_gate_test PRIVATE
    Qt6::Core
    Qt6::Test
  )
  set_target_properties(volition_loader_gate_test PROPERTIES
    AUTOMOC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  )
  add_test(NAME volition_loader_gate_test COMMAND volition_loader_gate_test)
  set_tests_properties(volition_loader_gate_test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )
endif()

# Phase A: in-flight open index lifecycle. Compiles the Host service sources directly
# (DocumentOpenService lives in the volition_host exe, not a lib). No QProcess.
add_executable(volition_pending_open_index_test
  pending_open_index_test.cpp
  ../host/document_open_service.cpp
  ../host/library_store.cpp
)
target_include_directories(volition_pending_open_index_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../host"
)
target_link_libraries(volition_pending_open_index_test PRIVATE
  mps::host
  Qt6::Widgets
  Qt6::Test
)
set_target_properties(volition_pending_open_index_test PROPERTIES
  AUTOMOC ON
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME volition_pending_open_index_test COMMAND volition_pending_open_index_test)
set_tests_properties(volition_pending_open_index_test PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

# Phase A: tri-state open semantics, title timing, and not-found:/io:/closed: prefixes.
add_executable(volition_document_open_result_test
  document_open_result_test.cpp
  ../clients/text/text_document_view.hpp
)
target_include_directories(volition_document_open_result_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../clients/text"
)
target_link_libraries(volition_document_open_result_test PRIVATE
  volition_client_ui
  Qt6::Widgets
  Qt6::Test
)
set_target_properties(volition_document_open_result_test PROPERTIES
  AUTOMOC ON
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME volition_document_open_result_test COMMAND volition_document_open_result_test)
set_tests_properties(volition_document_open_result_test PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

# Phase 1b manual-acceptance harness: the four close-flow scenarios from the
# execution plan (Cancel / Discard / Save / failure-then-Deny) driven through
# the real product stack including the real modal QMessageBox (answers are
# simulated by clicking the actual dialog buttons), plus a reentry probe. Run
# explicitly with: ctest -R volition_close_flow_check
add_executable(volition_close_flow_check
  close_flow_check.cpp
  ../clients/text/text_document_view.hpp
)
target_include_directories(volition_close_flow_check PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../clients/text"
)
target_link_libraries(volition_close_flow_check PRIVATE
  volition_client_ui
  Qt6::Widgets
  Qt6::Test
)
set_target_properties(volition_close_flow_check PROPERTIES
  AUTOMOC ON
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME volition_close_flow_check COMMAND volition_close_flow_check)
set_tests_properties(volition_close_flow_check PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  TIMEOUT 60
)

# Phase B3 manual-gate harness: toggles the real OS high-contrast flag (restored on
# exit). Built into an isolated dir with its own config/; deliberately NOT registered
# with add_test so the default ctest suite never toggles machine-wide high contrast.
add_executable(volition_follow_system_check
  follow_system_hc_check.cpp
  ../host/theme_service.cpp
)
target_include_directories(volition_follow_system_check PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../host"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../MultiProcessShell/src/host"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../MultiProcessShell/src/ipc_qt"
)
target_link_libraries(volition_follow_system_check PRIVATE
  ${VOLITION_QTE_TARGET}
  Qt6::Widgets
)
set_target_properties(volition_follow_system_check PROPERTIES
  AUTOMOC ON
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/hc_check"
)
if(WIN32)
  foreach(_hc_lib IN ITEMS ${VOLITION_QTE_TARGET} Qt6::Core Qt6::Gui Qt6::Widgets)
    add_custom_command(TARGET volition_follow_system_check POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:${_hc_lib}>
              $<TARGET_FILE_DIR:volition_follow_system_check>
      VERBATIM
    )
  endforeach()
  add_custom_command(TARGET volition_follow_system_check POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:volition_follow_system_check>/platforms
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${Qt6_DIR}/../../../plugins/platforms/qoffscreen.dll"
            $<TARGET_FILE_DIR:volition_follow_system_check>/platforms/
    VERBATIM
  )
endif()

# Both test exes sit in bin/ beside the deployed MPS/QTE/QFR/Qt runtime; only the
# Qt6Test DLL (not deployed by windeployqt for the apps) and the offscreen platform
# plugin (tests run headless) need copying beside them.
if(WIN32)
  set(_volition_offscreen_plugin "${Qt6_DIR}/../../../plugins/platforms/qoffscreen.dll")
  foreach(_volition_test IN ITEMS volition_pending_open_index_test volition_document_open_result_test volition_close_flow_check)
    add_custom_command(TARGET ${_volition_test} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:Qt6::Test>
              $<TARGET_FILE_DIR:${_volition_test}>
      COMMAND ${CMAKE_COMMAND} -E make_directory
              $<TARGET_FILE_DIR:${_volition_test}>/platforms
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${_volition_offscreen_plugin}"
              $<TARGET_FILE_DIR:${_volition_test}>/platforms/
      COMMENT "Copy Qt6Test.dll + offscreen platform plugin beside ${_volition_test}"
      VERBATIM
    )
  endforeach()
endif()