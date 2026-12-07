cmake_minimum_required(VERSION 3.25)

project(milestoner LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Sql DBus Svg Test)
qt_standard_project_setup(REQUIRES 6.8)

# Core: plain logic. No Widgets, no SQL.
add_library(milestoner_core STATIC
    src/core/name_check.cpp
    src/core/session_rules.cpp
    src/core/session_timer.cpp
    src/core/time_format.cpp
    src/core/undo_history.cpp
)
target_include_directories(milestoner_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(milestoner_core PUBLIC Qt6::Core)
target_compile_options(milestoner_core PRIVATE -Wall -Wextra -Wpedantic)

# Storage: SQLite access. No Widgets.
add_library(milestoner_storage STATIC
    src/storage/database.cpp
    src/storage/logging.cpp
    src/storage/milestone_times.cpp
    src/storage/milestones.cpp
    src/storage/migrations.cpp
    src/storage/sessions.cpp
    src/storage/templates.cpp
    src/storage/write_result.cpp
)
target_include_directories(milestoner_storage PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(milestoner_storage PUBLIC milestoner_core Qt6::Core Qt6::Sql)
target_compile_options(milestoner_storage PRIVATE -Wall -Wextra -Wpedantic)

# Migrations are compiled in as resources and listed one by one, in order.
qt_add_resources(milestoner_storage "migrations"
    PREFIX "/"
    FILES
        migrations/0001-create-template.sql
        migrations/0002-create-milestone-session-time.sql
)

# User interface: Qt Widgets windows and dialogs. No SQL.
add_library(milestoner_ui STATIC
    src/ui/color_scheme.cpp
    src/ui/color_scheme_source.cpp
    src/ui/confirm.cpp
    src/ui/error_label.cpp
    src/ui/icons.cpp
    src/ui/logging.cpp
    src/ui/main_window.cpp
    src/ui/name_dialog.cpp
    src/ui/portal_color_scheme_source.cpp
    src/ui/row_button.cpp
    src/ui/session_controller.cpp
    src/ui/session_view.cpp
    src/ui/template_editor.cpp
    src/ui/templates_window.cpp
    src/ui/texts.cpp
)
target_include_directories(milestoner_ui PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(milestoner_ui PUBLIC
    milestoner_core milestoner_storage Qt6::Widgets Qt6::DBus)
target_compile_options(milestoner_ui PRIVATE -Wall -Wextra -Wpedantic)

# The project's icon files, compiled in as resources. SVG files are read at run time by
# Qt's SVG icon engine plugin; no target links the Qt SVG library.
qt_add_resources(milestoner_ui "icons"
    PREFIX "/"
    FILES
        resources/icons/trash-svgrepo-com.svg
)

# The application: the composition root only.
add_executable(milestoner src/main.cpp)
target_link_libraries(milestoner PRIVATE milestoner_storage milestoner_ui)
target_compile_options(milestoner PRIVATE -Wall -Wextra -Wpedantic)

# Tests. Every test is registered through this function, so that none can be
# added without its environment.
enable_testing()

function(milestoner_add_test name)   # ARGN: libraries to link
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_definitions(${name} PRIVATE
        MILESTONER_TEST_DATA_DIR="${CMAKE_BINARY_DIR}/test-data")
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
endfunction()

milestoner_add_test(tst_database milestoner_storage)
milestoner_add_test(tst_migrations milestoner_storage)
milestoner_add_test(tst_template_schema milestoner_storage)
milestoner_add_test(tst_main_window milestoner_ui milestoner_storage)
milestoner_add_test(tst_storage_schema milestoner_storage)
milestoner_add_test(tst_name_check milestoner_core)
milestoner_add_test(tst_templates milestoner_storage)
milestoner_add_test(tst_milestones milestoner_storage)
milestoner_add_test(tst_sessions milestoner_storage)
milestoner_add_test(tst_milestone_times milestoner_storage)
milestoner_add_test(tst_time_format milestoner_core)
milestoner_add_test(tst_session_timer milestoner_core)
milestoner_add_test(tst_session_rules milestoner_core)
milestoner_add_test(tst_name_dialog milestoner_ui)
milestoner_add_test(tst_template_editor milestoner_ui)
milestoner_add_test(tst_templates_window milestoner_ui)
milestoner_add_test(tst_session_controller milestoner_ui)
milestoner_add_test(tst_color_scheme milestoner_ui)
