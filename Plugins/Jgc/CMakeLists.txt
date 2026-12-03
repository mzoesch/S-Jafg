# Copyright mzoesch. All rights reserved.

include_guard(_guard)
if(_guard)
    set(this_plugin_identifier "JafgGameplayCore")
    set(this_plugin_friendly_name "Jafg Gameplay Core")
    set(this_plugin_author "mzoesch")
    set(this_plugin_supports_dyn_unload false)
    set(this_plugin_has_content true)

    jafg_add_module(JAFG_MODULE_TYPE_PLUGIN)
    jafg_add_dependency("Engine" "public")

    message(STATUS "Including jgc content...")
    option(JGC_SKIP_CONTENT_INITIALIZATION "Whether to not check for content lfs integrity and download content. Default [Off]." OFF)
    message(STATUS "JGC_SKIP_CONTENT_INITIALIZATION: ${JGC_SKIP_CONTENT_INITIALIZATION}")
    if(NOT JGC_SKIP_CONTENT_INITIALIZATION)
        set(JGC_CONTENT_DIR "${CMAKE_CURRENT_LIST_DIR}/Content" CACHE STRING "Local content directory for Jgc.")
        set(JGC_CONTENT_SERVER "https://api.zoeschinger.com/get-jgc-content" CACHE STRING "Remote content server for Jgc content files. Serves <url>/objects/<sha256>.")
        message(STATUS "JGC_CONTENT_DIR: ${JGC_CONTENT_DIR}")
        message(STATUS "JGC_CONTENT_SERVER: ${JGC_CONTENT_SERVER}")
        HandleContentDependencies(
            "${JGC_CONTENT_DIR}"
            "${JGC_CONTENT_SERVER}"
            )
    endif()

    # Convenience target to build the runtime and the plugin together.
    add_custom_target(JgcRuntime DEPENDS Runtime Jgc)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT "JgcRuntime")
endif()
