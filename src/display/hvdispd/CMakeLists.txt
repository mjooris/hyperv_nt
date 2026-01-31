#
# Hyper-V NT4 display driver.
#
hyperv_add_nt4_display_driver(hvdispd
  debug.c
  hvdispd.c
  palette.c
  pointer.c
  screen.c

  hvdispd.rc
)
