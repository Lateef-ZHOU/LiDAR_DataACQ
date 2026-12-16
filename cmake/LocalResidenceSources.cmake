include_guard(GLOBAL)

set(LIDAR_DEVICE_RESIDENCES_ROOT "" CACHE PATH "Local directory containing device residence checkouts")
set(LIDAR_TASK_RESIDENCES_ROOT "" CACHE PATH "Local directory containing task residence checkouts")

# Set a scoped default, not a cache override. Explicit package paths win.
macro(lidar_default_residence_source variable group checkout)
    if(NOT DEFINED ${variable} OR "${${variable}}" STREQUAL "")
        set(_lidar_residence_root "${LIDAR_${group}_RESIDENCES_ROOT}")
        if(NOT _lidar_residence_root STREQUAL "")
            get_filename_component(_lidar_residence_path "${_lidar_residence_root}/${checkout}"
                ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
            # A partially migrated workspace can still use a flat sibling.
            if(NOT IS_DIRECTORY "${_lidar_residence_path}/include")
                get_filename_component(_lidar_residence_path
                    "${_lidar_residence_root}/../${checkout}"
                    ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
            endif()
            if(IS_DIRECTORY "${_lidar_residence_path}/include")
                set(${variable} "${_lidar_residence_path}")
            endif()
            unset(_lidar_residence_path)
        endif()
        unset(_lidar_residence_root)
    endif()
endmacro()

macro(lidar_default_fetchcontent_residence group checkout)
    string(TOUPPER "${checkout}" _lidar_residence_name)
    lidar_default_residence_source(FETCHCONTENT_SOURCE_DIR_LIDAR_${_lidar_residence_name} ${group} "${checkout}")
    unset(_lidar_residence_name)
endmacro()
