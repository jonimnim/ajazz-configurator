# Invoked by pkexec as sh -c, with the operation and bundled rule as arguments.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 077

rules=/etc/udev/rules.d
rule="$rules/80-ajazz-configurator-receiver-power.rules"
exec 9<"$rules"
flock -x 9

temp=$(mktemp "$rules/.ajazz-receiver-power.XXXXXX")
trap 'rm -f -- "$temp"' EXIT
printf '%s' "$2" > "$temp"
chmod 0644 "$temp"

if [ -L "$rule" ] || { [ -e "$rule" ] && { [ ! -f "$rule" ] || ! cmp -s -- "$temp" "$rule"; }; }; then
    exit 3
fi

case "$1" in
    enable)
        [ ! -e "$rule" ] || exit 0
        ln -T -- "$temp" "$rule"
        if ! udevadm control --reload-rules; then
            rm -- "$rule"
            exit 4
        fi
        ;;
    disable)
        [ -e "$rule" ] || exit 0
        mv -T -- "$rule" "$temp"
        if ! udevadm control --reload-rules; then
            mv -T -- "$temp" "$rule"
            exit 4
        fi
        ;;
    *) exit 2 ;;
esac
