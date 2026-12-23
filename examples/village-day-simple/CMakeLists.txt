# The village drawn by the simple renderer: a platform-free core (village.cpp)
# and a PC main that writes pictures. Links the full library or, in a
# STRATA_SIMPLE_ONLY build, strata_simple.
add_executable(strata-village-day-simple main.cpp village.cpp)
if(STRATA_SIMPLE_ONLY)
    target_link_libraries(strata-village-day-simple PRIVATE strata_simple)
else()
    target_link_libraries(strata-village-day-simple PRIVATE strata)
endif()
strata_set_warnings(strata-village-day-simple)
