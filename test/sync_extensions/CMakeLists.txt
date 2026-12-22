# Clipping and reading-session uploads against a fake server. Plain asserts, so
# keep them on in a release build. The clipping code sizes its buffers per chip.
set(SYNC_TEST_SOURCES
  ${REPO_ROOT}/src/clippings/ClippingSync.cpp ${REPO_ROOT}/src/sync/SyncRequest.cpp
  ${REPO_ROOT}/src/ClippingStore.cpp ${REPO_ROOT}/lib/Utf8/Utf8.cpp ${REPO_ROOT}/lib/Memory/BuildScratch.cpp)
set(SYNC_TEST_INCLUDES
  ../clipping_sync/stubs ../library_builder/stubs ../clipping_store/stubs ${REPO_ROOT}/src ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/KOReaderSync ${REPO_ROOT}/lib/HttpHeader ${REPO_ROOT}/lib/Serialization ${REPO_ROOT}/lib/Utf8)

foreach(chip C3 S3)
  add_executable(ClippingSync${chip}Test ../clipping_sync/ClippingSyncTest.cpp ${SYNC_TEST_SOURCES})
  target_include_directories(ClippingSync${chip}Test PRIVATE ${SYNC_TEST_INCLUDES})
  target_compile_definitions(ClippingSync${chip}Test PRIVATE CONFIG_IDF_TARGET_ESP32${chip}=1)
endforeach()

add_executable(SyncExtensionsTest SyncExtensionsTest.cpp ${SYNC_TEST_SOURCES}
  ${REPO_ROOT}/src/sync/SyncEngine.cpp ${REPO_ROOT}/src/sync/ReadingSessionLog.cpp)
target_include_directories(SyncExtensionsTest PRIVATE stubs ${SYNC_TEST_INCLUDES})

foreach(target ClippingSyncC3Test ClippingSyncS3Test SyncExtensionsTest)
  target_link_libraries(${target} PRIVATE crosspoint_test_common)
  target_compile_options(${target} PRIVATE -UNDEBUG)
  add_test(NAME ${target} COMMAND ${target})
endforeach()
