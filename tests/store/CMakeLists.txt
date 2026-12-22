engine_add_test(store_tests store store_tests.cpp LIBS engine_store)
# Stage six (BRIEF-S6-01): Create and make_create, the size limits, and lists named by seen_through.
engine_add_test(store_create store create_test.cpp LIBS engine_store)
engine_add_test(store_limits store limits_test.cpp LIBS engine_store)
engine_add_test(store_seen_through store seen_through_test.cpp LIBS engine_store)
# Stage seven (BRIEF-S7-06): a reference may name an action the schema carries.
engine_add_test(store_action_references store action_references_test.cpp LIBS engine_store)
