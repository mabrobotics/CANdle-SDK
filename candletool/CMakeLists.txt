cmake_minimum_required(VERSION 3.5...3.25)

include(GNUInstallDirs)

message(CMAKE_INSTALL_SYSCONFDIR: ${CMAKE_INSTALL_SYSCONFDIR})

set(CANDLETOOL_VERSION_MAJOR ${CANDLESDK_VERSION_1})
set(CANDLETOOL_VERSION_MINOR ${CANDLESDK_VERSION_2})
set(CANDLETOOL_VERSION_PATCH ${CANDLESDK_VERSION_3})
set(CANDLETOOL_VERSION_TAG ${CANDLESDK_VERSION_TAG})

# CANDLETOOL_VERSION_TAG carries literal quotes (e.g. 'x') so it also works as
# a C char-literal when substituted into the CANDLETOOL_VTAG compile
# definition below. Strip them for uses as a plain string, such as the
# package version string / CPack file name.
string(REPLACE "'" "" CANDLETOOL_VERSION_TAG_STR "${CANDLETOOL_VERSION_TAG}")
set(CANDLETOOL_VERSION_FULL
  "${CANDLETOOL_VERSION_MAJOR}.${CANDLETOOL_VERSION_MINOR}.${CANDLETOOL_VERSION_PATCH}-${CANDLETOOL_VERSION_TAG_STR}"
)

# Platform part of the package file name (CPACK_PACKAGE_FILE_NAME). Also
# compiled in as CANDLETOOL_PACKAGE_SUFFIX so `candletool update` picks the
# release asset built for the same platform as itself.
set(CANDLETOOL_PACKAGE_PLATFORM "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
if(WIN32)
  set(CANDLETOOL_PACKAGE_EXTENSION "exe")
else()
  set(CANDLETOOL_PACKAGE_EXTENSION "deb")
endif()

set(CANDLETOOL_SOURCES
  src/candle_cli.cpp
  src/candletool_cli.cpp
  src/bl2Loader.cpp
  src/bl3Loader.cpp
  src/web_file_module/curl_handler.cpp
  src/web_file_module/flasher.cpp
  src/md_cli.cpp
  src/md_update.cpp
  src/mdco_cli.cpp
  src/mdco_cli.cpp
  src/cfg_map.cpp
  src/eds_selection.cpp
  src/mab_crc.cpp
  src/mabFileParser.cpp
  src/main.cpp
  src/pds_cli.cpp
  src/utilities.cpp
)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

add_executable(candletool ${CANDLETOOL_SOURCES})

target_link_libraries(candletool candle logger)

target_include_directories(
  candletool
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/src/web_file_module
  ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/mINI/src
  ${CMAKE_CURRENT_SOURCE_DIR}/3rd_party/sheredom_json
  ${CMAKE_CURRENT_SOURCE_DIR}/3rd_party/picosha2)

target_compile_options(candletool PRIVATE -g -Wno-unused-parameter -Wno-missing-field-initializers
  -Wswitch-enum)

if(WIN32)
  target_compile_options(candletool PRIVATE -Wa,-mbig-obj)
endif()

if(SUPPRESS_WARN)
  target_compile_options(candletool PRIVATE -w)
endif()

set_target_properties(candletool PROPERTIES OUTPUT_NAME "candletool")

target_compile_definitions(
  candletool
  PRIVATE CANDLETOOL_VMAJOR=${CANDLETOOL_VERSION_MAJOR}
  CANDLETOOL_VMINOR=${CANDLETOOL_VERSION_MINOR}
  CANDLETOOL_VREVISION=${CANDLETOOL_VERSION_PATCH}
  CANDLETOOL_VTAG=${CANDLETOOL_VERSION_TAG}
  CANDLETOOL_VHASH=${CANDLESDK_VERSION_HASH}
  CANDLETOOL_PACKAGE_SUFFIX="-${CANDLETOOL_PACKAGE_PLATFORM}.${CANDLETOOL_PACKAGE_EXTENSION}"
)

# Bundled CLI11 single header first, before any system-wide copy (e.g. Homebrew) that may be older
target_include_directories(candletool BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/3rd_party/CLI11)

# add_unit_test_executable(pds_cli_test tests/pds_cli_test.cpp)
# target_include_directories(pds_cli_test PRIVATE include)
# target_link_libraries(pds_cli_test PRIVATE CLI11 shared_data) target_
add_custom_command(
  TARGET candletool
  POST_BUILD
  COMMAND
  ${CMAKE_COMMAND} -E copy_directory
  ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/
  ${CMAKE_CURRENT_BINARY_DIR}/
  COMMENT "Copying configs...")

set(CANDLETOOL_CPACK_COMPONENTS candletool _configs)

install(
  FILES ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.txt
        ${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.txt
  DESTINATION share/doc/candletool
  COMPONENT candletool)

if(WIN32)
  # Shared with mdgui; see tools/README.md
  set(CANDLESDK_WIN_DRIVER ${CMAKE_CURRENT_SOURCE_DIR}/../tools/candlesdk-win-driver.exe)

  add_executable(candle-win-driver IMPORTED)
  set_property(TARGET candle-win-driver PROPERTY IMPORTED_LOCATION
    "${CANDLESDK_WIN_DRIVER}")

  install(PROGRAMS ${CANDLESDK_WIN_DRIVER} TYPE BIN)
  install(TARGETS candletool RUNTIME COMPONENT candletool)

  install(
    DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/motors
    DESTINATION "${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    COMPONENT _configs)

  install(
    DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/eds
    DESTINATION "${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    COMPONENT _eds)
  list(APPEND CANDLETOOL_CPACK_COMPONENTS _eds)

  install(
    FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/candletool.ini
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/candletoolco.ini
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/md_config_schema.ini
    DESTINATION "${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ GROUP_WRITE WORLD_READ
    WORLD_WRITE
    COMPONENT _configs)
  target_link_libraries(
    candletool
    -static
    candle
    -static-libstdc++
    -static-libgcc
    -static
    logger)
elseif(UNIX)
  install(TARGETS candletool RUNTIME COMPONENT candletool)

  install(
    DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/motors
    DESTINATION "/${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    COMPONENT _configs)

  install(
    DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/eds
    DESTINATION "/${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    COMPONENT _configs)

  set(BASH_COMPLETION_DIR "share/bash-completion/completions")

  install(
    FILES "tools/candletool-completion.bash"
    DESTINATION ${BASH_COMPLETION_DIR}
    RENAME "candletool"
    COMPONENT candletool
  )

  install(
    FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/candletool.ini
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/candletoolco.ini
    ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/candletool/config/md_config_schema.ini
    DESTINATION "/${CMAKE_INSTALL_SYSCONFDIR}/candletool/config"
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ GROUP_WRITE WORLD_READ
    WORLD_WRITE
    COMPONENT _configs)

  if(NOT APPLE)
    install(
      FILES
      ${CMAKE_CURRENT_SOURCE_DIR}/template_package/etc/udev/rules.d/99-candletool.rules
      DESTINATION "/${CMAKE_INSTALL_SYSCONFDIR}/udev/rules.d/"
      COMPONENT rules)
    list(APPEND CANDLETOOL_CPACK_COMPONENTS rules)
  endif()

  install(
    FILES
    "${PROJECT_SOURCE_DIR}/template_package/etc/candletool/config/candletool.ini"
    "${PROJECT_SOURCE_DIR}/template_package/etc/candletool/config/candletoolco.ini"
    DESTINATION "/etc/candletool/"
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ GROUP_WRITE WORLD_READ
    WORLD_WRITE
    EXCLUDE_FROM_ALL)
  add_custom_target(install_rules
    COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_BINARY_DIR}" --component rules)
else()
  message(FATAL_ERROR "System not unix nor windows, can not compile!")
  message()
endif()

if(MAKE_TESTS)
  enable_testing()
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CPackConfig.cmake)
