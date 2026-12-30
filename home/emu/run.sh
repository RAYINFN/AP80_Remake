# run.sh SCRIPT SECONDS [orig]: starts the player in its own name spaces and lets SCRIPT.py use it. Pictures: /tmp/wd, log of the player: /tmp/p.log
cd /home/claude/emu || exit 1; F="/usr/lib/snd.so /usr/lib/uev.so /usr/lib/libfbfast.so /usr/lib/shim.so"; B=:; [ "$3" = orig ] && { F="/usr/lib/snd.so /usr/lib/uev.so /usr/lib/shim.so"; B="mount --bind /simo /simt"; }
FBFL="$F" timeout -s KILL $(($2+60)) unshare -mpfniu --kill-child --propagation private bash -c "$B; exec bash session.sh $2 $PWD/$1.py" 2>&1 | grep --line-buffered -avE "Killed|cp:" | cat -v -u
