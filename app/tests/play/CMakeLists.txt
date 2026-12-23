# The tests of the Play screen (BRIEF-AP1-04).

# app_story: the story as it is drawn, from entries that the test makes.
app_add_test(app_story SOURCES story_test.cpp LINK app_screens)

# app_play: the whole screen, with a session on app_fake_engine (session/fake_engine.cpp says
# how it is given its script).
app_add_test(app_play SOURCES play_test.cpp LINK app_screens)
add_dependencies(app_play app_fake_engine)
set_property(TEST app_play APPEND PROPERTY
             ENVIRONMENT "APP_FAKE_ENGINE=$<TARGET_FILE:app_fake_engine>")
