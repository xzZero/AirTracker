file(GLOB app_srcs "${CMAKE_CURRENT_LIST_DIR}/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/*.c")

# Credentials come from firmware/config.json (gitignored). It is copied into the
# build dir on every build (only rewritten when it changed); without it "{}" is
# embedded and the node starts the setup portal.
idf_build_get_property(project_dir PROJECT_DIR)
set(config_src "${project_dir}/config.json")
set(config_out "${CMAKE_CURRENT_BINARY_DIR}/config.json")
if(NOT EXISTS "${config_out}")
    file(WRITE "${config_out}" "{}")
endif()

idf_component_register(
    SRCS ${app_srcs}
    INCLUDE_DIRS "."
    EMBED_TXTFILES "portal.html" "${config_out}"
    REQUIRES driver esp_wifi esp_netif esp_event esp_http_client esp_http_server
             esp-tls app_update nvs_flash json esp_timer mbedtls esp_pm esp_hw_support
             freertos lwip esp_app_format)

add_custom_target(airtracker_config ALL
    COMMAND ${CMAKE_COMMAND} -DSRC=${config_src} -DOUT=${config_out}
            -P "${CMAKE_CURRENT_LIST_DIR}/copy_config.cmake"
    BYPRODUCTS "${config_out}"
    VERBATIM)
add_dependencies(${COMPONENT_LIB} airtracker_config)
