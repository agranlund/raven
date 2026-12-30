# run from sys.cnf, writes /etc/passwd for $USERNAME

p="$USERNAME:x:0:0::/home:/bin/bash
root:x:0:0::/root:/bin/bash"

if [ "$(cat /etc/passwd 2>/dev/null)" != "$p" ]; then
    echo "$p" > /etc/passwd
fi
