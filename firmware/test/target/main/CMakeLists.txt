# On-device unit tests for the hardware-free firmware modules.
set(app_main_dir "${CMAKE_CURRENT_LIST_DIR}/../../../main")
file(GLOB test_srcs "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
idf_component_register(
    SRCS ${test_srcs}
         "${app_main_dir}/bme280_comp.cpp"
         "${app_main_dir}/filter.cpp"
         "${app_main_dir}/sample_buf.cpp"
         "${app_main_dir}/sched.cpp"
         "${app_main_dir}/payload.cpp"
         "${app_main_dir}/settings_validate.cpp"
         "${app_main_dir}/ota_check.cpp"
    INCLUDE_DIRS "." "${app_main_dir}"
    REQUIRES unity
    WHOLE_ARCHIVE)  # keep TEST_CASE objects: nothing references them
