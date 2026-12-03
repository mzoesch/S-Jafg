# Copyright mzoesch. All rights reserved.

function(retrieve_file_content p_file_path p_found p_content)
    if(NOT EXISTS "${p_file_path}")
        set(${p_found} FALSE PARENT_SCOPE)
        set(${p_content} "" PARENT_SCOPE)
        return()
    endif()

    file(READ "${p_file_path}" _file_content)
    string(STRIP "${_file_content}" _stripped_content)

    set(${p_found} TRUE PARENT_SCOPE)

    if(NOT _stripped_content)
        set(${p_content} "" PARENT_SCOPE)
    else()
        set(${p_content} "${_stripped_content}" PARENT_SCOPE)
    endif()
endfunction()

function(retrieve_file_content_no_fail p_file_path p_content)
    retrieve_file_content("${p_file_path}" _found _content)
    if(NOT _found)
        message(FATAL_ERROR "[${p_file_path}]: No such file.")
    endif()
    set(${p_content} "${_content}" PARENT_SCOPE)
endfunction()

function(UpdateSubmodules)
    if(NOT EXISTS "${JAFG_ENGINE_ROOT}/.git")
        return()
    endif()
    if(NOT EXISTS "${JAFG_ENGINE_ROOT}/.gitmodules")
        return()
    endif()

    execute_process(
        COMMAND             git submodule update --init --recursive
        WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
        OUTPUT_VARIABLE     stdout
        ERROR_VARIABLE      stderr
        RESULT_VARIABLE     result
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )

    if(stdout AND NOT stdout STREQUAL "")
        message(STATUS "Git submodule fetcher stdout:\n${stdout}")
    endif()
    if(stderr AND NOT stderr STREQUAL "")
        message(STATUS "Git submodule fetcher stderr:\n${stderr}")
    endif()

    if(result)
        message(WARNING "Git submodule fetcher quit with exit code [${result}].")
    else()
        message(STATUS "Git submodule fetcher quit with exit code [${result}].")
    endif()
endfunction()

function(DisableAllWarningsForTarget target_name)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target_name} PRIVATE
            -w              # Suppress all warnings
            )
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        target_compile_options(${target_name} PRIVATE
            /w              # Suppress all warnings
            )
    else()
        message(FATAL_ERROR "Missing implementation for CMAKE_CXX_COMPILER_ID [${CMAKE_CXX_COMPILER_ID}].")
    endif()
endfunction()

function(SanitizeThisBuildGlobally)
    message(STATUS "Enabling sanitizers for the current build.")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        add_compile_options(
            -fsanitize=address                  # address:                 Detects use-after-free, heap buffer overflows, etc.
            -fsanitize=undefined                # undefined:               Detects undefined behavior, like null deref, signed int overflow, etc.
            -fsanitize=leak                     # leak:                    Detects memory leaks.
            -fsanitize=signed-integer-overflow  # signed-integer-overflow: Detects signed integer overflows.
            -fsanitize=integer                  # integer:                 Detects integer overflows, division by zero, etc.
            -fno-omit-frame-pointer             # Keeps frame pointers for better stack traces.
            -fstack-protector-strong            # Adds stack canaries to detect buffer overflows.
            -ftrivial-auto-var-init=pattern     # Fill uninitialized local variables with a pattern.
            )
        add_link_options(
            -fsanitize=address      # @see add_compile_options above.
            -fsanitize=undefined
            -fsanitize=leak
            -fsanitize=signed-integer-overflow
            -fsanitize=integer
            )
    else()
        message(FATAL_ERROR "Missing implementation for CMAKE_CXX_COMPILER_ID [${CMAKE_CXX_COMPILER_ID}].")
    endif()
endfunction()

function(HardenThisBuildGlobally)
    message(STATUS "Enabling hardening flags for the current build.")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        add_link_options(
            -Wl,-z,relro,-z,now,-z,noexecstack  # relro:       Enable RELRO (Read-Only Relocations) and NX (No eXecute) stack.
            # now:         Make the RELRO section read-only immediately after loading.
            # noexecstack: Mark the stack as non-executable.
            )
    else()
        message(FATAL_ERROR "Missing implementation for CMAKE_CXX_COMPILER_ID [${CMAKE_CXX_COMPILER_ID}].")
    endif()
endfunction()

#
# An option, that, if not defined in CMake, will be automatically resolved in C++ code to a default value
# based of the target platform, target type and target configuration.
#
macro(unspecified_flag
    flag_name
    flag_description
    )
    if(NOT DEFINED CACHE{${flag_name}})
        set(
            ${flag_name}
            "Unspecified"
            CACHE STRING
            "${flag_description}"
            )
    endif()
    set_property(CACHE ${flag_name} PROPERTY STRINGS "Unspecified" "1" "0")
endmacro()
macro(unspecified_preference var_name var_description)
    if(NOT DEFINED CACHE{${var_name}})
        set(
            ${var_name}
            "Unspecified"
            CACHE STRING
            "${var_description}"
            )
    endif()
endmacro()

function(jafg_hint_debug_symbols p_debug_symbols)
    set(${p_debug_symbols} FALSE PARENT_SCOPE)
    if(JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEBUG)
        set(${p_debug_symbols} TRUE PARENT_SCOPE)
    elseif(JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEVELOPMENT)
        set(${p_debug_symbols} TRUE PARENT_SCOPE)
    elseif(JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_SHIPPING)
        if(JAFG_DO_DEBUG_SYMBOLS_IN_SHIPPING)
            set(${p_debug_symbols} TRUE PARENT_SCOPE)
        endif()
    else()
        message(FATAL_ERROR "Unknown JAFG_TARGET_CONFIG [${JAFG_TARGET_CONFIG}].")
    endif()
endfunction()

#
# Downloads p_url to p_file through p_part and checks that the result hashes to p_hash. p_part must be on the same
# file system as p_file, so that the final rename is atomic and an interrupted download never leaves a broken file.
# p_result is OK, UNAVAILABLE (the server did not deliver it; p_detail says why) or CORRUPT (the content does not
# match p_hash).
#
function(_jafg_lfs_download p_url p_hash p_part p_file p_result p_detail)
    message(STATUS "Downloading [${p_url}] to [${p_file}] ...")
    file(DOWNLOAD "${p_url}" "${p_part}" SHOW_PROGRESS STATUS _status LOG _log)
    list(GET _status 0 _code)
    if(NOT _code EQUAL 0)
        file(REMOVE "${p_part}")
        list(GET _status 1 _detail)
        string(REGEX MATCHALL "HTTP/[0-9.]+ [0-9]+" _responses "${_log}")
        if(_responses)
            list(GET _responses -1 _response)
            string(REGEX REPLACE "^HTTP/[0-9.]+ " "HTTP " _detail "${_response}")
        endif()
        set(${p_result} "UNAVAILABLE" PARENT_SCOPE)
        set(${p_detail} "${_detail}" PARENT_SCOPE)
        return()
    endif()
    file(SHA256 "${p_part}" _hash)
    if(NOT _hash STREQUAL p_hash)
        file(REMOVE "${p_part}")
        set(${p_result} "CORRUPT" PARENT_SCOPE)
        set(${p_detail} "its content hashes to [${_hash}]" PARENT_SCOPE)
        return()
    endif()
    get_filename_component(_dir "${p_file}" DIRECTORY)
    file(MAKE_DIRECTORY "${_dir}")
    file(RENAME "${p_part}" "${p_file}")
    set(${p_result} "OK" PARENT_SCOPE)
    set(${p_detail} "" PARENT_SCOPE)
endfunction()

#
# Whether the remote object store has p_url. Fetches a single byte.
#
function(_jafg_lfs_remote_has p_url p_out)
    file(DOWNLOAD "${p_url}" STATUS _status RANGE_START 0 RANGE_END 0 TIMEOUT 15)
    list(GET _status 0 _code)
    if(_code EQUAL 0)
        set(${p_out} TRUE PARENT_SCOPE)
    else()
        set(${p_out} FALSE PARENT_SCOPE)
    endif()
endfunction()

#
# Syncs the content files listed in <p_local_content_root>/.lfs with a remote object store. See
# Documentation/ContentFiles.md.
#
# Each .lfs entry is "<sha256>  <relative path>" (the sha256sum format). The content of an entry is served at
# <p_remote_content_server>/objects/<sha256>. Objects are named by their hash and never change, so the committed .lfs
# file pins the exact content of every commit and no remote manifest is needed. The server may prune objects that no
# recent commit references (Programs/Lfs.sh prune).
#
# <p_local_content_root>/.lfs.state remembers the sha256, size and mtime each file had when this function last saw it,
# and whether this function downloaded that content ("remote") or found it on disk ("local"). A file whose size and
# mtime still match is not read again (the quick check rsync uses), so a configure with up-to-date content only stats
# each file and makes no network request.
#
# A local file that differs from .lfs is replaced if this function downloaded its content, or if that content is still
# on the server. Anything else (an asset being edited, or one tracked but not pushed yet) is kept and reported.
# JAFG_FORCE_CONTENT_UPDATE rehashes every file instead of trusting .lfs.state, and replaces every file that differs.
#
# If the server does not deliver an entry (pruned, not pushed yet, or offline), the local file is kept as it is and
# reported. Only a file without any local version, or a download whose content does not match its hash, fails the
# configure step.
#
function(HandleContentDependencies
    p_local_content_root        # The local target content dir; e.g.: Plugins/MyPlugin/Content
    p_remote_content_server     # The remote content server URL; e.g.: https://myserver.com/myplugin
    )
    set(_lfs_file "${p_local_content_root}/.lfs")
    set(_state_file "${p_local_content_root}/.lfs.state")
    set(_part_file "${p_local_content_root}/.lfs.part")
    string(REGEX REPLACE "/+$" "" _objects_url "${p_remote_content_server}")
    set(_objects_url "${_objects_url}/objects")

    if(NOT EXISTS "${_lfs_file}")
        message(FATAL_ERROR "[${_lfs_file}]: No such file.")
    endif()
    # A pull or checkout that changes the .lfs file reruns the configure step, and with it this sync.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_lfs_file}")

    set(_force FALSE)
    if(DEFINED ENV{JAFG_FORCE_CONTENT_UPDATE})
        set(_force TRUE)
    endif()

    # _lfs_state:<path> = <sha256>;<size>;<mtime>;<remote|local>
    if(EXISTS "${_state_file}")
        file(STRINGS "${_state_file}" _state_lines)
        foreach(_line IN LISTS _state_lines)
            if(_line MATCHES "^([0-9a-f]+) ([0-9]+) ([0-9.]+) (remote|local) (.+)$")
                set("_lfs_state:${CMAKE_MATCH_5}" "${CMAKE_MATCH_1};${CMAKE_MATCH_2};${CMAKE_MATCH_3};${CMAKE_MATCH_4}")
            endif()
        endforeach()
    endif()

    set(_new_state "")
    set(_num_entries 0)
    set(_num_downloaded 0)
    set(_num_kept 0)
    set(_num_unavailable 0)
    file(STRINGS "${_lfs_file}" _lfs_lines)
    foreach(_line IN LISTS _lfs_lines)
        if(_line MATCHES "^[ \t]*(#.*)?$") # Empty line or comment.
            continue()
        endif()
        set(_hash "")
        set(_path "${_line}")
        if(_line MATCHES "^([0-9a-f]+)[ \t]+(.+)$")
            set(_hash "${CMAKE_MATCH_1}")
            set(_path "${CMAKE_MATCH_2}")
            string(LENGTH "${_hash}" _hash_length)
            if(NOT _hash_length EQUAL 64)
                message(FATAL_ERROR "[${_lfs_file}]: Invalid sha256 in line [${_line}].")
            endif()
        endif()
        if((NOT _path MATCHES "^[A-Za-z0-9/.,_-]+$") OR (_path MATCHES "^/") OR (_path MATCHES "(^|/)\\.\\.(/|$)"))
            message(FATAL_ERROR "[${_lfs_file}]: Invalid line [${_line}]. Paths are relative to the content dir, may not contain [..] and must fully match [A-Za-z0-9/.,_-]+.")
        endif()
        math(EXPR _num_entries "${_num_entries} + 1")
        set(_file "${p_local_content_root}/${_path}")

        if(_hash STREQUAL "")
            if(NOT EXISTS "${_file}")
                message(SEND_ERROR "[${_file}]: No such file, and [${_lfs_file}] has no hash to download it by.")
            else()
                message(WARNING "[${_file}]: Has no hash in [${_lfs_file}] yet. Run: Programs/Lfs.sh track ${p_local_content_root}")
            endif()
            continue()
        endif()

        set(_exists FALSE)
        set(_local_hash "")
        set(_origin "local")
        if(EXISTS "${_file}")
            set(_exists TRUE)
            file(SIZE "${_file}" _size)
            file(TIMESTAMP "${_file}" _mtime "%s.%f" UTC)
            set(_state_key "_lfs_state:${_path}")
            set(_state_hash "")
            set(_state_origin "")
            if(DEFINED "${_state_key}")
                set(_state "${${_state_key}}")
                list(GET _state 0 _state_hash)
                list(GET _state 1 _state_size)
                list(GET _state 2 _state_mtime)
                list(GET _state 3 _state_origin)
                if((NOT _force) AND (_state_size STREQUAL _size) AND (_state_mtime STREQUAL _mtime))
                    set(_local_hash "${_state_hash}")
                endif()
            endif()
            if(_local_hash STREQUAL "")
                file(SHA256 "${_file}" _local_hash)
            endif()
            # Still the content this sync downloaded; touching the file does not change that.
            if((_state_origin STREQUAL "remote") AND (_state_hash STREQUAL _local_hash))
                set(_origin "remote")
            endif()
            if(_local_hash STREQUAL _hash)
                string(APPEND _new_state "${_hash} ${_size} ${_mtime} ${_origin} ${_path}\n")
                continue()
            endif()

            # Replace the file only if nothing is lost by it.
            set(_replace "${_force}")
            if((NOT _replace) AND ((_origin STREQUAL "remote") OR (_size EQUAL 0)))
                set(_replace TRUE)
            endif()
            if(NOT _replace)
                _jafg_lfs_remote_has("${_objects_url}/${_local_hash}" _replace)
            endif()
            if(NOT _replace)
                message(WARNING
                    "[${_file}]: Differs from [${_lfs_file}] and its content is not on the server, so it is kept. "
                    "Record it with: Programs/Lfs.sh track ${p_local_content_root} (then push), "
                    "or discard it with: JAFG_FORCE_CONTENT_UPDATE=1"
                    )
                string(APPEND _new_state "${_local_hash} ${_size} ${_mtime} ${_origin} ${_path}\n")
                math(EXPR _num_kept "${_num_kept} + 1")
                continue()
            endif()
        endif()

        _jafg_lfs_download("${_objects_url}/${_hash}" "${_hash}" "${_part_file}" "${_file}" _result _detail)
        if(_result STREQUAL "OK")
            file(SIZE "${_file}" _size)
            file(TIMESTAMP "${_file}" _mtime "%s.%f" UTC)
            string(APPEND _new_state "${_hash} ${_size} ${_mtime} remote ${_path}\n")
            math(EXPR _num_downloaded "${_num_downloaded} + 1")
        elseif(_result STREQUAL "CORRUPT")
            message(SEND_ERROR "[${_file}]: Downloaded [${_objects_url}/${_hash}] but ${_detail}. The object on the server is broken; push it again.")
            if(_exists)
                string(APPEND _new_state "${_local_hash} ${_size} ${_mtime} ${_origin} ${_path}\n")
            endif()
        elseif(_exists)
            message(WARNING
                "[${_file}]: The server did not deliver the version [${_lfs_file}] lists (${_detail}), so the local "
                "version is kept. The object was pruned, not pushed yet, or the server is unreachable."
                )
            string(APPEND _new_state "${_local_hash} ${_size} ${_mtime} ${_origin} ${_path}\n")
            math(EXPR _num_unavailable "${_num_unavailable} + 1")
        else()
            message(SEND_ERROR
                "[${_file}]: No such file, and the server did not deliver it (${_detail}). The object was pruned, "
                "not pushed yet, or the server is unreachable. To configure anyway, skip this content with its "
                "*_SKIP_CONTENT_INITIALIZATION option."
                )
            math(EXPR _num_unavailable "${_num_unavailable} + 1")
        endif()
    endforeach()

    file(WRITE "${_state_file}.tmp" "${_new_state}")
    file(RENAME "${_state_file}.tmp" "${_state_file}")
    message(STATUS "[${_lfs_file}]: ${_num_entries} entries, ${_num_downloaded} downloaded, ${_num_kept} kept with local changes, ${_num_unavailable} not on the server.")
endfunction()
