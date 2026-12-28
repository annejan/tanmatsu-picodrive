# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
idf_component_register(
	SRCS
		"main.c"
		"gamemenu.c"
		"input.c"
		"menu.c"
		"safefile.c"
		"settings.c"
	PRIV_REQUIRES
		esp_app_format
		esp_timer
		fatfs
		nvs_flash
		badge-bsp
		tpk_badge_hid
		tpk_display
		tpk_audio
		tpk_audio_ring
		tpk_sdlog
		tpk_crashlog
		tpk_profiler
		tpk_heartbeat
		tpk_menu
		picodrive
	INCLUDE_DIRS
		"."
)

if(PD_RELEASE)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE PD_RELEASE=1)
endif()
# A test build beside the released app: its own folder on the card
if(PD_TEST)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE PD_TEST=1)
endif()
