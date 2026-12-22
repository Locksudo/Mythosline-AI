engine_add_test(save_format save format_tests.cpp LIBS engine_save)
engine_add_test(save_writer save writer_tests.cpp LIBS engine_save)
# Stage six (BRIEF-S6-02): format 3, and the create operation's line in the log.
engine_add_test(save_format_three save format_three_tests.cpp LIBS engine_save)
engine_add_test(save_create_record save create_record_tests.cpp LIBS engine_save engine_store)
# BRIEF-S6-04: a player line's turn number.
engine_add_test(save_turn_field save turn_field_tests.cpp LIBS engine_save)
# BRIEF-S6-09: the records for the turn, sessions and corrections, two snapshots, and held lines.
engine_add_test(save_stage_six_records save stage_six_records_tests.cpp LIBS engine_save)
engine_add_test(save_two_snapshots save two_snapshots_tests.cpp LIBS engine_save)
engine_add_test(save_held_lines save held_lines_tests.cpp LIBS engine_save)
# BRIEF-S7-04: format 4, saves in other formats, the files' starting values, the lock, a save read
# while another program writes it, and the kept text of a snapshot. save_lock and
# save_read_while_written start their own executable again as a second process (child.hpp).
engine_add_test(save_format_four save format_four_tests.cpp LIBS engine_save)
engine_add_test(save_other_formats save other_formats_tests.cpp LIBS engine_save)
engine_add_test(save_start_snapshot save start_snapshot_tests.cpp LIBS engine_save)
engine_add_test(save_lock save lock_tests.cpp LIBS engine_save)
engine_add_test(save_read_while_written save read_while_written_tests.cpp LIBS engine_save)
engine_add_test(save_snapshot_text save snapshot_text_tests.cpp LIBS engine_save engine_dice)
# BRIEF-S7-09: which lines of a log a rewrite or a turn put back undid, and the snapshot that stands.
engine_add_test(save_undone_lines save undone_lines_tests.cpp LIBS engine_save)

# Each test executable makes its temporary directories under its own folder of the build tree.
foreach(test save_format save_writer save_format_three save_create_record save_turn_field
             save_stage_six_records save_two_snapshots save_held_lines save_format_four
             save_other_formats save_start_snapshot save_lock save_read_while_written
             save_snapshot_text save_undone_lines)
    target_compile_definitions(${test} PRIVATE
        SAVE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()
