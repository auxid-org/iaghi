# One page with everything inside, so that a browser can open it without a server. run.py does, and reads the result.
add_executable(iaghi-webgl2-tests main.cpp)
set_target_properties(iaghi-webgl2-tests PROPERTIES CXX_SCAN_FOR_MODULES ON SUFFIX ".html")
target_link_libraries(iaghi-webgl2-tests PRIVATE IAGHI)
target_link_options(iaghi-webgl2-tests PRIVATE 
    -sSINGLE_FILE=1 -sEXIT_RUNTIME=1 "--pre-js=${CMAKE_CURRENT_SOURCE_DIR}/page.js"
    -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web
)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME iaghi-webgl2-tests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py" "$<TARGET_FILE:iaghi-webgl2-tests>")
endif()
