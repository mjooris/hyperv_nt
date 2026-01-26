#
# Hyper-V network driver dialog DLL.
#
add_link_options()
hyperv_add_library(hvnetdlg
  hvnetdlg.c

  hvnetdlg.def
  hvnetdlg.rc
)
