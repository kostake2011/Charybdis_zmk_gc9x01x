if(TARGET app)
  # behavior_rgb_local removed — no RGB underglow on this build
  # Reboot instead of halting on fatal errors (anti-freeze, from upstream)
  target_sources(app PRIVATE src/fatal_reboot.c)
endif()
target_sources_ifdef(CONFIG_DONGLE_ROUND_SCREEN app PRIVATE src/status_screen.c)
