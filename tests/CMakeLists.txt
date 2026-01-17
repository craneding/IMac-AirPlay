# Tests

add_executable(test_crypto test_crypto.cpp)
target_link_libraries(test_crypto PRIVATE imac_airplay_core)

# Add test target
add_test(NAME test_crypto COMMAND test_crypto)
