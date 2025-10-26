cmake_minimum_required(VERSION 3.20)

# Политика, чтобы корректно работал Boost_ROOT и убрать ворнинг про *_ROOT
cmake_policy(SET CMP0144 NEW)

# --- Агрессивная очистка окружения ДО project(), чтобы не залетели флаги в детекцию компилятора ---
# (Если тебе надо оставить какие-то кастомные флаги — задай их позже вручную)
set(ENV{CFLAGS}    "")
set(ENV{CXXFLAGS}  "")
set(ENV{CPPFLAGS}  "")

project(websocket_server VERSION 0.1.0 LANGUAGES CXX)

# --- Базовые настройки C++ ---
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

message(STATUS "Host processor: ${CMAKE_HOST_SYSTEM_PROCESSOR}")
message(STATUS "Target processor: ${CMAKE_SYSTEM_PROCESSOR}")

# --- Макросы для зачистки ARM-флагов из строк и списков ---
function(_strip_from_string IN_STR OUT_VAR)
  # Удаляем -mfpu=..., -mfloat-abi=..., -march=arm..., -mcpu=cortex-...
  string(REGEX REPLACE "(-mfpu=[^ ]+)|(-mfloat-abi=[^ ]+)|(-march=arm[^ ]*)|(-mcpu=cortex-[^ ]*)" "" __clean "${IN_STR}")
  # Схлопываем лишние пробелы
  string(REGEX REPLACE "[ ]+" " " __clean "${__clean}")
  string(STRIP "${__clean}" __clean)
  set(${OUT_VAR} "${__clean}" PARENT_SCOPE)
endfunction()

function(_strip_list OUT_VAR)
  set(result "")
  foreach(it IN LISTS ARGN)
    if(it MATCHES "^-mfpu=" OR it MATCHES "^-mfloat-abi=" OR it MATCHES "^-march=arm" OR it MATCHES "^-mcpu=cortex-")
      # skip
    else()
      list(APPEND result "${it}")
    endif()
  endforeach()
  set(${OUT_VAR} "${result}" PARENT_SCOPE)
endfunction()

# --- Чистим все C/С++ флаги на уровне переменных CMake (если что-то попало из кэша) ---
foreach(flag_var
  CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_C_FLAGS_MINSIZEREL
  CMAKE_CXX_FLAGS CMAKE_CXX_FLAGS_DEBUG CMAKE_CXX_FLAGS_RELEASE CMAKE_CXX_FLAGS_RELWITHDEBINFO CMAKE_CXX_FLAGS_MINSIZEREL
)
  if(DEFINED ${flag_var})
    _strip_from_string("${${flag_var}}" _cleaned)
    if(NOT "${_cleaned}" STREQUAL "${${flag_var}}")
      message(STATUS "Stripping ARM flags from ${flag_var}: '${${flag_var}}' -> '${_cleaned}'")
      set(${flag_var} "${_cleaned}" CACHE STRING "" FORCE)
    endif()
  endif()
endforeach()

# --- Зависимости ---
find_package(Threads REQUIRED)

# При необходимости укажи -DBoost_ROOT=...; минимальная версия — 1.74
set(_BOOST_MIN 1.74)
find_package(Boost ${_BOOST_MIN} REQUIRED COMPONENTS system filesystem thread chrono atomic)

# --- Источники ---
option(STRICT_FILELIST "Use explicit file list instead of glob" OFF)

if(STRICT_FILELIST)
  set(SRC
    src/main.cpp
    src/WebSocketServer.cpp
    src/RequestHandler.cpp
    src/SettingsStorage.cpp
    src/FTPClient.cpp
    src/CertificateManager.cpp
    src/Dot1xConfigurator.cpp
    src/handlers/NetworkSettingsHandler.cpp
    src/handlers/GatewaySettingsHandler.cpp
    src/handlers/Dot1xStatusHandler.cpp
    src/handlers/Dot1xDisableHandler.cpp
    src/handlers/SystemRebootHandler.cpp
    src/handlers/RS232SettingsHandler.cpp   # оставь/убери по факту наличия файла
  )
else()
  file(GLOB_RECURSE SRC CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
       "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cxx"
       "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc")
endif()

if(NOT SRC)
  message(FATAL_ERROR "No source files were found in ${CMAKE_CURRENT_SOURCE_DIR}/src.")
endif()

add_executable(websocket_server ${SRC})

target_include_directories(websocket_server
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${Boost_INCLUDE_DIRS}
)

# Варнинги для GCC/Clang
target_compile_options(websocket_server PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wconversion -Wno-psabi>
)

target_link_libraries(websocket_server PRIVATE
  Threads::Threads
  Boost::system Boost::filesystem Boost::thread Boost::chrono Boost::atomic
)

# Линковка с rt и dl на Linux при наличии
if(UNIX AND NOT APPLE)
  find_library(LIBRT rt)
  if(LIBRT)
    target_link_libraries(websocket_server PRIVATE ${LIBRT})
  endif()
  find_library(LIBDL dl)
  if(LIBDL)
    target_link_libraries(websocket_server PRIVATE ${LIBDL})
  endif()
endif()

# --- Последний рубеж обороны: чистим COMPILE_OPTIONS у всех целей (если подкаталоги что-то навешали) ---
get_property(_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(tgt IN LISTS _all_targets)
  get_target_property(_opts ${tgt} COMPILE_OPTIONS)
  if(_opts)
    _strip_list(_clean_opts ${_opts})
    if(NOT "${_opts}" STREQUAL "${_clean_opts}")
      message(STATUS "Stripping ARM flags from target '${tgt}' COMPILE_OPTIONS")
      set_property(TARGET ${tgt} PROPERTY COMPILE_OPTIONS "${_clean_opts}")
    endif()
  endif()
endforeach()

# Установка бинаря (опционально)
include(GNUInstallDirs)
install(TARGETS websocket_server RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Резюме
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Boost include dir: ${Boost_INCLUDE_DIRS}")
