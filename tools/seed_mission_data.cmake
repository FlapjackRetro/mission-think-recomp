# Mission updates the staged MISSION.DAT during play. Seed it from the CD
# for a fresh install and preserve the player's copy on subsequent builds.
if(NOT EXISTS "${DESTINATION}")
    file(COPY_FILE "${SOURCE}" "${DESTINATION}")
endif()
