# Splinter Cell: Pandora Tomorrow (original Xbox), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(splinter_cell_pt LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, two folders up inside the SDK's templates, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../..)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XbeRecomp.cmake)

file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/common/*.cpp)

# partitions as xbe_symbols wrote them into the config; no config yet: tools/symbols.bat writes it
function(config_partitions out config)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/${config})
    set(n 8)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/${config})
        file(STRINGS config/${config} line REGEX "^partitions *=")
        string(REGEX MATCH "[0-9]+" n "${line}")
    endif()
    set(${out} ${n} PARENT_SCOPE)
endfunction()

# The disc's three programs start each other: default.xbe is the launcher and front end, Offline.xbe the campaign,
# Online.xbe Versus. Each has its own config and its own sources in src/<name>.
foreach(image "SplinterCellPT default.xbe frontend" "SplinterCellPT_Campaign Offline.xbe campaign"
              "SplinterCellPT_Versus Online.xbe versus")
    separate_arguments(image)
    list(GET image 0 exe)
    list(GET image 1 xbe)
    list(GET image 2 name)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/${name}.toml)
        config_partitions(partitions ${name}.toml)
        add_xbe_image(${exe} ${xbe} ${name}.toml ${partitions} ${name})
    endif()
endforeach()
