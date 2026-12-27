WCT-LCS shared volume folder
  repo\index.txt + *.deb : offline Linux software repository (wct-pkg install NAME)
  apps\installed.list    : packages installed with wct-pkg (re-expanded at every Linux boot)
  apps\local\*.deb       : local .deb files installed by path
  request.txt            : one-shot command written by native 'lrun CMD...' (deleted after use)
  auto.sh                : optional commands executed once at each Linux boot
