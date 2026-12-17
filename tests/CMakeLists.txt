include(FetchContent)

FetchContent_Declare(
    doctest
    URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(doctest)

add_executable(unit_tests
    test_main.cpp
    test_json.cpp
    test_message_handler.cpp
    test_money.cpp
    test_product_service.cpp
    test_product_actions.cpp
    test_category_service.cpp
    test_category_actions.cpp
    test_supplier_service.cpp
    test_supplier_actions.cpp
    test_stock_movement_service.cpp
    test_stock_movement_actions.cpp
    test_purchase_orders.cpp
    test_authentication_service.cpp
    test_authentication_actions.cpp
    test_password_hasher.cpp
    test_dashboard_actions.cpp
    test_reports.cpp
    test_audit_service.cpp
    test_audit_actions.cpp
    test_system_administration_actions.cpp
    test_system_settings.cpp
    test_user_management.cpp
    test_assignments.cpp
    test_firearm_service.cpp
    test_customer_service.cpp
    test_notifications.cpp
    test_security.cpp
)

# Config tests need the data layer (and thus the MariaDB connector).
if(TARGET data_access)
    target_sources(unit_tests PRIVATE test_database_config.cpp)
    target_link_libraries(unit_tests PRIVATE data_access)
    add_custom_command(TARGET unit_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MARIADB_CPP_DIR}/mariadbcpp.dll"
            "$<TARGET_FILE_DIR:unit_tests>"
    )
endif()

target_link_libraries(unit_tests PRIVATE
    desktop_core
    doctest::doctest
)

add_test(NAME unit_tests COMMAND unit_tests)

# Tests of the MariaDB repositories. They erase data, so they are not part of
# ctest: run tests/integration/run-integration-tests.ps1, which starts a
# throwaway server for them.
add_executable(integration_tests
    integration/test_database_integration.cpp
)
target_link_libraries(integration_tests PRIVATE
    desktop_core
    data_access
    doctest::doctest
)
add_custom_command(TARGET integration_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${MARIADB_CPP_DIR}/mariadbcpp.dll"
        "$<TARGET_FILE_DIR:integration_tests>"
)
