savedcmd_sbpipe.mod := printf '%s\n'   sbpipe.o | awk '!x[$$0]++ { print("./"$$0) }' > sbpipe.mod
