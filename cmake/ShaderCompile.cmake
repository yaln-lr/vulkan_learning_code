# ---------------------------------------------------------------------------
# add_shader_target(<target> <shader_dir>)
#
# 把指定目录下的 .vert/.frag 用 glslc 编译成 .spv，复制到可执行文件旁边。
# 运行时 demo::shaderPath("triangle.vert.spv") 会去 <exe_dir>/shaders/ 找。
# ---------------------------------------------------------------------------
function(add_shader_target TARGET SHADER_DIR)
    file(GLOB SHADER_FILES
        "${SHADER_DIR}/*.vert"
        "${SHADER_DIR}/*.frag"
        "${SHADER_DIR}/*.comp"
    )

    if(NOT SHADER_FILES)
        message(FATAL_ERROR "add_shader_target: no .vert/.frag found in ${SHADER_DIR}")
    endif()

    set(SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
    set(SPV_FILES)

    foreach(SHADER ${SHADER_FILES})
        get_filename_component(SHADER_NAME "${SHADER}" NAME)
        set(SPV "${SPV_DIR}/${SHADER_NAME}.spv")

        add_custom_command(
            OUTPUT "${SPV}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${SPV_DIR}"
            COMMAND "${GLSLC_EXECUTABLE}" -g "${SHADER}" -o "${SPV}"
            DEPENDS "${SHADER}"
            COMMENT "glslc ${SHADER_NAME}"
            VERBATIM
        )

        list(APPEND SPV_FILES "${SPV}")
    endforeach()

    add_custom_target(${TARGET}_shaders DEPENDS ${SPV_FILES})
    add_dependencies(${TARGET} ${TARGET}_shaders)

    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:${TARGET}>/shaders/${TARGET}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${SPV_FILES}
            "$<TARGET_FILE_DIR:${TARGET}>/shaders/${TARGET}"
        COMMENT "Copy SPIR-V for ${TARGET}"
    )
endfunction()
