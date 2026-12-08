idf_component_register(
    SRCS "${CMAKE_SOURCE_DIR}/src/main.cpp" "${CMAKE_SOURCE_DIR}/src/st7735s.c"
         "${CMAKE_SOURCE_DIR}/src/rick_frames.c"
    INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/src"
    REQUIRES freertos log esp_lcd
)
