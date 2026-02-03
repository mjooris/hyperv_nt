#
# Hyper-V NT4 display driver.
#
hyperv_add_nt4_display_driver(hvdispd4
  debug.c
  hvdispd.c
  palette.c
  pointer.c
  screen.c

  hvdispd4.rc
)

#
# Hyper-V NT3.x display driver.
#
hyperv_add_nt3_display_driver(hvdispd3
  debug.c
  hvdispd.c
  palette.c
  pointer.c
  screen.c

  hvdispd3.rc
  hvdispd3.def
)
