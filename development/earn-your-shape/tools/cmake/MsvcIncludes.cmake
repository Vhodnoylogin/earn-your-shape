# cl.exe may emit UTF-8 while CMake's codepage conversion assumes OEM.
# Ninja matches raw bytes. A wrong prefix silently drops header dependencies.
function(lp_msvc_include_prefix)
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/lp-includes")
    file(MAKE_DIRECTORY "${dir}")
    file(WRITE "${dir}/lp_probe.h" "// include tracking probe\n")
    file(WRITE "${dir}/lp_probe.cpp" "#include \"lp_probe.h\"\n")
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /nologo /Zs /showIncludes lp_probe.cpp
        WORKING_DIRECTORY "${dir}" ENCODING NONE
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(status EQUAL 0 AND output MATCHES "([^\r\n]+)[A-Za-z]:[\\\\/][^\r\n]*lp_probe[.]h")
        set(raw "${CMAKE_MATCH_1}")
        if(NOT raw STREQUAL CMAKE_CL_SHOWINCLUDES_PREFIX)
            message(STATUS "Using MSVC's raw /showIncludes prefix for Ninja")
            set(CMAKE_CL_SHOWINCLUDES_PREFIX "${raw}" PARENT_SCOPE)
            set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "${raw}" PARENT_SCOPE)
        endif()
    else()
        message(WARNING "Could not verify MSVC include tracking. Use a fresh build after header changes.")
    endif()
endfunction()
lp_msvc_include_prefix()
