# shelf-agent: the Jarvis assistant daemon (Python 3, asyncio, dbus-next; IDEA.md 7). No build step: the package is
# copied to <libdir>/shelf/agent and started by a small launcher, the systemd user unit or D-Bus activation.
set(SHELF_AGENT_DIR ${KDE_INSTALL_LIBDIR}/shelf/agent)
file(RELATIVE_PATH SHELF_AGENT_REL /${KDE_INSTALL_BINDIR} /${SHELF_AGENT_DIR})
set(SHELF_AGENT_FULL ${CMAKE_INSTALL_PREFIX}/${SHELF_AGENT_DIR})
configure_file(shelf-agent.in ${CMAKE_CURRENT_BINARY_DIR}/shelf-agent @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/shelf-agent DESTINATION ${KDE_INSTALL_BINDIR})
install(DIRECTORY shelf_agent DESTINATION ${SHELF_AGENT_DIR}
        FILES_MATCHING PATTERN "*.py" PATTERN "*.txt" PATTERN "__pycache__" EXCLUDE)
# System Settings > Jarvis shows (and resets to) the daemon's default personality from here
install(FILES shelf_agent/default-personality.txt DESTINATION ${KDE_INSTALL_DATADIR}/shelf/agent)
# D-Bus activation: the shell's first Ask starts the daemon if the unit isn't running (systemd does the starting)
set(SHELF_AGENT_BIN ${CMAKE_INSTALL_PREFIX}/${KDE_INSTALL_BINDIR}/shelf-agent)
configure_file(org.shelf.Agent1.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.Agent1.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.Agent1.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})

if(BUILD_TESTING)
    # Engine, fast path, cap, key, SSE client and the scripted task suite: stdlib only, against the mock API
    add_test(NAME agent-unittests
             COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -p "test_[!d]*.py")
    set_tests_properties(agent-unittests PROPERTIES ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
    # Daemon over a private session bus: needs dbus-next (python-dbus-next, or the dev venv in .venv)
    set(_agent_py "")
    foreach(_py ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/.venv/bin/python)
        if(EXISTS ${_py} AND NOT _agent_py)
            execute_process(COMMAND ${_py} -c "import dbus_next" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
            if(_rc EQUAL 0)
                set(_agent_py ${_py})
            endif()
        endif()
    endforeach()
    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
    if(_agent_py AND DBUS_RUN_SESSION_EXECUTABLE)
        add_test(NAME agent-dbus-e2e COMMAND ${_agent_py} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -p test_dbus_e2e.py)
        set_tests_properties(agent-dbus-e2e PROPERTIES ENVIRONMENT "SHELF_AGENT_REQUIRE_DBUS=1;TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
    else()
        message(STATUS "agent-dbus-e2e skipped: no Python with dbus_next (pacman -S python-dbus-next) or no dbus-run-session")
    endif()
endif()
